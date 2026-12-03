# Fix report — v1.1.9 (round 9: round-7 bug list)

Date: 2026-12-03
Base: v1.1.8 (`P2PQuake-C-GTK3-1.1.8-linux-x86_64.zip`, repo commit
`28a55ec` / `1-1-8.7z`).

Scope: every finding of the round-7 audit (`BUG-LIST-1.1.8.md`, R7-1…
R7-14) plus the two test-suite nits.  The fix started from the
mid-work `TMP.7z` workspace (commits `e9840f0`/`0e8a05f`), was
completed (missing test runner, unfinished users-count fix, dead
exploratory block) and fully re-verified.

Legend: `[T]` = covered by `tests/run_tests.sh` (now 63 checks),
`[M]` = measured by a probe, `[R]` = reference-verified
(epsp-peer-cs), `[L]` = verified against live `api.p2pquake.net` data.

---

## 1. R7-1 — History backfill order and cap  [T][L]

`backfill_apply()` walked each fetched page back-to-front and appended
at the end of the record arrays, so the history list came out inverted
and scrambled, and the 100-row cap kept the wrong subset.

Fix: `backfill_ingest()` (split out of `backfill_apply` for
testability) walks the five pages in **fetch order** and the records
inside each page in array order — the API is already newest-first —
appending below any live rows.  The result matches Windows
`ReadAndAddHistories` (`items.Reverse()` + `Insert(0)`): newest at
index 0, strictly descending, cap keeps the newest 100.

Verified with a synthetic two-page episode (8 records, newest-first
assert) and 120 records → capped at the newest 100.

## 2. R7-2 — Quake chime: gate and mapping are now separate  [T][R]

Below MinScale the GUI rang `P2PQ_Snd1` for intensity 1/2 quakes.
Windows `SoundPlayer` returns **before** `calcSoundType` when
`scale < MinScale` (no sound at all), and the clip mapping uses fixed
thresholds (≥55 Snd4, ≥45 Snd3, ≥30 Snd2, else Snd1; Foreign → Snd0).

Fix: new `quake_sound_index()` ports the two decisions exactly:
silent for kind 0/2/unknown, the MinScale gate first (遠地 exempt),
then the fixed mapping.  All 16 gate/mapping combinations are asserted
in `tests/unit_round7_gui.c`.

## 3. R7-3 — Userquake evaluation is now O(n) per report  [T][M]

`uq_eval_locked()` re-evaluated every prefix with per-report inner
scans: O(n³) per report (quartic per episode), on the reader thread
under `uq_mx` — 170 ms per report at n=800, minutes for a real
episode.

Fix: `uq_best_level()` evaluates **all prefixes in one pass** with
incremental per-area / per-region counters (the level of a prefix can
only grow, so the running max is exact; early-exit at level 4).
`uq_calc_area_confidences()` was rewritten the same way (per-area
count table, incremental bounding box for the ±35/±45 proximity rule,
prefecture/region aggregate tables computed once).  The per-prefix
`uq_calc_confidence()` is kept as the reference for tests.

* Equivalence: the `uqdiff` differential harness (4000 randomized
  scenarios: random peer dictionaries, bursty report streams, 9xx
  areas, absent areas) — **0 mismatches**, both for the best level and
  for the full area-confidence result set.
* Speed: 800 reports 86.7 ms → **0.067 ms**; 3000 reports 0.175 ms;
  20000 reports 1.1 ms (was: minutes).
* The report array is now capped at `UQ_MAX_REPORTS` (20000).

## 4. R7-4 — Backfilled EEW no longer raises the live banner  [T]

`eew_rec_t` gains a `live` flag: set only by the live stream
(`on_eew`), never by `backfill_eew()`.  `eew_apply()` shows the banner
only for a live newest EEW.  A stale API EEW still appears in the
history list (with its time) but can never pop the red alert banner on
a re-render.

## 5. R7-5 — 9611 backfill: the first area keeps its code  [T][L]

`p += 19` stopped ON the outer `{` of `area_confidences`, so the first
iteration's key search degenerated and stored `code = -1`.  Now
`p += 20` (past the brace).  Verified against a live 9611 record
(18 non-empty areas, first key "115" — parsed, not -1).

## 6. R7-6 — Backfill no longer truncates records at 8 KB  [T][L]

`json_next_object_range()` returns the record's exact content span;
`backfill_ingest()` copies it into an exact-size heap buffer.  The
fixed 8192-byte `obj` (which cut a real 124-point 551 to 102 areas)
is gone; the bounded `json_next_object()` wrapper remains for tests.
Verified with a live 124-point record: **124 points kept**.

## 7. R7-7 — Windows display normalisations for backfilled rows  [T]

`backfill_quake()` now blanks Depth/Magnitude for ScalePrompt rows,
shows "3以上" for Destination rows, and formats occurred as
`d日HH時mm分` (no 頃) — exactly the `ReadAndAddHistories` behaviour.

## 8. R7-8 — issue-object scan stays inside the object  [T]

The issue-type copy now spans exactly the object's content (first byte
after `{` up to its matching `}`); the old copy ran 6 bytes past the
brace.  The leftover no-ops (top-level `type` read, `(void)is`) are
gone.  The unit test builds a 551 with `issue` as the LAST member so
an over-read would run past the record end — ASan-clean.

## 9. R7-9 — Failed backfill retries on the next join  [T]

`backfill_ingest()` reports how many pages were JSON arrays;
`st.backfilled` is set only when at least one page succeeded.  Offline
/ no curl ⇒ "history backfill failed (will retry on next join)".
Bonus (Windows `DisconnectionComplement`): after a disconnect of
≥ 30 min the next join clears the record arrays and re-backfills.

## 10. R7-10 — No aggregation before an area-peer dictionary exists  [T][R]

Both `on_userquake()` and `send_userquake()` now gate the local
aggregation on `cs->ap_n > 0` as well as `area_pos_find()` — the
Windows `MediatorContext` gate
(`if (areaPeerDictionary != null)`).  The raw event is still emitted
(and now correctly counts the reporter, see §12).

## 11. R7-11 — Selection no longer yanked to the userquake view  [T]

`on_userquake_eval()` calls `select_hist(SEL_UQ)` only when the user
is already on the userquake view or has nothing selected — never
pulling them away from a quake/EEW/tsunami detail.

## 12. R7-14 — Reporter identity is key-length independent  [T]

The 多重発信 identity is now `SHA-256(full wire key)` (64 hex chars,
`uq_key_id()`), used by BOTH the receive path and the own-report path:
a key of any length ≤ `UQ_KEY_WIRE_MAX` (4096) keeps a stable, unique
identity; longer or empty key fields are dropped as malformed.  The
round-6 N1 class of bug (fixed-size copies collapsing identities)
cannot recur.  Verified: two distinct 299-char keys → two reporters;
same key within 300 s → duplicate; empty / >4096 → dropped.

The raw event's users count now includes a reporter whose report could
not be aggregated (no peer table yet / unmapped area / list at cap):
the event no longer claims "0 users" for a real, verified report.

## 13. R7-12 — `jget_str()` no longer reads past the buffer  [T]

A `\uXXXX` escape cut off by the end of the string had `p += 4` jump
past the NUL (ASan heap-buffer-overflow).  The parser now counts the
hex digits: fewer than 4 ⇒ the malformed escape is replaced by `?`
(also for lone surrogates D800-DFFF, which are not valid UTF-8).
ASan-clean on the exact input that crashed before.

## 14. R7-13 — Oversized JSON lines are discarded whole  [T]

`on_json_input()` used a `jline_t` state machine (`jline_feed()`): a
line that would not fit the (now 1 MB+) buffer is discarded up to its
newline and reported in the log, instead of having its tail parsed as
a fresh line.

## 15. Test-suite nits  [T]

* `tests/probe_backfill.c`'s documented build line now includes
  `epsp_voice.c` (and links).
* New `tests/round7_regress.sh` builds and runs the round-7 unit tests
  (client + GUI, ASan/UBSan) and is wired into `tests/run_tests.sh`
  (63 checks total, all passing).  The runner redirects the client's
  stdin in the hermetic join test (TTY/SIGTTIN robustness).

---

## Verification summary

* `tests/run_tests.sh` — **63/63 PASS** (ASan/UBSan clean), including
  the new round-7 unit tests.
* `tests/round7_regress.sh` — all round-7 checks pass (17 client, 36
  GUI assertions).
* uqdiff differential harness — 4000 randomized scenarios,
  **0 mismatches** old-vs-new evaluation.
* Round-7 probe suite (external probes, live API data):
  backfill order, first-area code, chime gate, stale-EEW banner,
  124-point record, jget_str ASan, key identity — all pass on the
  fixed tree.
* Round-6 regression probes (F1/F2/F3/N1) — still pass (no
  regressions).
* GUI `--demo --hold-uq` screenshot renders the episode UI correctly
  under Xvfb.
