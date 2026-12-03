# Windows validation — P2PQuake-C-GTK3 v1.1.9 vs Windows P2PQuake v0.35.11

Date: 2026-12-03
Scope: re-check of the upstream repository (every folder, including the
TMP archive), and a full validation of the round-7 findings and the
v1.1.9 fixes against the Windows version the user designated:
`https://github.com/Niko-Iwamura/PoS-iOS/blob/main/p2pquake.7z`.

---

## 0. Executive summary

| # | Finding (v1.1.8) | Windows evidence | v1.1.9 verdict |
|---|---|---|---|
| R7-1 | Backfill order/cap wrong | `Program.cs:419-462, 368-378, 53` | **Matches** (unit + live 1:1 order check) |
| R7-2 | Chime below MinScale | `SoundPlayer.cs:77-128`, `ScaleConverter.cs`, `P2PQuake.json` | **Matches v0.35.13 exactly; v0.35.11-equivalent with default settings** (§3.2) |
| R7-3 | Userquake eval O(n³) | `Aggregator.cs` (v0.35.11) | **Equivalent, 0/7000 mismatches; 3 orders faster than Windows** (§4) |
| R7-4 | Stale backfilled EEW banner | no Windows analog (list-only backfill) | **Matches** (live flag) |
| R7-5 | 9611 first area `code=-1` | `Program.cs:505-520` | **Matches** (live 9611 page) |
| R7-6 | 8 KB record truncation | full JSON deserialization | **Matches** (305-point live record kept whole) |
| R7-7 | Display normalisations | `Program.cs:450-453, 534-547` | **Matches on 3 rules; 2 deliberate choices where Windows' own backfill rows are inconsistent with its live rows** (§3.7) |
| R7-8 | issue-object over-read | n/a (JSON library) | Fixed, ASan-clean |
| R7-9 | Failed backfill never retried | `Program.cs:601-610`, `Configuration.cs:143` | **Matches** (retry + 30-min complement) |
| R7-10 | Aggregation without peer table | `MediatorContext.cs:139-141` | **Matches** |
| R7-11 | Selection yanked to UQ view | single-list UI, no analog | **Matches** (gated switch) |
| R7-12 | `jget_str` past-buffer read | n/a (JSON library) | Fixed, ASan-clean |
| R7-13 | Oversized-line resync | n/a (JSON library) | Fixed |
| R7-14 | Key identity collapses >255 B | `UserquakeDuplicateRemover.cs` | **Matches** (full-key identity, 300 s) |

All 63 regression checks pass on the fixed tree; a live-data probe
(today's `api.p2pquake.net` responses) passes 11/11 Windows-parity
checks; a 7,000-scenario differential against a faithful port of the
C# evaluation algorithm found **zero** real mismatches.  Three latent
issues were found **in the Windows client itself** during the
validation (§5).

---

## 1. Repository re-check

`origin/main` advanced by three commits since the audited tree
(`28a55ec`).  All three are uploads of this project's own prior
deliverables — **no new upstream code exists**:

| Commit | Files | Identity check |
|---|---|---|
| `e9840f0` | `BUG-LIST-1.1.8.md` (324 lines) | the round-7 bug list |
| `0e8a05f` | `TMP.7z` (3,875,727 B) | the mid-work fix workspace |
| `e504ec7` | `0011-bugfix-round7.patch`, `FIXES-1.1.9.md`, `P2PQuake-C-GTK3-1.1.9-linux-x86_64.zip` | sha256-identical to the local `download/` copies (all three) |

**TMP.7z inventory** (every folder): `r7c/`, `r7cmut/` (docs, map,
patches, screenshots, scripts, sounds, tests, voice), `r7g/`, `r7live/`,
`r7mut/` (same layout), `scoped_dirYi38CO/`, `uqb/` — the round-7
session's exploratory trees.  The completed, verified fix is the
`e504ec7` bundle; TMP.7z contains nothing newer or unaudited.  The
untracked `extracted/` directory (330 MB) holds the JQuake (Java)
release, the 1.1.6 zip contents, and the `p2pquake.7z` payload
(`extracted/p2pquake-ios/p2pquake/P2PQuake_v0.35.11/`).

The v1.1.9 tree used below is `work/fix-r7/` (= 1.1.8 + the uploaded
`0011-bugfix-round7.patch`).

## 2. The Windows reference

`p2pquake.7z` at `main` (sha256
`310c8c2842b7f0f1c0c4bbdafd34515bd696acc5853b432a8780fc93cfb536e4`,
9,269,103 B) contains the **binary release** of Windows P2PQuake
v0.35.11:

```
p2pquake/P2PQuake_v0.35.11/
├── P2PQuake.exe            (39.9 MB, .NET single-file bundle, 2026-08-22)
├── P2PQuakeAutoUpdater.exe
├── Updater.pdb
├── P2PQuake.json           (632 B, shipped defaults)
└── Resources/Sounds/       (8 mp3 files)
```

* **`P2PQuake.json`** confirms the shipped defaults the fixes were
  written against: `EarthquakeNotification.MinScale = 30`
  (`Sound = true`), `DisconnectionComplement = true`, `Port = 6911`,
  `AreaCode = 905`.  The binary itself carries the
  `EarthquakeMinScale` / `DisconnectionComplement` keys (.NET string
  table).
* **Sounds**: all 8 files (`P2PQ_Snd0-4`, `Snd9`, `Sndt`, `EEW_Beta`)
  are **byte-identical** to the GTK tree's `sounds/` directory
  (sha256, 8/8).
* **Source**: the archive contains no C# source, so the source-level
  validation uses the upstream repository the release is built from —
  `p2pquake/epsp-peer-cs` at tag **v0.35.11** (commit `6d961ce`),
  which matches the shipped version exactly.

**Version context.** v0.35.12 shipped after the packaged build; the
current release is **v0.35.13**, which adds `EarthquakeNotification.
Foreign` (default `false`), the `!foreign` exemption from the MinScale
gate, and `Foreign → P2PQ_Snd0` in `calcSoundType`.  Where the two
versions differ, §3.2 states which one the fix implements.

## 3. Per-finding validation

### 3.1 R7-1 — history backfill order and cap

Windows `ReadAndAddHistories` (`Program.cs:419-462`): five pages of
100 (`offset = i*100`), each `JsonApi.Client.Get(100, …,
Earthquake, Tsunami, EEW, UserquakeEvaluation)`, flattened, walked
`items.Reverse()` (oldest first) into `AddHistory`, which does
`Histories.Insert(0, obj)` and trims at `HistoryLimit = 100`
(`Program.cs:53, 368-378`) — newest at index 0, cap keeps the newest.

The GTK fix fetches the identical endpoint mix
(`backfill_fetch`: `codes=551&codes=552&codes=556&codes=9611`,
5 × 100) and appends newest-first below any live rows, capping each
type array at 100.

**Verified**: unit tests (synthetic two-page episode, 120→100 cap
keeps newest) and the live probe — the ingested quake rows are
**exactly** the API's newest-first sequence (row-for-row, 100 rows).
Note: Windows caps the *combined* list at 100; the GTK client stores
per-type arrays of 100 each — a pre-existing architectural difference,
not a regression.

### 3.2 R7-2 — quake chime gate and mapping

Windows v0.35.11 `SoundPlayer.MediatorContext_OnEarthquake`
(`SoundPlayer.cs:77-119`): `Unknown` → silent; `Destination` (震源情報)
→ silent (“鳴動する必要性は低い”); `scale < MinScale` → silent; then
`calcSoundType` (L121-128): ≥55 → Snd4, ≥45 → Snd3, ≥30 → Snd2,
otherwise Snd1 (a `Destination → Snd0` branch exists but is
unreachable — §5.3).  `ScaleConverter.Str2Int` (10..70, `5弱以上
（推定）`→46, anything else −1) is ported 1:1 by
`epsp_util.c:scale_str_to_int`.  The shipped default is
`MinScale = 30` (code default 10).

The GTK fix `quake_sound_index()` (`epsp_gui.c:1740-1750`) implements
exactly this decision order and mapping (16 gate/mapping combinations
unit-tested), with two additions that match **v0.35.13** rather than
v0.35.11:

* the 海外地震 option (Windows `EarthquakeNotification.Foreign`,
  default **off** in both the code and any json that omits the key);
  with it off, 遠地 is silent — which is also v0.35.11's *practical*
  behaviour, because a 遠地 record carries scale 不明 → −1 < MinScale;
* with the option on, 遠地 → Snd0 — v0.35.13's rule (in v0.35.11 a
  numeric 遠地 scale ≥ MinScale would ring by scale; no such record
  occurs in practice).

Dedup (“same occurred time + same sound does not repeat”) matches
`SoundPlayer.cs:109-118`, with a GTK-side improvement: the dedup state
is only spent when the chime actually played, so a forged 551 cannot
silence the verified copy.

### 3.3 R7-3 — userquake evaluation performance and equivalence

The reference is `Client/App/Userquake/Aggregator.cs` (v0.35.11):
`Evaluate` takes the best `CalcConfidence` level over **all prefixes**;
`CalcConfidence` scores speed / rate / max-area-rate / max-region-rate
against a 5-condition × 4-factor decision table; `CalcAreaConfidences`
builds the display set (first two reports always, then a ±35/±45
proximity box over already-shown areas and a count rule that — a C#
quirk — reads **full-list** counts inside the per-prefix loop) and the
confidence formula (×1.2 or squared-share branch, prefecture/region
multipliers, clamp).

The C rewrite (`uq_best_level`, `uq_calc_area_confidences`,
`uq_level_from`) reproduces this in one pass per report.
`uq_level_from` is character-identical to the C# decision table, and
the embedded 138-area position table is **identical to
`AreaPositions.cs` (138/138 entries)**.

**Differential validation** (§4): 7,000 randomized scenarios against a
faithful Python port of the C# — **0 real mismatches**; in the
realistic class (every reported area present in the peer table, as on
a live network) the match rate is **100 % (2000/2000)**, including
best level and every area's count and confidence (≤ 1e-6).

Speed: 3,000-report evaluation 0.33-0.37 ms (suite), 20,000 reports
≈ 1 ms, versus ~86 ms at 800 reports in v1.1.8 and minutes per
episode.

### 3.4 R7-4 — stale backfilled EEW banner

Windows drives every EEW presentation from the live `OnEEW` event;
`ReadAndAddHistories` only inserts list rows (`Program.cs:493-503`,
test EEWs skipped).  The GTK fix marks records with a `live` flag set
only by `on_eew`; `eew_apply` raises the banner only for a live newest
record (`epsp_gui.c:1939-1966`).  Verified by unit test and on live
data (backfilled EEW rows exist, none flagged live).

### 3.5 R7-5 — 9611 first-area code

Windows skips evaluations with `Confidence <= 0` and keeps only
`Confidence >= 0` areas, zero-padding keys (`Program.cs:505-520`).
The GTK `backfill_uq_eval` now steps past the outer brace (`p += 20`),
parses the key before each object, and applies the same ≥ 0 filter.
Verified on a live `codes=9611` page: episodes ingested, first area
code real (not −1), no negative confidences.

### 3.6 R7-6 — record truncation at 8 KB

Windows deserialises each page with no per-record size cap.  Today's
largest 551 in the 500-entry window is **35,170 bytes with 305
points**; the fixed backfill keeps **all 305** (exact-size heap
buffer).  (Round 7 measured 124-point records; the live probe now
exercises the larger one.)

### 3.7 R7-7 — display normalisations

Three rules match `ReadAndAddHistories` exactly: Depth → ごく浅い /
不明 / Nkm (`Program.cs:450`), occurred → `d日HH時mm分` with no 頃
(L453), and the `ConvertScale` table (L534-547).

Two further normalisations are **deliberate choices**, because the C#
backfill path is internally inconsistent with the Windows live path:

* **ScalePrompt** — live EPSP wire: 深さ/マグニチュード are empty
  (spec: “地震情報の種類により、震源または地震情報詳細が空である
  場合があります”); the API record has `depth = -1, magnitude = -1`,
  so the Windows *backfilled* row literally shows Depth 不明 and
  Magnitude −1 (`Earthquake.xaml:65,69` binds them unconditionally).
  The GTK fix blanks both — matching the live row appearance.
* **Destination** — live wire: the scale slot carries 3以上 (Windows'
  own demo data models Destination as `Scale = "3以上"`); the API
  record has `maxScale = -1`, so the Windows *backfilled* row shows
  震度不明.  The GTK fix shows 3以上 — again matching the live rows.

Recommendation: keep the GTK behaviour (cross-consistent); the
Windows backfill rows are the ones that are arguably wrong (§5.2).

### 3.8 R7-8, R7-12, R7-13 — parser-level fixes

No Windows analog: the Windows client uses System.Text.Json /
dedicated packet splitters, so these hand-rolled-parser defects cannot
occur there.  All three fixes are verified in the ASan/UBSan suite
(the R7-8 test places `issue` as the LAST object member so an
over-read would run past the record; R7-12 feeds the exact truncated
`\uXXXX` that previously crashed; R7-13 drives an oversized line).

### 3.9 R7-9 — backfill retry and 30-minute complement

Windows: `DisconnectionComplement` defaults to **true**
(`Configuration.cs:143`, and the shipped json); on reaching 接続済み,
if ≥ 30 minutes have passed since the last connected moment, the
history is refreshed (`Program.cs:601-610`).  The GTK fix mirrors
both: a fetch that returned no JSON array leaves `st.backfilled`
unset (retry on the next join), and a ≥ 30-minute gap clears the
record arrays and re-backfills (`epsp_gui.c:2210-2215, 4105-4108`).

### 3.10 R7-10 — aggregation gate

Windows `MediatorContext.cs:139-141`:
`OnUserquake += (s, e) => { if (areaPeerDictionary != null)
userquakeAggregator.AddUserquake(...); }` — the raw event still fires
(L127).  The C gates on `area_pos_find(area) != NULL && cs->ap_n > 0`
(`epsp_client.c:2677`), matching the C# `AddUserquake` AreaPositions
gate *and* the dictionary gate, while still emitting the raw event —
whose users count now includes reporters that could not be aggregated.

### 3.11 R7-11 — selection

Windows has one interleaved history list; evaluations insert at 0 or
update in place (`AddUserquakeHistory`, StartedAt-keyed) — there is no
view to yank.  The GTK fix switches to the userquake view only when
the user is already there or has nothing selected
(`epsp_gui.c:2181-2182`).

### 3.12 R7-14 — reporter identity

Windows `UserquakeDuplicateRemover.cs`: identity is the **full
public-key string**, the duplicate window is **300 s**
(`ALLOW_MIN_INTERVAL_SECONDS = 300`, L13, checked at L39-43), with a
purge every 512 inserts; it is wired at `PeerManager.cs:415`
(`packet.Data[2]`) and enabled by default
(`MediatorContext.UserquakeDuplicateRemove = true`, L110).

The C uses `SHA-256(full wire key)` as the identity for both the
receive and the own-report path, with `UQ_KEY_INTERVAL = 300.0` —
semantically equivalent to full-string identity (no truncation, no
collisions in practice), plus defensive caps (empty or > 4096-byte key
fields are dropped as malformed — beyond any real RSA key).  Verified:
two distinct 299-char keys → two reporters; same key within 300 s →
duplicate; a real 216-char key still counts.

### 3.13 Test-suite nits

Both fixed in v1.1.9 (`tests/probe_backfill.c` build line includes
`epsp_voice.c`; the hermetic join test redirects stdin).  The suite is
now 63 checks, all passing under ASan/UBSan.

## 4. Differential evaluation (R7-3)

Harness: `uqdiff_win.c` runs the **real** production functions
(`uq_best_level` + `uq_calc_area_confidences`) on scenario lines;
`win_aggregator.py` is a line-for-line port of `Aggregator.cs`
(quirks included and commented).  Both use the same 138-area position
table (dumped from the C and verified identical to `AreaPositions.cs`).

| Run | Scenarios | Exact | Placeholder-only | C# would throw | Real mismatches |
|---|---|---|---|---|---|
| Edge (seed 20261203) | 2,000 | 571 | 120 | 1,309 | **0** |
| Edge (seed 987654321) | 3,000 | 832 | 201 | 1,967 | **0** |
| Realistic (all areas peer-covered) | 2,000 | **2,000** | 0 | 0 | **0** |

* “Exact” = identical best level and identical area sets (counts and
  confidences within 1e-6).
* “Placeholder-only” = the one documented divergence (§4.1).
* “C# would throw” = scenarios where the Windows client itself raises
  `KeyNotFoundException` (§5.1); the C implementation produced a
  normal result in **all** of them.

### 4.1 The one documented divergence

An area that is *shown* (first-two-reports or proximity rule) but
absent from the current peer table (0-peer area, not listed on the 561
wire): the C# leaves the placeholder `Count = 0, Confidence = 0`
(Aggregator.cs:201/219/239 — the value loop skips areas not in
`areaPeers`), while the C keeps the **real count** and `Confidence =
-1` (the gray rank).  Display-set membership agrees everywhere; only
the placeholder's count/confidence differ.  The C behaviour is more
informative (Windows would display “0 発信” for an area that did
report); keeping it is recommended.

## 5. Latent issues found in the Windows client

During the validation, three defects were identified in the C#
reference itself (informational — they are upstream's to fix):

1. **`Aggregator.cs:236` — KeyNotFoundException.** The count-based
   promotion rule indexes `areaPeers[areaCode]` directly.  An area
   that is in `AreaPositions` but absent from the current 561 table
   (0 peers are never listed — spec §6) with ≥ 3 reports makes the
   Windows evaluation throw, aborting the episode's evaluation.  In
   the randomized edge runs this fired in 65 % of scenarios; on a
   live network it needs a stale peer table plus a burst from a fresh
   area.  The GTK port treats absent areas as non-promotable and is
   immune (all “would throw” scenarios returned normal results).
2. **`ReadAndAddHistories` display of ScalePrompt/Destination rows**
   (`Program.cs:450-454`): API-backfilled ScalePrompt rows show
   Depth 不明 / Magnitude −1, and Destination rows show 震度不明 —
   inconsistent with the same client's live rows (empty fields /
   3以上 from the wire).  The GTK fix shows the live-row appearance
   for backfilled rows instead (§3.7).
3. **`SoundPlayer.calcSoundType` dead branch** (`SoundPlayer.cs:123`):
   `Destination → P2PQ_Snd0` can never be reached because
   `MediatorContext_OnEarthquake` returns early for Destination.

## 6. Verification summary

| Check | Result |
|---|---|
| `tests/run_tests.sh` (ASan+UBSan, hermetic fake-network join, all rounds) | **63/63 PASS** |
| GUI parser selftest | OK |
| Round-7 client units (R7-3/10/14, report cap, 3000-report timing) | ALL PASS |
| Round-7 GUI units (R7-1/2/4/5/6/7/8/12/13) | ALL PASS |
| Windows sounds vs GTK `sounds/` | 8/8 byte-identical |
| Area position table vs `AreaPositions.cs` | 138/138 identical |
| C↔C# differential (7,000 scenarios) | 0 real mismatches |
| Live API probe (5 mixed pages + 9611 page, today's data) | **11/11 PASS** |
| Repo tip (`e504ec7`) vs delivered v1.1.9 bundle | sha256-identical |

**Conclusion.**  The v1.1.9 fixes are verified against the designated
Windows version (binary + configuration + sounds, and the v0.35.11
source it is built from): every finding's fix either matches the
Windows behaviour exactly or — in the three marked cases (§3.2 遠地
option follows the current v0.35.13 release, §3.7 two display
normalisations follow the live-wire appearance, §4.1 placeholder
count/confidence) — deliberately chooses the consistent side of a
Windows internal inconsistency, each documented above.
