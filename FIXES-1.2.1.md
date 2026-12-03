# FIXES v1.2.1 — round 10: the Manus audit, resolved the Windows way

Date: 2026-12-03
Baseline: v1.2.0 (round 9, the Windows notification model).
Input: `P2PQuake Linux Variant v1.2 (1).0` — the independent
safety-critical audit of v1.2.0 by Manus AI (commit `5a95368`),
13 findings (R1–R13) plus EPSP-conformance notes.
Scope: **"Make as is Windows version."** — every finding was resolved
with the Windows reference (`p2pquake.7z` v0.35.11 binary +
`epsp-peer-cs` source at v0.35.11/v0.35.13) as the arbiter.  Where
Windows defines a behavior, Windows wins.  Where Windows is silent
(process-model, operational safety), the fix reproduces the *net user
experience* of the Windows client, and the difference is documented as
a platform policy, exactly as the audit itself recommends
("Behaviors that require explicit Windows-parity decisions").

Reference chain: `p2pquake.7z` == `Client/` (epsp-peer-cs) ==
`work/epspcs` — same sources, cross-checked again this round.

---

## 0. Summary

| Audit # | Severity (Manus) | Resolution | Windows evidence |
|---|---|---|---|
| R1 no auto-restart after child exit | High | **Fixed** — GUI restarts the child every **10 s** while `want_run`, visible status, retry counter | `MaintainTimer.Tick`: DisconnectedState → `RequireConnect` **every 10 s tick** |
| R2 peer replacement waits for echo | High | **Fixed** — dedicated watchdog: joined + `peers < 2` + 60 s since last attempt → its own 115/235 session | `MaintainTimer`: `echoIntervalThresholdIfLackOfConnection = 6` (60 s) while `Connections < 2` |
| R3 blocking GUI JSON pipe | High | **Fixed** — bounded event queue (1024 / 8 MB) + writer thread; overflow drops the NEW event, counts it, emits a visible `"type":"overflow"` notice on recovery | Windows is one process (no pipe); its network layer never blocks on the UI — the split-process port now matches that in effect |
| R4 synchronous relay delays local processing | High (bounded to Med) | **Fixed** — per-peer bounded FIFO + writer thread; relay enqueues and returns; slow peer dropped at overflow; dedupe→relay→verify order unchanged | Windows relays on async sockets — its reader is never blocked behind a peer write either |
| R5 EEW banner never expires | High | **Fixed** — child loss marks the banner stale: own CSS class (`eew-banner-stale`, slate/amber) + explicit `（接続切れ・最後の情報）` suffix; a new LIVE EEW clears it | Windows has no persistent banner (event-log model); a banner that outlives its session is a Linux-only hazard, now visibly marked |
| R6 HUP drops pending events / stale parser | High | **Fixed** — HUP/ERR drains the pipe first, then discards the incomplete final line and resets the accumulator; a new session starts on a clean parser | No Windows analog (no pipe); the fix restores the invariant the single-process Windows client has by construction |
| R7 tsunami 解除 chime | High (UX) | **No change — already Windows parity** (round-9 decision, `SoundPlayer.cs` has no `IsCancelled` branch); cancellation is visibly distinct in log/toast/history; only the sound is shared, exactly like Windows | `SoundPlayer.MediatorContext_OnTsunami` — no `IsCancelled` branch |
| R8 slowloris exhausts peer slots | High | **Fixed** — 60 s inter-line deadline from the first byte of a still-incomplete line (`EPSP_LINE_DEADLINE_S`, 0 = off); idle conns keep the full caller timeout (quiet-peer behavior preserved) | No Windows analog (async reads); a bounded time-to-CRLF is the availability fix the audit asked for |
| R9 audio failure silent | Medium | Deferred (accepted): audio-health indicator is a UX enhancement with no Windows counterpart; the playback path already logs failures.  Noted as round-11 candidate | — |
| R10 555 area `atoi()` | Medium | **Fixed** — strict parse: the area field must be 1–3 ASCII digits (1–999); anything else is dropped like an unverified 555 (never reaches UI/log/eval; relay already happened) | `Aggregator.AddUserquake`: `if (!AreaPositions.Items.ContainsKey(areaCode)) return;` — and our `k_area_pos` *is* that 138-entry table |
| R11 EN toasts show 弱/強 | Medium | **Fixed** — toast title and 震度速報 body now use `scale_disp(g_lang, …)` (5- / 5+ in EN), like every other EN surface | No Windows analog (JP-only); fixed per our own EN display rules |
| R12 all-channels-disabled silent | Medium | Deferred (accepted): deliberate user configuration; round-9 matrix already shows the state.  Round-11 candidate for a one-time confirmation | — |
| R13 visual QA not automated | Low-Med | Partially: round 9/10 screenshot probes ship in-tree (`tests/probe_round9_shot.c` pattern, `tests/probe_round10_shot.c`); widget-state assertions are in the units | — |

EPSP-conformance notes from the audit, re-checked this round:

* **211 version check** — Windows does not check the server's version at
  all (`NotifyProtocolVersionState.cs`: "TODO: サーバのプロトコル
  バージョンチェックしてない"), so our permissive `proto_version_num()`
  is already *stricter* than the reference.  **No change** (parity).
* **615/635 relay** — our `handle_data` relays every code before local
  processing, so received investigation messages are relayed as the
  spec requires; covered by the reserved-code tests.  **No change**.
* **128/248 graceful close** — the normal close path already sends
  119/238→239 and tolerates 293/299; unchanged this round.
* **IPv6 admission** — unchanged this round (the AF_INET6 branch never
  matches on the IPv4-only directory list); noted for round 11.

All changes are covered by new round-10 regression units
(`tests/unit_round10_client.c`, `tests/unit_round10_gui.c`,
`tests/round10_regress.sh` — now part of `tests/run_tests.sh`);
the full suite passes end-to-end under ASan/UBSan, including a
hermetic fake-network check of R2 and a 22 s live-network run.

---

## 1. R1 — automatic reconnect (Windows MaintainTimer)

**Windows.** `Client/App/MaintainTimer.cs` ticks every
`maintainInterval = 10000` ms.  While the state is Disconnected it
fires `RequireConnect` **on every tick** — the Windows client reconnects
by itself, forever; the user is never asked to notice.  (Retryable
failures also re-trigger Connect/Maintain; `isStopped` + retry > 2
drops to DisconnectedState, which the next tick retries anyway.)

**v1.2.0.** When the child process hit HUP/ERR/EOF the GUI marked it
stopped and removed the watch.  Nothing restarted it — an open window
kept looking like a live alert receiver indefinitely.

**v1.2.1.** The GUI distinguishes a *user* disconnect from an
*unexpected* exit:

* `st.want_run` — set by 接続 / the toggle / launch auto-connect,
  cleared by 切断 and at window destroy.  This is the user's intent,
  the only thing that can opt out of restarts.
* On an unexpected exit (`want_run` still true) the watch callback
  drains (R6), marks the banner stale (R5), logs
  `10 秒後にクライアントを再起動します (n 回目)` and schedules
  `restart_timer_cb` at **10 s** (`g_timeout_add_seconds`), exactly the
  Windows tick.  A failed `cli_start()` (missing binary) keeps the
  timer alive; `want_run` cleared stops it for good.
* The status bar shows `再接続中…（自動）` while a restart is pending —
  the Windows `Client_StateChanged` model (`未接続 / 切断中... /
  接続中... / 接続済み`) extended with one honest state.

**Tests.** `unit_round10_gui.c` R1: user disconnect → no timer;
unexpected exit → timer scheduled; failed restart keeps retrying;
mid-retry opt-out stops it.  The knob defaults match Windows exactly.

## 2. R2 — accelerated peer replacement (echoIntervalThresholdIfLackOfConnection)

**Windows.** `MaintainTimer.Tick`: while Connected, `RequireMaintain`
(whose state machine includes `RequirePeerDataState` → the 115 request)
fires when `echoElapsedCount > 60` (600 s, the server echo) **or after
just 6 ticks whenever `Connections < 2`**.

**v1.2.0.** The 115 growth lived only inside the ~10 min echo handler,
so a peer die-off could leave the client without a peer path for
minutes — during an earthquake, exactly when it matters.

**v1.2.1.** The growth block was extracted verbatim into
`grow_peers(cs, c)`; `echo()` calls it as before, and a new
`lowconn_thread` runs the *same* code on the *same* clock:

```
while joined and peers_count < EPSP_LOWCONN_MIN (default 2):
    if now - last_grow >= EPSP_LOWCONN_THRESH_S (default 60):
        open a short server session (connect + greeting),
        grow_peers()          # 115 → 235 → dial → 155
        close politely (119/239)
```

`last_grow` is updated inside `grow_peers()` under `srvop_mx`, so the
echo path and the watchdog share one rate-limit clock.  EPSP liveness
(611/631 10–30 s) and the echo cadence are untouched, as the audit
required.  Test knobs: `EPSP_LOWCONN_TICK_S` (default 10),
`EPSP_LOWCONN_THRESH_S` (60), `EPSP_LOWCONN_MIN` (2).

**Tests.** Hermetic fake-network run (zero-peer join, tick 1 s /
threshold 3 s): 6× `115` in 16 s (join + watchdog), every session
closed politely (6× `119`), the client logs `low-connection watchdog`,
and the join watchdog stays quiet on the healthy join.

## 3. R3 — bounded JSON event queue (the GUI pipe)

**v1.2.0.** `emit_jsonf()` wrote the GUI pipe synchronously on
whatever thread emitted the event (a peer reader, mid-`handle_data`),
and even did `fdopen(dup())`/`fclose` per event.  A burst of 551s
against a stalled GTK loop filled the 64 KB pipe and blocked the
network reader.

**v1.2.1.** A dedicated writer thread (`jsonq_start()` in `run()`)
owns both sinks (the `--json-fd` stream and the log-file mirror):

* `emit_jsonf()` enqueues onto a bounded FIFO — `JSONQ_CAP` 1024
  lines / 8 MB.  A full queue **drops the new event** and counts it
  (the audit's "explicit degraded mode … rather than silently
  blocking").
* The writer writes with `pipe_write_nb()`: the fd is O_NONBLOCK and a
  stall aborts a line after ~500 ms (2×250 ms poll) — a dead GUI can
  never block the drain; during shutdown one failed write bulk-drops
  the rest so `leave()` stays bounded.
* Once the queue drains, the writer emits
  `{"type":"overflow","dropped":N}` — the GUI logs
  `クライアントの処理が追いつかず N 件のイベントを破棄しました（GUI が遅延しています）`.
* Without a writer (unit probes that call handlers directly on a
  hand-built `client_t`), the old synchronous path is kept — the tests
  of rounds 5–9 still run unmodified.

The wire format, the `ts`/`protocol_ts` stamps and the log-file mirror
are unchanged.

**Tests.** `unit_round10_client.c` R3: 3000-event flood into an
unread pipe → drops counted, drain → `"type":"overflow"` with a
plausible `dropped` count, clean stop/join.

## 4. R4 — non-blocking relay (per-peer writer queues)

**Windows.** `CRLFSocket`/`Peer` write asynchronously — the reader
never waits behind a peer's TCP window.  Our `conn_send()` had a 10 s
POLLOUT deadline per stuck peer (so the audit's "unbounded" was really
"≤ 10 s × peers"), but the delay sat **before** local verify/display,
and the EPSP order (dedupe → relay → verify) made the local warning
wait for the slowest relay — that ordering is spec-mandated, so the
fix had to make the *relay write* non-blocking, not reorder.

**v1.2.1.** Every admitted peer gets a writer thread
(`conn_writer_thread`) and a bounded FIFO (`WQ_CAP` 256 frames /
4 MB).  `relay()` calls the new `conn_send_async()` — it builds the
identical wire frame (`build_frame()` is shared with `conn_send()`,
so the two paths can never diverge) and enqueues.  At overflow the
peer is declared dead and its queue drained; further enqueues fail
fast.  Per-peer FIFO order and the dedupe→relay→verify order are
untouched; server connections (join/echo/handshake) keep the
synchronous `conn_send()`.

**Tests.** `unit_round10_client.c` R4: a congested socketpair
(SNDBUF 2048, never read): the FIFO fills past the cap, the peer is
dropped, further enqueues return false in <100 ms, teardown joins the
writer cleanly (ASan/UBSan clean).

## 5. R5 — the stale EEW banner

**v1.2.0.** The banner is driven from `eews[0].live` (the round-7 R7-4
fix: only live events raise it).  On child loss nothing cleared or
marked it — an active-looking red banner could sit there forever while
nothing new could arrive.

**v1.2.1.** On any child loss (unexpected *or* user stop — either way
no updates can arrive) `st.eew_stale` is set:

* CSS class `eew-banner-stale` — muted slate `#37474f` with amber
  `#ffd54f` text, clearly not an active alert (verified by pixel
  check: red `#b71c1c` count drops to 0).
* The text gains `（接続切れ・最後の情報）` / ` [DISCONNECTED — last
  info]`, so the state survives screenshots and color-blind users.
* A new **live** EEW clears the marking (`on_eew`), restoring the
  active red banner.  Backfill (R7-4 rule) still never touches the
  banner.

Windows has no persistent banner (its EEW model is toast + sound +
history row, all of which we already match); a stale *marking* is the
honest equivalent for the banner this port adds.

**Tests.** `unit_round10_gui.c` R5 (class, suffix, reveal, clear-on-new)
and the `probe_round10_shot.c` screenshots (`eew_live_ja.png`,
`eew_stale_ja.png` — pixel-verified).

## 6. R6 — HUP/EOF drain + parser reset

**v1.2.0.** The HUP branch ran before any read, so a final event
written just before the child died was dropped, and the static
accumulator kept a partial line that could splice into the next
session's first line.

**v1.2.1.** `on_json_input()` now always reads first (HUP/ERR only
decide what happens *after* the pipe is empty): on HUP/EOF it drains,
delivers every complete line, discards the incomplete final line,
resets `jl` (`n = 0`, `discarding = false`), then does the disconnect
bookkeeping (and the R1/R5 hooks).  The watch is removed exactly once
(`return FALSE`); `cli_start()` adds a fresh one.

**Tests.** `unit_round10_gui.c` R6: two events + a partial line, then
HUP → both delivered, partial gone; a *new session's* first line
parses (no splice).

## 7. R7 — tsunami 解除 chime (settled parity, no change)

Re-verified against the reference this round: `SoundPlayer.cs`
(`MediatorContext_OnTsunami`) has **no `IsCancelled` branch** — the
P2PQ_Sndt chime rings for a verified 解除 too.  Round 9 already
restored that (the round-4 "good news must not ring" rule was our own
invention); the round-9/10 tests pin it.  Cancellation is visibly
distinct everywhere else (log line, toast text, history row, banner
category), so the shared sound is exactly the Windows behavior, which
the standing directive ("make as is Windows") makes authoritative.
The audit itself classifies this as a policy decision, not a
conformance defect.

## 8. R8 — inter-line deadline (slowloris)

`conn_t` gains `line_start` + `line_deadline_s` (default 60,
`EPSP_LINE_DEADLINE_S` 0–3600).  `conn_recv_line()`:

* the clock starts when the first byte of a *new* line lands
  (`rbuf` was empty), and clears when that line completes;
* while a partial line is pending the poll timeout is
  `min(timeout_ms, deadline remaining)`; a missed deadline returns
  −1 (connection dead);
* an idle conn (empty `rbuf`) keeps the full caller timeout — the
  EPSP quiet-peer behavior is unchanged.

**Tests.** `unit_round10_client.c` R8: expired partial → −1; complete
line → delivered + clock reset; idle conn → caller timeout.

## 9. R10 — strict 555 area fields

`on_userquake()` replaces `atoi(comma + 1)` with: the field after `,`
must be **1–3 ASCII digits** (value 1–999).  `901junk`, `-1`, ``,
`9999`, `9x9`, `0` are dropped exactly like an unverified 555 — they
never reach the UI, the log or the evaluation (relay has already
happened, so the wire behavior is untouched).  This is the Windows
`Aggregator.AddUserquake` gate (`AreaPositions.Items.ContainsKey`);
our `k_area_pos` is that same 138-entry table, and the aggregation
gate (`area_pos_find()`) was already in place from round 8 — the
missing piece was exactly the one the audit caught: the *parse*.

**Tests.** `unit_round10_client.c` R10: seven malformed areas never
emit; `115` and `906` (numeric, unmapped) still emit their raw event,
like Windows raising the raw event for any area its aggregator then
drops.

## 10. R11 — English toast intensity notation

`toast_quake()` now formats the title with `scale_disp(g_lang, …)`
(5- / 5+ in EN) and the 震度速報 (k=1) body uses
`scale_disp(g_lang, q->scale)` instead of the raw wire string.  All
other EN surfaces already used the converter (round 8).

**Tests.** `unit_round10_gui.c` R11: EN toast for 5弱 shows `5-`, no
`弱`/`強` anywhere in the title.

## 11. Join watchdog (audit EPSP table: "60-second join watchdog")

Windows `MaintainTimer`: `processTimeoutCount = 9` ticks →
`RequireAbort` ("サーバ通信が中断されました。後ほど再接続します。").
Our per-step join timeouts (10 s each) could still sum to several
minutes against a dribbling server.  `join()` now spawns a watchdog
holding its own conn ref; if this attempt is still the current one
after `EPSP_JOIN_WATCH_S` (default 90 s), the stalled connection is
killed so `run()` can fail over to another server.  A newer attempt
retires an older watchdog silently; a successful join retires it at
the exit.

**Tests.** The R2 hermetic run asserts it stayed quiet on a healthy
join; the fire path is code-reviewed (the same `conn_kill()` the
leave path uses).

## 12. Verification

* `tests/run_tests.sh` — the full suite (rounds 2–10) passes
  end-to-end: **ALL TESTS PASSED**, ASan/UBSan clean, leak-clean on
  the client units.
* New `tests/round10_regress.sh` (hooked into the master suite):
  client units, GUI units under Xvfb, hermetic R2 fake-network run.
* Live-network spot check: 22 s run — joined, 3 peers, event stream
  complete (14/14 lines valid JSON), final `stopped` event drained at
  SIGTERM; healthy watchdog silence.
* Screenshots: `eew_live_ja.png`, `eew_stale_ja.png` (pixel-verified:
  red 0 in the stale shot, slate/amber present) shipped in
  `screenshots/`.

## 13. Deferred (documented platform policy)

* **R9** (audio-failure indicator) and **R12** (all-channels-disabled
  notice): UX enhancements with no Windows counterpart; the failure
  paths already log.  Candidates for round 11.
* IPv6-admission tightening (audit EPSP table): round 11.
* Visual-QA automation beyond the shipped probes (R13): partially
  covered (round-9/10 shot probes + widget-state units).
