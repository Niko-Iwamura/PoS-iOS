# FIXES v1.2.0 — round 9: the Windows notification model

Date: 2026-12-03
Baseline: v1.1.9 (round-7 fixes, validated against Windows P2PQuake
v0.35.11 in `WINDOWS-VALIDATION-1.1.9.md`).
Scope: "make it more Windows-like and less buggy" — the presentation
paths the earlier rounds had not yet compared against the reference:
the per-type notification settings, the view-switching behavior, the
toast texts, the tsunami category model, and the EEW ordering.

Reference: `p2pquake.7z` (P2PQuake v0.35.11 binary release +
`P2PQuake.json` shipped defaults) and the source it is built from
(`p2pquake/epsp-peer-cs`), checked at tag **v0.35.11** and, where the
current release differs, **v0.35.13** (both verified in this round;
each choice is flagged below).

---

## 0. Summary

| # | Change | Windows evidence |
|---|---|---|
| R9-1 | Per-type notification settings matrix (有効/表示/通知を表示/音を鳴らす × 4 types + EEW 読み上げ) | `Setting.xaml` 通知設定 grid, `Configuration.cs` Notification classes, shipped `P2PQuake.json` (all ON) |
| R9-2 | Activator parity: qualifying events switch the view; 表示 raises the window | `Activator.cs` Select/Activate (missed by round 7 — see §3) |
| R9-3 | Desktop notifications (toasts) with the reference text formats, via `notify-send` | `Notifier.cs` |
| R9-4 | 552 per-region categories (`regions2`) + category-grouped panel with Tsunami.xaml banners | `PeerManager.RaiseTsunamiEvent`, `EPSPTsunamiView`, `Tsunami.xaml` |
| R9-5 | EEW wire order (unsorted areas, first-on-wire hypocenter) | `RaiseEEWEvent` `.First()`, LINQ order preservation |
| R9-6 | Enabled gates each type's chime/voice (not only Sound) | `SoundPlayer.cs` Enabled-before-Sound checks |

All changes are covered by new regression units (round 9) on top of
the existing suite; `tests/run_tests.sh` passes end-to-end under
ASan/UBSan.

---

## 1. R9-1 — the 通知設定 matrix

**Windows.** The 設定 page renders notification settings as a matrix
(`Setting.xaml`): columns 地震情報 / 地震感知情報 / 津波予報 /
緊急地震速報（β）, rows 有効 / 表示 / 通知を表示 / 音を鳴らす /
音声読み上げ (EEW only), plus per-column テスト表示 buttons.  The
shipped `P2PQuake.json` has every flag ON (and
`EarthquakeNotification.MinScale = 30`).

**v1.1.9.** A single global 音を鳴らす switch, one voice switch, and
no 通知/表示 distinction.

**v1.2.0.** The 表示・通知 tab now carries the same matrix as a
GtkGrid of 16 check buttons plus the EEW voice toggle (the existing
音声読み上げ), column headers and row labels verbatim from the
reference.  `gui.ini` stores `ntf_<type>_{enabled,show,notice,sound}`;
a v1.1.9 `sound=0` seeds all four sound switches (explicit
`ntf_*_sound` keys always win, and the legacy seed is skipped entirely
once any per-type key exists).  Turning 有効 off disables the type's
other switches — the `IsEnabled` bindings of the reference page.

## 2. R9-3 — desktop notifications (toasts)

**Windows.** `Notifier.cs` shows a toast per information type, gated
by Enabled + Notice (+ the quake scale gate, 震源情報 counted as 30,
遠地 exempt with the Foreign option):

* Quake — title `{種類} ({発震時刻} 震度{震度})` (no scale for
  震源情報/遠地), body: 震度速報 → `震度{max}: {max-group areas}`
  where the group comes from `OrderBy(ScaleInt).Reverse().GroupBy
  (Scale).First()` (highest scale, REVERSED wire order); otherwise
  `{震源} (深さ{深さ}, M{マグニチュード}) {津波文言}` with the
  DomesticTsunamiType wording.
* Tsunami — 取消 → `津波予報 解除` / `津波予報はすべて解除されました。`;
  otherwise `津波予報` with the max-category group, `＊` for
  IsImmediately regions and ` ほか` when more regions exist.
* EEW — `緊急地震速報（警報） 部分配信`, `震源: …` +
  `強い揺れに警戒: …` (no IsCancelled branch: 取消 toasts too).
* Userquake evaluation (OnNew only) — `「揺れた！」報告（地震感知情報）`
  with `主な地域:` top-3 areas by confidence.

**v1.2.0.** `notify_send()` (new in `epsp_voice.c`, double-forked
`notify-send -a P2PQuake`, silent no-op when the desktop has none)
driven by four builders that reproduce the reference texts character
for character, including the reversed max-group order of the 震度速報
body.  Verified by the round-9 GUI units against a recording stub
(title+body asserted for all four types plus 取消 cases).

## 3. R9-2 — Activator parity (correcting R7-11)

Round 7's R7-11 concluded "Windows never moves the selection on a
live event" because the WPF client has one interleaved list — that
analysis missed `WpfClient/Notifications/Activator.cs` (a
case-sensitive grep for `EarthquakeNotification\.Show` did not match
`earthquakeNotification.Show`).  The real behavior:

* Every Enabled event **Select()s its row** — the settings caption
  「ウィンドウを表示しているときに通知条件を満たした場合、表示が通知
  対象の情報に切り替わります」 describes exactly this.
* With the type's 表示 flag it additionally **Activate()s**: show,
  un-minimize, focus.
* Quake gate: Unknown skipped, 震源情報 counted as scale 30
  (震源情報は震度3以上で発表されるため), 遠地 exempt when the Foreign
  option is on (v0.35.13; v0.35.11 without the exemption), MinScale.
  Verified events only — MediatorContext suppresses invalid-signature
  events entirely.
* Userquake: OnNew evaluations only; updates never move the view
  (the genuine content of the R7-11 report — kept).

v1.2.0's `ntf_focus()` implements Select as `select_hist()` and
Activate as `gtk_window_present()`.  The old unconditional switches in
on_quake/on_tsunami/on_eew are now gated exactly like the reference;
the R7-11 gate (only-when-already-there) is replaced by the genuine
gates.

## 4. R9-4 — tsunami per-region categories

**Windows.** A 552 may contain several `-` category entries; each
switches the category of the regions that follow
(`RaiseTsunamiEvent`, suffix matching where 大津波警報 is tested last
and therefore wins over the 津波警報 it also ends with).  Every region
carries its own category and immediacy (`*` prefix); the detail view
groups by category, most severe first, under colored banners
(大津波警報（ 3 メートル超） #C800FF / 津波警報（最大 3 メートル）
#FF2800 / 津波注意報（最大 1 メートル） #FAF500), with the ＊印の沿岸
immediate warning line and the とるべき行動 guidance from the JMA
leaflet (`EPSPTsunamiView.DetailItemViewList`).

**v1.1.9.** One global category (the LAST `-`), a flat region string,
one global immediate flag.

**v1.2.0.** The client emits `regions2` — one object per region with
`cat` (0 注意報 / 1 警報 / 2 大津波警報 / 3 不明) and `imm` — next to
the legacy fields (unchanged for compatibility); the summary
`category` becomes the most severe group.  The GUI record keeps the
per-region list, the panel renders the reference's groups, banners,
immediate line and guidance, and the toast picks the max group.
Backfill records get the same structure from the API's per-region
grades.  (Two latent bugs in the first cut were caught by the new
units: the suffix table originally compared UTF-8 literals against
CP932 wire bytes; the panel's color table was indexed by severity
order instead of category code.)

## 5. R9-5 — EEW wire order

`RaiseEEWEvent` keeps wire order throughout: the hypocenter is
`.Where(721..899).First()` (the FIRST such code on the wire) and the
forecast areas appear in wire order.  v1.1.9 sorted the areas
ascending and picked the SMALLEST hypocenter — invisible when the
server sends sorted packets, but not what the reference announces
otherwise (and the order is audible in the voice guidance).  Fixed;
the round-9 client units feed a deliberately unsorted 561 and assert
`hyp_code` and `codes` byte-for-byte.

## 6. R9-6 — Enabled gates the chimes

`SoundPlayer.MediatorContext_OnX` checks `Enabled` BEFORE `Sound` (and
the EEW handler gates VoiceGuidance on Enabled too).  v1.1.9's
per-type chime conditions (this round's first cut) only checked Sound,
so a type disabled as a whole still rang.  All four chime paths (and
the EEW voice guidance) are now gated on both — caught by the round-9
GUI units ("disabled type: no chime, no toast").

## 7. Deliberate deviations (documented, as in round 8)

* 取消 EEW: Windows v0.35.11 raises NO event at all (954 is not in
  `RaiseEEWEvent`); v1.2.0 keeps the v1.1.9 behavior (a 取消 history
  row + banner text, chime silent, voice plays `eew_cancelled`,
  toast fires) — the EPSP v0.38 spec defines 954 and v0.35.13's
  `SoundPlayerEEW` carries the `eew_cancelled` clip, so the GTK client
  follows the current release.
* The EEW banner itself (a GTK addition; the WPF client has none) is
  unchanged from round 7: newest LIVE, verified, non-cancelled.
* The 通知を表示 row uses `notify-send` when available; the reference
  uses Windows toasts.  Text formats are identical; delivery is the
  platform's.
* `Show` in the Windows config does NOT mean "show in list" — it is
  the window-raise flag consumed by the Activator (the round-8 note
  "Show is never consumed" was wrong for the same case-sensitivity
  reason as R7-11; corrected here).

## 8. Verification

| Check | Result |
|---|---|
| `tests/run_tests.sh` (ASan+UBSan, fake-network join, rounds 2-7) | ALL PASS |
| round-9 client units (552 suffix/multi-switch/cancel, EEW order, 取消) | ALL PASS |
| round-9 GUI units (defaults, legacy seeding, round-trip, Activator gates, chime/toast gating, toast texts, regions2, 取消) | ALL PASS |
| Clean rebuild (client + GUI) | zero warnings |
| Visual probe (Xvfb): category banners render with the exact Tsunami.xaml colors; 通知設定 matrix renders with the reference labels | verified (pixel + widget dump) |

Round-9 regression: `tests/round9_regress.sh` (wired into
`run_tests.sh`), sources `tests/unit_round9_client.c` and
`tests/unit_round9_gui.c`; visual probe `probe_round9_shot.c` ships in
the round-9 deliverables.
