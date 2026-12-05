# P2PQuake C/GTK3 1.2.5 — Bug Report (static + runtime audit)

- **Date:** 2026-12-05 (rev 2 — code excerpts filled from maintainer-provided sources)
- **Repo:** https://github.com/Niko-Iwamura/PoS-iOS (branch `main`, `--depth 2`)
- **Commits audited:**
  - `e29fd33b00d691d25957072b0dc7aac9ed179c92` — "v125" (2026-12-04 15:06 +0700)
  - `5cb0ed689d32adf6752bc1cce51f0886aeecafb5` — "Latest test kit for 125" (2026-12-04 15:20 +0700)
- **Code under test:** `v125.7z` → `P2PQuake-C-GTK3-1.2.5-linux-x86_64.zip` → `VERSION` = **1.2.5**,
  extracted to `/home/niko/tmp/P2PQuake/work/a`.
- **Test kit:** `poc.7z` — byte-identical to `Documentation/poc/` (`diff -rq` clean).
- **Scope:** bug finding only (no fixes applied). Numbering continues the kit's `BUG-125-xx` convention.
- **Environment:** Linux x86_64, gcc 15.2.0 (Ubuntu), gtk+-3.0 3.24.52, OpenSSL 3.5.5,
  `/usr/bin/timeout` = uutils coreutils 0.10.0. No valgrind, no Xvfb; `broadwayd` available.
- **Excerpt note:** code excerpts transcribed from the provided 1.2.5 sources (whitespace
  normalised); line anchors were verified by grep on the release tree.

> **Kit note:** the committed `poc/asan_err.txt` / `tsan_err.txt` contain only
> `timeout: failed to execute process: No such file or directory (os error 2)` — the kit's
> sanitizer runs never executed in their original environment. **All runtime results below
> were re-produced on this host.**

---

## 0. What was tested and came back CLEAN

| Check | Result |
|---|---|
| `make strict` (F-03 profile, all 5 TUs, GTK via `-isystem`) | all strict OK, warning-free |
| `gcc -fanalyzer` on `epsp_client.c`, `epsp_util.c`, `epsp_verify.c` | zero warnings |
| G-32 NUnit port (`tests/nunit_raise_data_regress.sh`, ASan+UBSan) | **69/69 PASS** |
| Mutation fuzzing of `on_earthquake` / `on_tsunami` / `on_areapeers` / `on_eew_check` / `on_userquake` (real fixtures, 3 seeds × 30 000 iterations) | **no ASan/UBSan errors**; LSan hits were the harness's own buffers |

Not done (see §9): GUI-dispatch fuzzing (harness built, display blocked), full `tests/run_tests.sh`,
live-network tests.

## 1. Findings summary

| ID | Title | Component | Severity | Status |
|---|---|---|---|---|
| BUG-125-02 | Partial pipe write leaves truncated JSON line; next event spliced onto fragment | `epsp_util.c:1162` `pipe_write_nb()` | **High** | Runtime-confirmed (PoC) |
| BUG-125-03 | Events enqueued after the writer exits are orphaned (lost, never freed, uncounted) | `epsp_util.c` `emit_jsonf()`/`jsonq_stop()` | Medium | Runtime-confirmed (3 runs) |
| BUG-125-04 | `jsonq_stop()` hangs indefinitely under sustained emit + slow reader (starvation) | `epsp_util.c:1305–1345` `jsonq_thread()` | Medium | Runtime-confirmed (+ control) |
| BUG-125-05 | Data race: unlocked reads of `jq_count` (and `jq_started` reset) | `epsp_util.c:1340` vs `:1273` | Low | Runtime-confirmed (TSan) |
| BUG-125-06 | 多重発信 duplicate guard bypassed after 2048 distinct keys (ring eviction) | `epsp_client.c:2840–2859`, `epsp_common.h:230` | Low–Medium | Runtime-confirmed (direct handler call) |
| BUG-125-07 | `cli_start()` leaks 4 pipe fds on `fork()` failure; 10 s restart timer amplifies | `epsp_gui.c:891–893` | Low | **Code-confirmed** (not runtime-reproduced) |
| M-01 | 551 detail silently truncated (600 tokens / 512 areas client-side, 400 GUI-side) | `epsp_client.c:1834/1872`, `epsp_gui.c` | Info | Static |
| M-02 | JSON line > 1 MiB dropped with no overflow accounting | `epsp_util.c:1231` | Low | Static (code-confirmed) |
| M-03 | No close-on-exec: audio players inherit the JSON pipe write end → delayed HUP/restart | `epsp_gui.c` `cli_start()`, `epsp_util.c:846` | Low | Static (code-confirmed) |
| M-04 | `map_load()`: unchecked calloc/malloc on file-controlled sizes; error path leaks | `epsp_gui.c` `map_load()` | Low | Static |

---

## 2. BUG-125-02 — Truncated JSON line after partial pipe write (High)

**Component:** `epsp_util.c:1162` `pipe_write_nb()`; consumer: `epsp_gui.c` `dispatch_line()`
and the `jget_*` first-match scanners.

**Code (epsp_util.c:1162–1180):**

```c
static bool pipe_write_nb(int fd, const char *buf, size_t n)
{
    size_t off = 0;
    int stalls = 0;
    while (off < n) {
        ssize_t w = write(fd, buf + off, n - off);
        if (w > 0) { off += (size_t)w; continue; }
        if (w < 0 && errno == EINTR) continue;
        if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct pollfd pfd = { fd, POLLOUT, 0 };
            if (poll(&pfd, 1, 250) <= 0 && ++stalls >= 2)
                return false;          /* <-- off bytes are ALREADY in the pipe */
            continue;
        }
        return false;
    }
    return true;
}
```

**Mechanism.** POSIX only guarantees write atomicity for ≤ `PIPE_BUF` (4096 B). A large event
(a 300-area 551 detail is ~18 KB; the queue accepts up to 1 MiB per line) can be written
partially before `EAGAIN`. After two cumulative 250 ms stalls (~500 ms) the function returns
`false` — **but the `off` bytes already written stay in the pipe**, with no terminating newline.
The next event is appended to that fragment. The GUI splits on `\n` and parses with
first-match scanners, so it routes the merged line as the *first* event's type; the second
event is silently lost.

**Consumer-side proof (epsp_gui.c, `jfind`):**

```c
static const char *jfind(const char *line, const char *key)
{
    char pat[128];
    snprintf(pat, sizeof pat, "\"%s\":", key);
    const char *p = strstr(line, pat);   /* first match ANYWHERE in the line */
    ...
}
```

No structural JSON parsing — `dispatch_line()` routes on the first `"type":"..."` found.

**Reproduction** (kit PoC re-run against 1.2.5; fills the 64 KB pipe to one free page, writes
an 8000-byte earthquake line through the real `pipe_write_nb()`, then a 122-byte areapeers line):

```sh
cd /home/niko/tmp/P2PQuake/work/pocrun
cc -O1 -g -std=gnu11 -D_GNU_SOURCE -DEPSP_SOFTWARE_VERSION=\"1.2.5\" -I../a \
   -o poc_pipe poc_pipe_partial_line.c ../a/epsp_verify.c -lpthread -lm -lssl -lcrypto
./poc_pipe merged_stream.txt
```

**Observed output (verbatim):**

```
write #1 (8000 bytes): pipe_write_nb returned FALSE (gave up after ~500 ms)
bytes of event #1 that reached the pipe before it gave up: 4096 of 8000  (a fragment with NO terminating newline)
write #2 (122 bytes): pipe_write_nb returned true

GUI-visible stream: 4218 bytes, 1 newline => the GUI sees 1 line(s) for the 2 events sent

...fragment tail | event #2 head (join point):
  AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA  <<<JOIN>>>  {"ts":"2026-12-04T15:00:01+0700","protocol_ts":"2026-12-04T15:00:01+09:00","type
```

Companion PoC through the GUI's real field readers:

```
one GUI line (4217 bytes) built from TWO events
  jget_str(type)     = "earthquake"   <- dispatch_line() routes on this
  jget_str(occurred) = "4日12時34分"
  jget_str(scale)    = "5強"
  jget_bool(sig_ok)  = false (found=1)
  "type":"areapeers" (event #2) appears in the line: yes - but it is never routed

=> the GUI handles ONE garbled 'earthquake' and event #2 (areapeers)
   is lost silently; the overflow counter says nothing about it
   because pipe_write_nb() reported only ONE failed write.
```

**Impact.** Under backpressure (busy GTK loop + large 551), the GUI shows a garbled quake and
silently loses the following event — during a major quake, exactly when correctness matters.
**Fix direction.** Never abandon a partial line: resume the same line before starting the next
one (per-fd remainder buffer), or drop whole lines only.

---

## 3. BUG-125-03 — Orphaned events after writer exit (Medium)

**Component:** `epsp_util.c` `emit_jsonf()` (gate at :1255), `jsonq_stop()` (:1368).

**Code — the enqueue gate checks `jq_started`, never `jq_quit` or writer liveness:**

```c
/* emit_jsonf(), epsp_util.c:1255 */
if (cs->jq_started) {
    pthread_mutex_lock(&cs->jq_mx);
    if (!cs->jq_started) {         /* re-check under the lock */
        pthread_mutex_unlock(&cs->jq_mx);
        json_sinks_write(cs, line); free(line); return;
    }
    size_t ln = strlen(line);
    if (cs->jq_count >= JSONQ_CAP ||
        cs->jq_bytes + ln > JSONQ_BYTES_MAX) {
        cs->jq_dropped++; cs->jq_notice++;
        pthread_mutex_unlock(&cs->jq_mx); free(line); return;
    }
    cs->jq[(cs->jq_head + cs->jq_count) % JSONQ_CAP].line = line;
    cs->jq_count++;                          /* :1273 — TSan write site */
    cs->jq_bytes += ln;
    pthread_cond_signal(&cs->jq_cv);
    pthread_mutex_unlock(&cs->jq_mx);
    return;
}
```

**Code — `jsonq_stop()` clears `jq_started` only AFTER the join:**

```c
void jsonq_stop(client_t *cs)
{
    if (!cs->jq_started) return;
    pthread_mutex_lock(&cs->jq_mx);
    bool started = cs->jq_started;
    if (started) { cs->jq_quit = true; pthread_cond_broadcast(&cs->jq_cv); }
    pthread_mutex_unlock(&cs->jq_mx);
    if (!started) return;
    pthread_join(cs->jq_tid, NULL);
    pthread_mutex_lock(&cs->jq_mx);
    cs->jq_started = false;      /* <-- until this lands, emitters still enqueue */
    cs->jq_quit = false;
    pthread_mutex_unlock(&cs->jq_mx);
}
```

**Mechanism (refined with the full source).** The writer can exit while `jq_started` is still
true — either the normal empty+quit exit, or the quitting bulk-drop path (a failed write frees
the rest of the queue, see §4). Between the writer's exit (including its final
`jsonq_flush_notice()` pipe write) and `jsonq_stop()`'s post-join `jq_started = false`, every
`emit_jsonf()` call still takes the enqueue branch. Those lines are **orphaned**: no thread will
ever write them, nothing frees them, and they are not counted in `jq_dropped`. They stay
reachable via the global `client_t`, so LeakSanitizer stays quiet — lost AND abandoned, silently.
(The client's `leave()` path keeps other threads emitting until process exit, which is exactly
this window.)

**Reproduction** (`stress_jsonq.c`, fast-reader variant; 4 emitter threads, stop called while
emitters still run):

```sh
cd /home/niko/tmp/P2PQuake/work/pocrun
cc -O1 -g -fsanitize=address -std=gnu11 -D_GNU_SOURCE -DEPSP_SOFTWARE_VERSION=\"1.2.5\" \
   -I../a -o stress_fast stress_fast.c ../a/epsp_util.c ../a/epsp_verify.c -lpthread -lm -lssl -lcrypto
ASAN_OPTIONS=detect_leaks=1 ./stress_fast
```

**Observed output (verbatim summaries, 3 runs; overflow notices omitted):**

```
run 1: emitted=2040589 (at stop 1922887)  dropped=330090  STILL QUEUED after stop: 138 line(s)
       jsonq_stop returned after 0.10s   reader: 1710420 lines received
run 2: emitted=2113956 (at stop 1989880)  dropped=374583  STILL QUEUED after stop: 190 line(s)
       jsonq_stop returned after 0.22s   reader: 1739231 lines received
run 3: emitted=2055048 (at stop 1927692)  dropped=301970  STILL QUEUED after stop: 134 line(s)
       jsonq_stop returned after 0.00s   reader: 1753008 lines received
```

134–190 lines were sitting in the queue with no writer after `jsonq_stop()` returned.
**Fix direction.** In `emit_jsonf()`, check `jq_quit` under `jq_mx` and drop+count once quitting
(this also fixes BUG-125-04); and/or drain-and-free the queue inside `jsonq_stop()` after the join.

---

## 4. BUG-125-04 — `jsonq_stop()` starvation hang (Medium)

**Component:** `epsp_util.c` `jsonq_thread()` :1305–1345.

**Code (writer loop, abridged to the control flow):**

```c
for (;;) {
    pthread_mutex_lock(&cs->jq_mx);
    while (cs->jq_count == 0 && !cs->jq_quit)        /* :1310 */
        pthread_cond_wait(&cs->jq_cv, &cs->jq_mx);
    if (cs->jq_count == 0) {          /* empty + quit */   /* :1312 */
        pthread_mutex_unlock(&cs->jq_mx);
        break;
    }
    ... pop line; bool quitting = cs->jq_quit; unlock;
    bool ok = json_sinks_write(cs, line);
    free(line);
    if (!ok) {
        pthread_mutex_lock(&cs->jq_mx);
        cs->jq_dropped++; cs->jq_notice++;
        if (quitting) {               /* bulk-drop ONLY on a FAILED write */
            for (int i = 0; i < cs->jq_count; i++)
                free(cs->jq[(cs->jq_head + i) % JSONQ_CAP].line);
            cs->jq_count = 0; cs->jq_bytes = 0;
        }
        pthread_mutex_unlock(&cs->jq_mx);
    }
    ...
}
```

**Mechanism.** The writer exits only when the queue is **empty**. The bounded-shutdown bailout
exists but triggers only when a pipe write *fails*. With a slow-but-alive reader (~1000 lines/s)
every write eventually succeeds, emitters refill faster than the drain, `jq_count` never reaches
0, and `jsonq_stop()`'s `pthread_join` blocks indefinitely. Starvation, not deadlock.

**Evidence:**

```
# slow reader (~1000 lines/s), 4 unpaced emitters:
timeout 60 ./stress_timed ; echo rc=$?
calling jsonq_stop
rc=124                      <- jsonq_stop() had NOT returned after 60 s
```

(An earlier 120 s ASan run of the same scenario also timed out, rc=124.)

**Control** (`stress_paced2.c`, ~666 events/s total):

```
calling jsonq_stop
jsonq_stop returned after 0.00s
reader: 2106 lines received
emitted=2106 (at stop 1976)  dropped=0  STILL QUEUED after stop: 0 line(s)
```

**Caveat:** synthetic emitters, not a real network flood. Forged *unsigned* 551/552 packets still
produce JSON events (`sig_ok:false`), so a hostile peer can plausibly drive the emit rate; a busy
GTK main loop supplies the slow-drain side.
**Fix direction.** Once `jq_quit` is set, stop accepting new events (see §3) and/or bound the
drain (deadline or line budget, then bulk-drop with a notice).

---

## 5. BUG-125-05 — Data race on `jq_count` (Low, TSan-proven)

**Component:** `epsp_util.c:1340` (writer, unlocked) vs `:1273` (emitter, under `jq_mx`).

```c
/* epsp_util.c:1340 — executed WITHOUT jq_mx held */
if (cs->jq_count == 0)
    jsonq_flush_notice(cs);
```

`epsp_common.h` declares `int jq_head, jq_count;` — plain int, not atomic.

**TSan report (verbatim core):**

```
WARNING: ThreadSanitizer: data race (pid=317744)
  Read of size 4 at 0x7ffff6ab13b4 by thread T1:
    #0 jsonq_thread ../a/epsp_util.c:1340
  Previous write of size 4 at 0x7ffff6ab13b4 by thread T3 (mutexes: write M0):
    #0 emit_jsonf ../a/epsp_util.c:1273
    #1 emitter .../stress_fast.c:33
SUMMARY: ThreadSanitizer: data race ../a/epsp_util.c:1340 in jsonq_thread
```

**Related (same class, found by source review):** `epsp_common.h` justifies the unlocked
fast-path read of `jq_started` in `emit_jsonf()` with the comment "written once by jsonq_start()
before the thread exists". That invariant is **false in 1.2.5**: `jsonq_stop()` writes
`jq_started = false` after the join (and `jsonq_start()`'s `pthread_create` failure path also
resets it). The unlocked read therefore races with stop's write as well; TSan flagged `jq_count`
in our run, but the fix should cover both.
**Impact.** Formally UB; practically a stale read feeding the flush-notice decision.
**Fix direction.** Snapshot under `jq_mx`, or make the fields atomic.

---

## 6. BUG-125-06 — 多重発信 duplicate guard bypass via ring eviction (Low–Medium)

**Component:** `epsp_client.c` `on_userquake()` :2840–2859; `epsp_common.h:230`.

**Code (verbatim, grep-verified on the 1.2.5 tree):**

```c
/* epsp_common.h:44  */ #define UQ_KEY_INTERVAL         300.0
/* epsp_common.h:230 */ #define UQ_KEY_MAX 2048
/* epsp_common.h:281 */     uq_key_ent_t    uq_keys[UQ_KEY_MAX];   /* 多重発信 (300 s / pub key) */
/* epsp_common.h:282 */     size_t          uq_keys_n;

/* epsp_client.c:2840 */    for (size_t i = 0; i < cs->uq_keys_n; i++) {
/* epsp_client.c:2841 */        if (now - cs->uq_keys[i].ts < UQ_KEY_INTERVAL &&
/* epsp_client.c:2842 */            !strcmp(cs->uq_keys[i].pub, pub)) {
                                   /* ... duplicate -> drop ... */
/* epsp_client.c:2852 */    /* record the key (ring of UQ_KEY_MAX) */
/* epsp_client.c:2853 */    if (cs->uq_keys_n < UQ_KEY_MAX) {
/* epsp_client.c:2854 */        cs->uq_keys_n++;
/* epsp_client.c:2856 */    memmove(cs->uq_keys + 1, cs->uq_keys,
/* epsp_client.c:2857 */            (cs->uq_keys_n - 1) * sizeof *cs->uq_keys);
/* epsp_client.c:2858 */    snprintf(cs->uq_keys[0].pub, sizeof cs->uq_keys[0].pub, "%s", pub);
/* epsp_client.c:2859 */    cs->uq_keys[0].ts = now;
```

**Mechanism.** The dedup scan covers only the ≤2048 retained entries. Inserting key #2049 evicts
the oldest; if it is still inside its 300 s window, a re-report from the same pubkey is accepted
as new. The `epsp_common.h` comment documents the design ("2048 entries cover the upstream NUnit
purge test (1201 distinct keys in 1200 s) ... Keys older than 300 s are ignored by the timestamp
check even before they are evicted") — true for the test population, but keys **younger** than
300 s are evicted too once >2048 distinct keys arrive within the window. Windows upstream keeps
an unbounded dictionary purged by time, so this is a parity gap `FIXES-1.2.5.md` does not mention.

**Reproduction** (`uq_stress.c`, real `on_userquake()` with verification forced valid):

```sh
cd /home/niko/tmp/P2PQuake/work
gcc -O2 -g -std=gnu11 -D_GNU_SOURCE -DEPSP_SOFTWARE_VERSION=\"1.2.5\" -Ia \
    -o uq_stress a/uq_stress.c a/epsp_verify.c a/epsp_util.c \
    $(pkg-config --cflags --libs openssl) -lpthread -lm
./uq_stress 3000
```

**Observed output (verbatim, tail):**

```
same key twice back-to-back: uq_n 1 -> 1 (dup dropped: yes)
after 2048 other keys, same key again (still <300 s): uq_n 2049 -> 2050  => duplicate ACCEPTED (guard bypassed)
```

**Impact.** Requires >2048 distinct *verified* reporter keys within 300 s — large-network or
adversarial scenario; hence Low–Medium. Side note: the `memmove` makes insertion O(n) in ring
size (measured 0.073 s per 600 reports at 3000 — acceptable, but linear).
**Fix direction.** Purge expired entries before inserting (evict by timestamp, not by count),
or hash the keys; never silently evict a still-valid window entry.

---

## 7. BUG-125-07 — `cli_start()` fd leak on fork failure (Low, code-confirmed)

**Component:** `epsp_gui.c` `cli_start()` :891–893; restart timer `restart_timer_cb()`.

**Code (epsp_gui.c, cli_start):**

```c
int jsonpipe[2], uqpipe[2];
if (pipe(jsonpipe) != 0) {
    log_append("%s", L("pipe() が失敗しました", "pipe() failed"));
    return false;
}
if (pipe(uqpipe) != 0) {
    close(jsonpipe[0]);
    close(jsonpipe[1]);
    log_append("%s", L("pipe() が失敗しました", "pipe() failed"));
    return false;
}
fcntl(jsonpipe[0], F_SETFL, O_NONBLOCK);
pid_t pid = fork();                                       /* :891 */
if (pid < 0) {
    log_append("%s", L("fork() が失敗しました", "fork() failed"));   /* :893 */
    return false;   /* <-- jsonpipe[0], jsonpipe[1], uqpipe[0], uqpipe[1] ALL leaked */
}
```

The second `pipe()` failure path closes the first pipe — the `fork()` failure path closes
**nothing**. Each failed attempt leaks 4 fds. `restart_timer_cb()` re-arms every 10 s while
`want_run` is set (`st.pending_restart = true; ... return TRUE;`), so under sustained fork
failure (RLIMIT_NPROC, OOM) fds accumulate at 4/10 s until EMFILE, which then breaks pipe
creation and audio too. Not runtime-reproduced (fork failure is hard to force cleanly), but the
code path is unambiguous.
**Fix direction.** Close all four ends on the fork-failure branch; consider `pipe2(O_CLOEXEC)`
(see M-03).

---

## 8. Minor / static findings

### M-01 — 551 detail silently truncated (Info)
```c
/* epsp_client.c:1834 */        slice_t tk[600];
/* epsp_client.c:1835 */        int ntk = split_bytes(detail, detlen, ',', tk, 600);
/* epsp_client.c:1872 */            if (++nareas >= 512) break;
```
Client keeps ≤600 tokens / ≤512 areas; the GUI then keeps ≤400 (`quake_rec_t.areas[400]`,
`on_earthquake()` loop bound) and the right panel shows ≤120 groups. Every cut is silent.
Check against the largest real DetailScalePrompt packets for parity; at minimum log a notice.

### M-02 — >1 MiB JSON line dropped without accounting (Low)
```c
/* epsp_util.c:1231, emit_jsonf() */
if (need < 0 || need > (1 << 20)) { va_end(ap2); return; }
```
Silent `return` — no `jq_dropped++`, no overflow notice. Related: the synchronous fallback path
(`json_sinks_write(cs, line); free(line);`) ignores the write result, so a stalled probe/fallback
fd also loses events silently. Observability gap.

### M-03 — No close-on-exec: players inherit the JSON pipe write end (Low)
`cli_start()` uses `pipe()` (no `pipe2`/`O_CLOEXEC`/`FD_CLOEXEC` anywhere in `epsp_gui.c`).
The client child closes the ends it doesn't need, but keeps `jfd` (the JSON pipe **write** end,
`F_DUPFD`'d to ≥10) and fd 0 (uq read end). `play_alert()` (`epsp_util.c:846–887`) and
`spawn_player()` (`epsp_voice.c`) fork+exec audio players without closing them, so every player
inherits `jfd`. Consequence: when the client exits, the GUI's read end does **not** see
`G_IO_HUP` until all players exit — a wedged player (the `audio_serial_lock()` comment explicitly
acknowledges "a player that never exits") delays disconnect detection and the 10 s auto-restart
indefinitely, leaving the stale EEW banner up. (Corrects the draft's wording: it is the JSON
write end, not the userquake write end — the client never holds the latter.)
**Fix direction.** `pipe2(O_CLOEXEC)` + explicit dup for the child's `jfd`, or close inherited
fds in the player children.

### M-04 — `map_load()`: unchecked allocations on file-controlled sizes (Low)
```c
gmap.poly = calloc((size_t)npoly, sizeof(map_poly_t));   /* npoly: uint32 from file */
for (uint32_t i = 0; i < npoly; i++) {
    uint16_t nl;
    if (fread(&nl, 2, 1, fh) != 1) goto bad;
    gmap.poly[i].name = malloc(nl + 1u);                 /* unchecked */
    if (fread(gmap.poly[i].name, 1, nl, fh) != nl) goto bad;
    ...
```
None of `calloc`/`malloc` results (`poly`, `name`, `rings`, `pts`, `uq`, `idx`) are checked.
A corrupt or hostile `map/areas.bin` with a huge `npoly`/`npts` makes calloc fail → NULL-deref
at startup; the `bad:` path also leaks all partial allocations. Local trusted asset, hence Low.
**Fix direction.** Check every allocation; sanity-bound the counts; free partial state on `bad:`.

---

## 9. Limitations / not done

1. **GUI-dispatch fuzzing:** harness built (`fuzz_gui.c`, real client-generated JSON seeds),
   run blocked: `broadwayd :7` listens on `broadway8.socket` — rerun with `BROADWAY_DISPLAY=:8`.
   **Not yet executed.**
2. **Full suite:** `tests/run_tests.sh` (71 gates) not run end-to-end; only the G-32 sub-suite.
3. **Live network:** nothing tested against real peers/servers.
4. BUG-125-06 used forced-valid signatures; BUG-125-04 used synthetic emitters.
5. BUG-125-07 and M-01…M-04 are code-confirmed but not runtime-reproduced.
6. `epsp_client.c` was not re-provided with the rev-2 sources; its excerpts are the
   grep-verified verbatim lines captured on the release tree (sufficient for the claims made).

## 10. Artifacts

| Path | Contents |
|---|---|
| `work/a/` | extracted 1.2.5 source (build dir) |
| `work/pocrun/` | re-run PoCs + binaries: `poc_pipe`, `poc_gui`, `stress_fast`, `stress_timed`, `stress_paced2`, `stress_tsan`, output logs |
| `work/uq_stress` | ring-bypass harness binary |
| `Documentation/poc/` | original kit (sources + merged_stream.txt) |
| `Documentation/poc125b/` | harness copies: `fuzz_handlers.c`, `fuzz_gui.c`, `stress_fast.c`, `stress_timed.c`, `stress_paced2.c`, `uq_stress.c` |