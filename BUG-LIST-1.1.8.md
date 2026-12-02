# Bug List — P2PQuake-C-GTK3 v1.1.8 (Round 7 Audit)

**Date:** 2026-12-02 (updated 2026-12-03 with the commit-`63ebb51` cross-check, §5) · **Auditor:** round-7 review · **Target:** `P2PQuake-C-GTK3-1.1.8-linux-x86_64` from `1-1-8.7z` (repo commit `28a55ec`)
**Reference:** epsp-peer-cs (Windows P2PQuake) source, `api.p2pquake.net` live data
**Instruction honored:** *find and list only — nothing was fixed, no source file was modified.*

---

## 0. Summary

| # | Severity | Finding | Where |
|---|----------|---------|-------|
| R7-1 | **High** | History backfill inserts records in **inverted / scrambled order** and keeps the wrong subset when arrays fill | `epsp_gui.c` `backfill_apply()` L3957-3986 |
| R7-2 | **Medium** | Quake chime ignores the MinScale gate below the threshold: intensity 1-2 ring `P2PQ_Snd1`; gate/mapping conflated | `epsp_gui.c` `on_earthquake()` L1815-1830 |
| R7-3 | **Medium** | Userquake evaluator is **O(n³) per report** (Windows is O(n²)) on the reader thread under `uq_mx` | `epsp_client.c` L2257-2300, L2433-2444 |
| R7-4 | **Medium** | An **old backfilled EEW raises the live red alert banner** on any re-render (e.g. language toggle) | `epsp_gui.c` `eew_apply()` L1935-1939 |
| R7-5 | **Med-Low** | 9611 backfill: **first area of every episode gets code -1** (outer-brace parse bug) → "area -01" row, missing map paint | `epsp_gui.c` `backfill_uq_eval()` L3894+ |
| R7-6 | **Med-Low** | Backfill truncates each API record at **8192 bytes** — a real 124-point 551 already loses 22 points; big quakes lose most | `epsp_gui.c` L3967 + `json_next_object()` |
| R7-7 | Low | Backfilled quake rows miss Windows normalizations (Destination→"3以上", ScalePrompt blanks) | `epsp_gui.c` `backfill_quake()` |
| R7-8 | Low | `backfill_quake` issue-object scan **reads 6 bytes past the closing brace**; leftover no-ops | `epsp_gui.c` L3540-3546 |
| R7-9 | Low | Backfill runs **once per process even if all 5 fetches failed**; Windows re-reads on every Connect | `epsp_gui.c` L3991, `backfill_start()` |
| R7-10 | Low | Own 555 report added to aggregation even with an **empty area-peer dictionary** (Windows null-gates it) | `epsp_client.c` `send_userquake()` L2810+ |
| R7-11 | Low | Every userquake evaluation **update yanks the selection** to the UQ view; Windows never auto-selects live events | `epsp_gui.c` L2155 |
| R7-12 | Med-Low (latent) | `jget_str()` **reads past the end of the buffer** when a `\uXXXX` escape is cut off by end-of-string (`p += 4` skips the NUL) — ASan heap-buffer-overflow | `epsp_gui.c` L355-404 (`p += 4` at L383) |
| R7-13 | Low (latent) | Line-accumulator overflow reset **parses the middle of an oversized line as a new line** (no discard-until-newline state) | `epsp_gui.c` `on_json_input()` L2255 |
| R7-14 | Low (latent) | Userquake key identity is **inconsistent above 255 bytes**: own key stored truncated, remote keys >255 collapse to `""` and dedup against each other | `epsp_client.c` L2525-2530, L2711, L2820-2822, L821-860; `epsp_common.h` L159/162 |
| — | Nit | Shipped `tests/probe_backfill.c` documented build line is missing `epsp_voice.c` (does not link as documented) | `tests/probe_backfill.c` header |
| — | Nit (harness) | `tests/run_tests.sh` launches the client **without stdin redirection** — harmless headless, but hangs under TTY+background (SIGTTIN) | `tests/run_tests.sh` L75-85 |

All round-6 findings (F1-F12, N1) are **verified fixed** in 1.1.8 — see §3.

---

## 1. What was done

1. Extracted `1-1-8.7z` → source is byte-identical to the previous parity tree (`work/win-1.1.8`); `VERSION` = 1.1.8, `EPSP_SOFTWARE_VERSION` = "1.1.8".
2. Clean build + full hermetic suite: **`tests/run_tests.sh` — ALL TESTS PASSED** (62 checks, ASan/UBSan clean).
3. Diffed every source file against v1.1.6 (client 644 lines changed, GUI 1583, voice 126, util 40, common 39) and reviewed each hunk against the Windows reference (`epsp-peer-cs`: `Aggregator.cs`, `SoundPlayer.cs`, `SoundPlayerEEW.cs`, `MediatorContext.cs`, `PeerManager.cs`, `Program.cs`).
4. Verified live-data assumptions against `api.p2pquake.net` (551/552/556/9611 record formats, key ordering, record sizes).
5. Wrote new probes (`/home/z/my-project/scripts/round7-bugs/`) and re-ran the round-6 probes for regression.

---

## 2. New findings (details)

### R7-1 [High] — Backfill history list is inverted and scrambled

**Location:** `epsp_gui.c` `backfill_apply()` L3957-3986; appends via `backfill_quake()` etc. at `st.quakes[st.nquakes]` (end of array).

**Behavior:** The API pages are processed in fetch order (page 0 = newest 100 records first), each page parsed **back-to-front**, and every record is **appended at the end** of the record arrays. Live events, in contrast, are inserted at **index 0** (`on_earthquake()` L1723-1726) and `rebuild_history()` renders index 0 at the top.

**Windows reference:** `WpfClient/Program.cs` `ReadAndAddHistories()` — `items` = pages flattened newest→oldest, then `foreach (item in items.Reverse())` (oldest→newest) and `AddHistory()` does `Histories.Insert(0, obj)` → **newest at top, monotonically descending, cap keeps the newest 100**.

**Probe result** (`probe_18_gui.c` T1, two synthetic pages, hours 1..8 with 8 = newest):

```
resulting st.quakes order (top of history list first):
  [0] 30日05時00分頃     ← page 0, oldest of the newest page
  [1] 30日06時00分頃
  [2] 30日07時00分頃
  [3] 30日08時00分頃     ← the NEWEST record of all, buried mid-list
  [4] 30日01時00分頃     ← page 1 starts (OLDER than everything above)
  ...
  FAIL index 0 (history top) is the NEWEST quake (Windows)
  FAIL list is monotonically newest->oldest (Windows)
```

**Impact:**
- After every fresh connect with network access, the history list is wrong: the oldest of the newest page sits at the top and the globally newest record is buried in the middle.
- When a record type exceeds its 100-entry cap across pages, the **kept subset is wrong** too: the arrays retain page-0 records *plus the oldest tail of page 1*, silently discarding newer page-1 records — not the newest 100 as Windows keeps.
- Blast radius: `eews[0]` is treated as "the newest EEW" by `eew_apply()` (→ R7-4), and the right-panel fallbacks `st.neps > 0 ? &st.eps[0]` (L1015, L1496) show the **oldest** backfilled episode/EEW/tsunami when no row is selected.

---

### R7-2 [Medium] — Quake chime: MinScale gate broken below the threshold

**Location:** `epsp_gui.c` `on_earthquake()` L1815-1830:

```c
else if (sc >= 55)      snd = 4;
else if (sc >= 45)      snd = 3;
else if (sc >= st.minscale) snd = 2;
else if (sc >= 10)      snd = 1;   /* ← rings below MinScale */
...
if (snd >= 0 && st.sound && q->sig_ok) { ... voice_chime_quake(...); }
```

**Windows reference:** `WpfClient/Notifications/SoundPlayer.cs` L89-99:

```csharp
if (scale < earthquakeNotification.MinScale && !foreign) { return; }   // NO sound at all
var soundType = calcSoundType(e.InformationType, scale);              // ≥55→Snd4, ≥45→Snd3, ≥30→Snd2, else Snd1
```

The gate and the clip mapping are **separate** in Windows: below MinScale there is no sound; the mapping thresholds are fixed (30, not MinScale).

**Probe result** (`probe_18_gui.c` T3, stubbed `voice_chime_quake` counts calls):

```
scale-1 quake: +1 chime call(s)  <-- rang        (MinScale = 30, default)
  FAIL intensity 1 (< MinScale 30) does NOT chime (Windows)
scale-3 quake: +1 chime call(s)                  (control, correct)
震源情報 (kind 2): +0 (control, correct)
```

**Impact:**
- Every verified intensity-1/2 quake rings `P2PQ_Snd1` although the shipped default (MinScale 30 = 震度3以上) must silence it — noise the user explicitly opted out of.
- Secondary: the gate is conflated with the mapping. With MinScale lowered to 10/20, a scale-10/20 quake makes the GUI compute `snd = 2` for its dedup state while `voice_chime_quake()` correctly plays Snd1 — so the same-quake "scale was raised, ring again" dedup (`snd == last_snd`) can skip a ring Windows would play.

---

### R7-3 [Medium] — Userquake evaluation is O(n³) per report (Windows: O(n²))

**Location:** `epsp_client.c` — `uq_calc_confidence()` L2257-2300 (the `area_rate` loop calls `uq_count_area()` — itself O(n) — **for every report**), invoked for **every prefix** by `uq_eval_locked()` L2433-2444, on the peer reader thread while holding `cs->uq_mx`.

**Windows reference:** `Aggregator.cs` `Evaluate()` also scans all prefixes, but its `CalcConfidence` builds `GroupBy` dictionaries once per prefix → O(n) per prefix, O(n²) per report.

**Probe result** (`probe_18_client.c`, wall time of one `uq_eval_locked()` call):

```
      n      per-eval   scaling vs n/2
     50        0.15 ms   -
    100        0.50 ms   3.4x
    200        3.16 ms   6.3x
    400       23.75 ms   7.5x     ← cubic (O(n²) would be ~2x)
    800      181.20 ms   7.6x
```

**Impact:** A sustained episode (each peer may report once per 300 s; a real M6+ quake generates hundreds of reports) makes the cost per accepted 555 grow cubically while `uq_mx` is held — 181 ms at n=800, extrapolating to seconds per report around n=2000, blocking **all** reader threads on every 555 and every verified 561 (which also takes `uq_mx` to swap the area-peer dictionary). An attacker with hundreds of legitimately-keyed peers can amplify this into a multi-minute stall of the client's packet processing (self-DoS).

---

### R7-4 [Medium] — Old backfilled EEW raises the live alert banner

**Location:** `epsp_gui.c` `eew_apply()` L1935-1939 — reads `st.eews[0]` as "the newest EEW" and reveals the banner when `e->active && !e->cancelled && e->verified` — all three are true for backfilled records (`backfill_eew()` sets `active=true, verified=true`).

**Windows reference:** the banner (`EPSPQuakeView` EEW area) is driven by live `Client_OnEEW` → `AddHistory` only; `ReadAndAddHistories` never touches any live-alert UI.

**Probe result** (`probe_18_gui.c` T4, one synthetic 556 from 2026/01/01, then `eew_apply()` as the language-toggle re-render path does):

```
backfilled 1 EEW (an ALERT record from 2026/01/01)
EEW banner revealed after re-render: YES
  FAIL an OLD backfilled EEW does not raise the live alert banner
  FAIL banner text stays empty when no LIVE EEW exists
```

**Impact:** after a backfill that contains any non-cancelled EEW (rare but real — e.g. the 2026-11-19 熊本県天草 EEW in the live feed) and any later full re-render (language toggle), a stale EEW from days ago pops the red "緊急地震速報（警報・簡易）" banner and stays until the next live EEW. The history list itself is fine; this is the banner only. Root cause is shared with R7-1: `eews[0]` is the oldest backfilled record, not the newest.

---

### R7-5 [Med-Low] — 9611 backfill: first area of every episode gets code -1

**Location:** `epsp_gui.c` `backfill_uq_eval()` — `strstr(obj, "\"area_confidences\":{")` then `p += 19` lands **on the outer `{` itself** (`"area_confidences\":` is exactly 19 chars), so the loop's `o = strchr(p, '{')` returns `p` — the **outer** brace of `area_confidences`; the key-search `while (kb < o && *kb != '"')` then degenerates (`kb == o`), and the first iteration stores `code = -1` with the first area's count/confidence. Only iterations 2+ parse their keys correctly.

**Windows reference:** `Program.cs` 9611 branch — keys are `e.Key.PadLeft(3, '0')`, every area keeps its real code.

**Probe result** (`probe_18_gui.c` T2, a real record from api.p2pquake.net with 18 non-empty areas, first key "115"):

```
area[0] code=-1 count=1 conf=0.005     ← "115" lost
area[1] code=120 ... area[5] code=151  ← correct
  FAIL every backfilled area has a real code >= 0
```

**Impact:** every backfilled userquake episode shows a bogus "area -01 (N件) X%" row in the confidence panel and never paints that area on the map; the first real area is effectively dropped from the display set.

---

### R7-6 [Med-Low] — Backfill truncates API records at 8192 bytes

**Location:** `epsp_gui.c` `backfill_apply()` L3967 — `char obj[8192]` per record; `json_next_object()` silently truncates (`if (n >= outsz) n = outsz - 1;`).

**Live-data check:** of the last 100 real 551 records, **2 already exceed the cap** (11885 bytes / 108 points and 14009 bytes / 124 points — both mere intensity-3 quakes of the Nov 2026 熊本県天草・芦北 swarm). A major quake with 1000+ observation points produces a ~100 KB record.

**Probe result** (`probe_18_gui.c` T5, against the real fetched page):

```
biggest record: 124 points, backfill kept 102 areas
  FAIL a >8KB 551 record keeps ALL its points
```

**Impact:** exactly the quakes users care about most backfill with a truncated `points` list — fewer detail rows, less map painting than Windows (which keeps every point). Header fields (time, hypocenter, scale) precede `points` in the API's key order, so they survive; the loss is points-only. No crash, no corruption — silent data loss.

---

### R7-7 [Low] — Backfilled quake rows miss Windows display normalizations

**Location:** `epsp_gui.c` `backfill_quake()` (vs `Program.cs` ReadAndAddHistories):

- Windows: `if (InformationType == Destination) Scale = "3以上";` — the C port leaves Destination (震源情報) quakes showing scale "不明".
- Windows: ScalePrompt rows get blanked `Depth`/`Magnitude` — the C port shows "50km"/"3.5" for them.
- Cosmetic: the C port formats occurred as "d日HH時mm分頃" (with 頃) while Windows backfill uses "d日HH時mm分".

Impact: minor display divergence for backfilled rows only; live 551 rows are unaffected.

### R7-8 [Low] — `backfill_quake` issue-object scan over-reads

**Location:** `epsp_gui.c` L3540-3546 — `memcpy(sub, p + 8, (size_t)(e - p - 1))` copies from the `{` for 8 bytes **more** than the issue object's content (6 bytes more than the braced object), reading **6 bytes past the closing `}`** (the copy includes `{...}` plus trailing text such as `,"id":"…`). In practice the bytes are still inside the heap page buffer and the first `"type"` match is the correct one, so no wrong output was observed — but it is an out-of-object read that only works by accident of the surrounding JSON. Two leftover no-ops sit around it: the leading top-level `jget_str(obj, "type", …)` (real 551 records have no top-level `type` key, so it never fires) and the `(void)is;` below the block.

### R7-9 [Low] — Backfill runs once per process, even after total failure

**Location:** `epsp_gui.c` `backfill_apply()` L3991 (`st.backfilled = true` unconditionally) + `backfill_start()` gate. If the machine is offline (or curl missing) at join time, all five fetches fail, `backfilled` is still set, and the history is never re-seeded for the whole session. Windows re-runs `ReadAndAddHistories()` on every `Connect()`.

### R7-10 [Low] — Own 555 counted even with an empty area dictionary

**Location:** `epsp_client.c` `send_userquake()` L2810+ adds the own report to the local aggregation gated only on `area_pos_find(cs->opt.area)`. **Windows:** `MediatorContext.SendUserquake()` L287 — `if (areaPeerDictionary != null) aggregator.AddUserquake(...)`. Before the first verified 561 arrives, the C port counts the own report while Windows does not; if a dictionary arrives within the same 40 s episode the C count/confidence runs one report ahead of Windows.

### R7-11 [Low] — Selection yanked to the userquake view on every evaluation update

**Location:** `epsp_gui.c` `on_userquake_eval()` L2155 — `select_hist(SEL_UQ)` runs on **every** eval event, i.e. once per accepted 555 once an episode is above level 3 (dozens of times for a real episode). Windows never changes the selection on live events (`Client_OnEarthquake/OnEEW/OnTsunami` just `AddHistory`). A user reading a tsunami or quake detail while reports stream in is repeatedly flipped back to the userquake view. (Inherited from the 1.1.6 raw-report behavior, but the eval path fires far more often.)

### R7-12 [Med-Low, latent] — `jget_str()` over-reads past the buffer on a truncated `\uXXXX` escape

*(Found by the external “Bug Hunt Report” in commit `63ebb51`; independently reproduced here — see §5.)*

**Location:** `epsp_gui.c` L355-404 — in the `case 'u':` branch the hex loop stops at the NUL (`for (k = 1; k <= 4 && p[k]; k++)`), but the consumer then does `p += 4; … p++;` unconditionally whenever at least the parse "succeeded" with `v != 0xFFFFFFFF` — jumping **past the NUL terminator** (for `"abc\u12` it lands 2 bytes beyond a 17-byte buffer). The `while (*p …)` loop then reads out of bounds. The non-hex guard (`v = 0xFFFFFFFF → '?'`) only fires when a *present* character is non-hex — not when the string simply ends.

**Probe result** (`probe_bh2_jget.c`, exact-size heap copy like the backfill path's `strdup`, ASan build):

```
A control complete escape "ab\u3042": "abあ"  (clean)
B control non-hex after escape: "ab?12zz"       (clean)
C truncated "abc\u12" at end-of-string:
==ERROR: AddressSanitizer: heap-buffer-overflow READ of size 1
    #0 jget_str epsp_gui.c:361
    1 bytes after 17-byte region
```

**Reachability:** the client-emitted JSON never contains `\u` escapes (`json_escape()` passes raw UTF-8), so the live pipe path cannot trigger it. The one shipped route for third-party JSON through `jget_str()` is the **history backfill** (`backfill_quake()`/`backfill_eew()`/`backfill_uq_eval()` call it on `strdup`'d exact-size copies of `api.p2pquake.net` records) — protected by HTTPS, so only a compromised/malicious API endpoint could feed it a truncated escape. Latent memory-safety defect, not attacker-reachable through the P2P network.

### R7-13 [Low, latent] — Accumulator overflow resets mid-line and parses garbage as a fresh line

*(Found by the external “Bug Hunt Report”; confirmed by code reading.)*

**Location:** `epsp_gui.c` `on_json_input()` L2255 — `if (accn + bytes >= sizeof acc) accn = 0;` discards the accumulated partial line **and** starts the current 32 KB chunk at offset 0, so a middle slice of an oversized line is dispatched to `dispatch_line()` as if it were a complete line. Correct behavior is a "discard until next newline" state. Requires a single line >256 KB, which only the child client can write into this pipe (the client's own emit cap is 1 MB, so a mega-record could in principle overflow it); misparsed slices are almost certainly dropped as non-JSON. Cosmetic-to-latent.

### R7-14 [Low, latent] — Userquake key identity inconsistent above 255 bytes

*(Found by the external “repository audit”; confirmed in code and by probe.)*

**Location:** four representations of the same key disagree: `store_keys()` strndup's the server key at **full packet length** (unbounded, `epsp_client.c` L856); `send_userquake()` copies it into `char pub[2048]` (L2711), sends the **full** key on the wire, but stores the own report locally with `snprintf(… pub[256] …)` (L2820-2822) — **truncated at 255**; `on_userquake()` accepts a remote identity only when `flen[2] < 256` and otherwise leaves it `""` (L2525-2530), so **all oversized remote identities collapse to the same empty string**.

**Probe result** (`probe_audit_pub.c`, `on_userquake` driven directly, sig_ok=true):

```
216-char controls (real RSA-1024 size): 2 of 2 accepted
300-char keys (distinct X / Y):        1 of 2 accepted  → "duplicate key — dropped"
```

**Reachability:** none with network-valid packets today — `epsp_verify_userquake()` requires the per-peer pub key to be **signed by the network peer proof key**, which only signs server-allocated RSA-1024 keys (216 base64 chars, fits in 256). It is a forward-compatibility landmine of exactly the round-6 N1 class (`pub[160]` broke every real RSA-1024 key; `pub[256]` would break any future ≥256-char key the same way: userquake collapses to ~one report network-wide). The audit's quoted GCC `-Wformat-truncation` warning ("writing up to 2047 bytes into a region of size 256") did not reproduce on GCC 14.2 (analysis is version-dependent), but the underlying truncation is real.

### Test-suite nits

- `tests/probe_backfill.c`'s documented build command omits `epsp_voice.c` — the probe fails to link as documented (undefined `voice_*` references). Linking `epsp_voice.c` or providing stubs works. Product code is unaffected.
- `tests/run_tests.sh` launches the client without stdin redirection (see §5.2) — harmless in headless/CI runs, hangs only under TTY+background (SIGTTIN).

---

## 3. Round-6 findings — regression status (all fixed)

| Old # | Finding | Status in 1.1.8 | Evidence |
|---|---|---|---|
| F1 [High] | areas[] double CP932→UTF-8 conversion | **Fixed** — `probe_areas_json`: injected CP932 `*千代道区` (the probe's own bytes) comes out clean UTF-8 in the JSON `areas[]` | rerun of round-6 probe |
| F2 [Med] | emit_jsonf 8192-byte truncation | **Fixed** — dynamic exact-size buffer (with 1 MB cap); probe emits a 9329-byte body intact (300 areas) | rerun + code |
| F3 [Med] | unverified 561 overwrites total_peers/net_size | **Fixed** — `any && sig_ok` gate client-side; GUI gates `areapeers` on `sig_ok` (probe: "not reproduced") | rerun + code |
| F4 [Med] | unverified 561 / forged 954 rings the bell | **Fixed** — 950/951 deprecated & silent; chime paths all `sig_ok`/`verified`-gated | code |
| F5 [Med-Low] | 950/951 old protocol treated as real alarm | **Fixed** — `legacy_only` → ignored (Windows-parity), still relayed | code |
| F6 [Low-Med] | sound mapping wrong (digit fallback, Snd9 misuse) | **Fixed** — `calcSoundType` table ported correctly in `voice_chime_quake()`; Snd9 = userquake only (but see **R7-2**: the GUI-side gate is wrong) | code |
| F7 [Low-Med] | GUI sums running users count | **Fixed** — history rows are evaluation episodes; raw reports only feed the 40 s map overlay | code |
| F8 [Low-Med] | `(int)HUGE_VAL` UB in jrecv | **Fixed** — new guard `if (left < (double)tmo_ms / 1000.0)`; e2e join tests pass (note: the old `probe_jrecv_hugeval` "CONFIRMED" output replicates the *1.1.6* algorithm shape, not the current code) | code + suite |
| F9 | version string stale | **Fixed** — "1.1.8" | `epsp_common.h` L28 |
| F10 | area_name fallback not thread-safe | **Fixed** — `static __thread` | code |
| F11 | display truncation (512B/448B/120 lines) | **Fixed** — dynamic emit, 16 KB detail buffer | code |
| F12 | strtol overflow sum in 561 | **Fixed** — per-item clamp `0..1e6`, total clamp 1e8 | code |
| N1 [High] | pub[160] truncates every real 555 key | **Fixed** — `pub[256]` in both `uq_ent_t`/`uq_key_ent_t`; distinct keys all accepted | `probe_userquake_pub` rerun |

Windows-parity items introduced in 1.1.8 were also re-verified against the C# reference: the Aggregator port (`CalcConfidence` formulas, 40 s episode semantics, `IsDetecting`/OnNew, `confidenceValue` table, area display-set rules), the EEW voice sequence (cancelled / no-areas / areas-twice-then-guidance exactly matches `SoundPlayerEEW.PlayEEW`), tsunami chime on 解除 (matches `MediatorContext_OnTsunami`), 950/951 deprecation, `AreaPeerDictionary` sig_ok gating and per-area storage, `SendUserquake` zero-peer + local-count semantics (modulo R7-10), and the 9611 confidence>0 filter. The 39-assertion NUnit-derived confidence suite (`tests/probe_uq_confidence.c`) continues to pass inside `run_tests.sh`.

---

## 4. Verification environment

- Build: `cc -O2` clean, `tests/run_tests.sh` **ALL TESTS PASSED** (62 checks, ASan/UBSan clean).
- GUI probes run under `Xvfb :99` against the real GTK3 build (GTK sysroot now persisted at `/home/z/my-project/gtkroot`); demo `--hold-uq` screenshot renders the new episode UI correctly (episode row, per-area confidence bars, 集計中 badge, map tint).
- Live API data: `api.p2pquake.net/v2/history` (551/552/556/9611) used for format verification and the T2/T5 probes.
- Probe sources: `/home/z/my-project/scripts/round7-bugs/probe_18_gui.c` (T1-T5), `.../probe_18_client.c` (T6), `.../probe_bh1_cum.c`, `.../probe_bh2_jget.c`, `.../probe_audit_pub.c`, plus round-6 probes rerun from `/home/z/my-project/scripts/round6-verify/`.
- **Re-verification pass (2026-12-02, after the initial report):** full clean rebuild, suite 62/62 PASS, and all probes re-run against freshly fetched live API pages — every GUI check (T1-T5) reproduces bit-for-bit (`area[0] code=-1`, scale-1 chime rings, stale-EEW banner revealed, 124-point record truncated to 102 areas), T6 again shows cubic scaling (170 ms @ n=800), and the round-6 regression probes (F1 clean UTF-8 `areas[]`, F2 300-area emit intact, F3 forged-561 not reproduced, N1 four distinct keys all accepted) confirm the fixed table in §3.

---

## 5. Cross-check: external reports added in repo commit `63ebb51`

Commit `63ebb51` ("BH", 2026-12-02, the only commit after the audited `28a55ec`) adds two
markdown reports by other auditors. Every claim in them was checked against the 1.1.8 code;
results below. Probes: `probe_bh1_cum.c`, `probe_bh2_jget.c`, `probe_audit_pub.c`.

### 5.1 "PoS-iOS (P2PQuake C GTK3 1.1.8) — Bug Hunt Report.md"

| Their claim | Verdict |
|---|---|
| Bug 1 "high": userquake evaluation crawls (their table: 250→0.34 s, 500→4 s, 1000→61 s cumulative; "did not finish 280 s" at 2000) | **Confirmed — same defect as my R7-3.** Their cumulative numbers reproduce within constants (my rerun: 250→0.40 s, 500→5.58 s, 1000→83.78 s; per-doubling ratio 14-15x → quartic cumulative = cubic per report, matching R7-3's per-eval measurements). Their sub-claims also check out: the report array has **no size cap** (realloc doubling only), and the "level is monotonic per episode" comment they rely on for the cached-level fix exists at `uq_eval_locked()`. |
| Bug 2 "medium, latent": `jget_str()` OOB read on truncated `\uXXXX` (ASan, `{"name":"abc\u12`) | **Confirmed — new finding R7-12.** Reproduced independently: ASan heap-buffer-overflow READ 1 byte past a 17-byte region at `epsp_gui.c:361`. Their reachability assessment ("cannot be triggered from the shipped client") is correct for the client pipe and slightly understated for the backfill path (see R7-12). |
| Bug 3 "low": accumulator overflow resets mid-line (`accn = 0`, keeps appending) | **Confirmed by code reading — new finding R7-13.** `on_json_input()` L2255 does exactly what they describe; no discard-until-newline state exists. |
| "Noise": cppcheck `kept.port` warning is a false positive; the four `-Wformat-truncation` warnings only cut already-bounded strings | **Agreed.** The four warnings reproduce on GCC 14.2 (`send_userquake` pkt assembly, `leave_quiet`/`echo` field buffers, `join` peer_id) — all are `snprintf` writes bounded by the destination, i.e. content truncation at worst, no memory-safety issue. |
| 17,000-packet network fuzz with no sanitizer findings; suite passes once DNS resolves | Consistent with this audit's ASan-clean 62/62 suite run; not independently re-run (their harness was not in the commit). |

### 5.2 "PoS-iOS repository audit.md"

| Their claim | Verdict |
|---|---|
| Finding 1 "Medium-low": public-key identity truncation / inconsistent deduplication (`store_keys` unbounded strndup vs `pub[256]`; send full / store truncated; remote >255 → `""` collapse) | **Confirmed in code and by probe — new finding R7-14**, with one material correction: **not reachable with network-valid packets today**, because `epsp_verify_userquake()` requires the pub key to be signed by the network peer proof key, which only signs server-allocated RSA-1024 keys (216 base64 chars < 255). Probe: two distinct 300-char keys → 1 of 2 accepted ("duplicate key" drop); 216-char controls → 2 of 2. Severity adjusted to **Low (latent)** — an N1-class forward-compat landmine, not a live defect. Their quoted GCC warning ("up to 2047 bytes into a region of size 256") did not reproduce on GCC 14.2 (version-dependent analysis); the underlying truncation is real regardless. |
| Finding 2 "Low": `run_tests.sh` launches the client without stdin redirection; harness "did not complete its assertions" | **Partially confirmed.** The missing `</dev/null` is real (client launched with `> log 2>&1` only, `epsp_client.c` `stdin_thread()` reads STDIN). But the failure did **not** reproduce here: the suite passes 62/62 headless **even with a never-EOF pipe stdin**. The hang requires a TTY *and* the client in a background process group (SIGTTIN stops the process) — an environment-specific harness robustness gap, not a "non-TTY" defect as titled, and not a product bug. Trivial fix (`</dev/null`) still worth applying. |
| Finding 3: repository contains no iOS/Xcode project (name vs content mismatch) | Factual; scope observation, not a code defect. Known since round 6. |
| Build with `-Wpedantic -Wconversion -Wshadow …` succeeds; selftests pass | Consistent with this audit's clean `-Wall -Wextra` build and passing suite. |

### 5.3 Net effect on this bug list

- R7-3 is **corroborated** by an independent auditor (same root cause, independent measurements).
- Three genuinely new findings were adopted with independent verification: **R7-12** (ASan-proven OOB read), **R7-13** (accumulator resync), **R7-14** (key-identity inconsistency above 255 bytes, latent).
- One harness nit adopted (stdin redirection, §0 table).
- No claim in either external report contradicts any finding R7-1…R7-11 or the round-6 "all fixed" table.

**No fixes were applied** — this document is the requested list only.
