# TEST REPORT 1.3.2 (round 26 — v1.3.1 persona-report fixes)

**Date:** 2026-12-08
**Tree:** `work/fix-1.2.2` @ VERSION 1.3.2
**Suite:** `tests/run_tests.sh` (full acceptance suite, round-26 block
wired in)
**Host:** x86-64 Linux sandbox, GCC 14.2.0, bundled GTK3 root,
Xvfb + python-xlib for the behavioral probes

## 1. Full acceptance suite — 83/83 PASS

`ALL TESTS PASSED`, zero FAIL lines, including:

```
  PASS: JST round-trip + strict time grammar
  PASS: CLI validation (9 checks)
  PASS: dedupe cap, audio lock, round-5 units
  PASS: hermetic fake-network test (26 checks)
  PASS: scenario A/B/C (obsolete server, empty 155, dial top-up)
  PASS: round-7/9/10 regressions
  PASS: NUnit ports (26 + 18 + 69 checks)
  PASS: round-15/16/17/18/19/20 regressions
  PASS: round-21 elderly-audit round: demo spawn guard, layout, labels, min size
  PASS: round-22 fake-network audit round / round-23 tsunami row + backfill parity
  PASS: round-24 Phase 2 shell parity: 状態 page, tray icon, toast activation
  PASS: round-25 v1.3.0 audit: unified state, bare values, NavigationView bar, areapeers filter
  PASS: round-26 v1.3.1 persona fixes: post-send feedback, 551 summary gate   <- NEW
  PASS: round-12 launcher arch gate
  PASS: Windows parity gate (14 manifest checks, v0.35.13)
  PASS: strict build (F-03 profile): all 5 sources warning-free
```

83 PASS lines total (82 prior + the round-26 block).  One prior gate
was re-pinned, not regressed: round-19's R19-E calls `on_yureta()` in
the READY state to assert the pipe write; since v1.3.2 that call also
shows the Windows post-send modal message, so the test now installs a
timer that answers the dialog before asserting the write.  The
assertion itself (exactly one `\n` byte) is unchanged.

## 2. Round-26 block detail (`tests/round26_regress.sh`)

```
== unit_round26_client (551 summary gate, ASan+UBSan) ==
  PASS: round-26 client units (R26-A/B) — ASan+UBSan clean
  PASS: BUG-131-02 truncated-summary case executed
  PASS: BUG-131-02 field-count case executed
== unit_round26_gui (post-send dialog, ASan+UBSan) ==
  PASS: round-26 GUI unit (R26-C) — ASan+UBSan clean
  PASS: BUG-131-01 post-send dialog executed
  PASS: BUG-131-01 dialog screenshot captured (screenshots/post_send_dialog_132.png)
== S1: 551 gate sits before allocation/emit in on_earthquake ==
  PASS: on_earthquake: gate < first allocation < emit_jsonf
== S2: Windows post-send message after a successful write ==
  PASS: on_yureta: modal 「地震感知情報を発信しました。」 after the send
== S3: no pre-send confirmation in on_yureta ==
  PASS: on_yureta: no confirmation step before write (Windows parity)
ROUND-26 REGRESSION: ALL PASSED
```

Unit detail:

- **R26-A** the 551 gate accepts the official 11-field layouts
  (normal quake, tsunami=1 + kind=4, 震度速報 with empty
  epicenter/magnitude) and rejects the 3-field truncated summary, the
  empty body, a 12-field summary, non-numeric tsunami, non-numeric
  kind, empty tsunami and empty kind.
- **R26-B** `slice_is_digits` primitives (digits, empty, mixed).
- **R26-C** with the exact `uq_report_ready()` preconditions set,
  `on_yureta()` writes the report byte to the client pipe AND shows
  the modal post-send message; the harness answers it from a timer.

## 3. Live fake-network evidence for BUG-131-02

A real `epsp_client` (VERSION 1.3.2, connect shim to a local fake
directory server) received the reporter's 31-packet scenario
(`scenario_peer.py`, GAP = 1 s).  Full excerpt:
`docs/EVIDENCE-1.3.2-551-gate.txt`.

```
[06:02:24] peer id assigned — network size: 100
[06:02:50] 551 ignored: malformed summary (6 fields)
[06:02:51] 551 ignored: malformed summary (3 fields)
[06:02:52] 551 ignored: malformed summary (1 fields)
[06:03:19] bye (stats: rx_551=13 rx_552=7 rx_555=0 rx_561=6 relay=0 dup=0 bad_sig=26)
```

The three ignored packets are exactly the reporter's P-07 rows:
the 6-field `GARBLE-random-high-bytes` packet (the
`?≠ヤ??㊧炎旧克署葬灯楓利…` mojibake row), the 3-field truncated
summary (`12時34分頃 ? ? M?`) and the empty body (`?`).  They no
longer produce a console quake block, a JSON event or a history row.
The remaining 10 earthquake events have the official 11-field shape;
the reference client emits those too.

## 4. Visual check — BUG-131-01

`screenshots/post_send_dialog_132.png` (captured by the GUI unit on
Xvfb): the modal dialog reads 「地震感知情報を発信しました。」 with an
OK button, the same message the Windows client shows in
`Program.cs Window_OnUserquake`.

## 5. Version and build

- `VERSION` = 1.3.2; `epsp_common.h` fallback = 1.3.2.
- `make clean && make` rebuilt `epsp_client` and `epsp_gui`; both
  binaries embed `1.3.2` (checked with `strings`).
- The full suite's strict F-03 build gate reports all 5 sources
  warning-free.
