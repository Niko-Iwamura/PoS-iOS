# P2PQuake Linux (C/GTK3) vs Windows v0.35.13 — Full-Tree Comparison and Implementation Roadmap

**Baseline audited:** Linux client `P2PQuake-C-GTK3` **v1.2.1** (`work/fix-1.2.0`, release zip
`P2PQuake-C-GTK3-1.2.1-linux-x86_64.zip`, repo commit `21f81e2`)
**Reference:** Windows **P2PQuake v0.35.13** — the uploaded `P2PQuake_v0.35.13.zip` binary is
byte-verified against the C# source tree `epsp-peer-cs` @ `da8da0e` (tag `v0.35.13`; the exe embeds
`0.35.13+da8da0ec…`), so every Windows behavior below is traceable to an exact file and line.
**Date:** 2026-12-04
**Method:** two complete domain catalogs (19 Windows domains / 18 Linux domains, ~1 000 file:line
citations) were produced independently and diffed domain-by-domain; all "verify" points (agent
string, backfill code set, 116 fields, sound table, aggregator formulas, MaintainTimer constants)
were re-checked directly in both sources. Supporting material: `work/compare/win-catalog.md`,
`work/compare/linux-inventory.md`.

---

## 1. Executive summary

The Linux port is already at **functional parity on the alerting core**: EPSP wire protocol and
handshakes, signature verification (RSA-1024/SHA-1 over `ASCII(expire)||MD5(cp932)` with both proof
keys and the 555 two-layer chain), the full userquake Aggregator (NUnit-verified 39/39), the exact
`calcSoundType` chime table, the 61-clip VOICEVOX EEW voice sequence, the 4×4 notification matrix,
notify-send toasts with Notifier.cs-exact texts, 500-entry history backfill, DisconnectionComplement,
and — beyond Windows — bounded queues, a slowloris line deadline, crash auto-restart, IP-deduped
peer sessions, an EEW stale banner and a full EN re-skin.

What remains is **31 gaps in five clusters**: (A) small wire/defaults hygiene items; (B) UI-model
and per-event-map rendering (the largest visible cluster); (C) desktop platform integration (tray,
single instance, UPnP); (D) self-update (absent); (E) test-parity debt (1 of ~8 upstream NUnit
suites ported). The roadmap phases these into four shippable releases (v1.2.2 → v1.5.0) ordered by
life-safety value first (update availability > alert visibility > network health > visual parity),
and explicitly lists Windows behaviors that will **not** be ported (platform policy).

Nothing in this roadmap requires protocol changes: the port stays wire-compatible with EPSP 0.38
and interoperable with the Windows client.

---

## 2. Reference architecture (what must be matched)

| Aspect | Windows v0.35.13 (file:line) | Linux v1.2.1 today |
|---|---|---|
| Process model | Single process: WPF UI + `MediatorContext` + `Peer.Context` in-proc (`WpfClient/Program.cs:209-291`) | Two processes: `epsp_gui` forks `epsp_client`; line-JSON pipe child→GUI, 1-byte stdin GUI→child (`epsp_gui.c:744-826`) — **kept as designed** (isolation + auto-restart) |
| Shipped UI | WPF (`WpfClient/`, ModernWpf; `Client/` is a class library — the old WinForms UI is gone) | GTK3 single window, 3-pane |
| State machine | Disconnected/Connecting/Connected/Maintenance/Disconnecting + `MaintainTimer` 10 s tick; echo 600 s, low-conn 60 s, abort 90 s (`Client/App/MaintainTimer.cs:25-28,119-145`) | Equivalent constants (echo 600 s ±30, lowconn 60 s, join watchdog 90 s) — verified equal |
| Config | `P2PQuake.json` next to exe; write-back on every toggle (`WpfClient/Configuration.cs`) | `gui.ini` next to exe, same write-back model |
| External control | Named pipe `p2pquake-ipc`, JSON `{"Method":"Show"|"Exit"}` (`IPC/IPC.cs`; `WpfClient/Program.cs:162-207`) | none |

---

## 3. Parity scorecard (18 domains)

| # | Domain | Status | Remaining gaps (IDs → §4) |
|---|---|---|---|
| 1 | Process lifecycle / supervision | **Parity+** (restart supervision exceeds Windows) | G-25 single instance, G-27 IPC |
| 2 | Main window / history UI | Partial | G-11/12/13/14/15/16/24 unified list, icons, tutorial, license, status page |
| 3 | Earthquake 551 | **Parity** | G-08 shortening, G-09 test marks, G-10 sort-46, G-17 station icons |
| 4 | Tsunami 552 | **Parity** (parse/display/chime incl. 解除) | G-20 coastlines on map |
| 5 | EEW (561 markers / 556 backfill) | **Parity+** (banner + stale state exceed Windows) | G-21 orange area overlay |
| 6 | Userquake 555/9611 | **Parity** (Aggregator NUnit-verified) | G-19 A-F icons, normalization, 250 ms refresh |
| 7 | Sound | **Parity** (exact 8-file table) | G-06 audio-health indicator |
| 8 | Voice guidance | **Parity** (verbatim clips + order; + EN TTS extra) | — |
| 9 | Notifications | **Parity** (4×4 model, exact toast texts) | toast click-action = platform-limited (§6) |
| 10 | Network / EPSP core | **Parity+** (bounded FIFO, IP dedupe — ahead of Windows FIXMEs) | G-28 UPnP |
| 11 | Web APIs | **Parity** (same 4 codes, 5×100 backfill) | G-30 update.json |
| 12 | Settings | Partial | G-02/03/04/29 four keys + toggle rows |
| 13 | Updater | **Absent** | G-30/31 |
| 14 | IPC / external control | **Absent** | G-27 |
| 15 | Map rendering | Partial (quake area polygons + epicenter only) | G-17/18/19/20/21/22/23 |
| 16 | Crypto | **Parity** (incl. 237/244 MITM check) | — |
| 17 | Resources / icons | Partial | G-12 icon set, G-13 eruption |
| 18 | Tests | Partial (1 of ~8 NUnit suites ported) | G-32…36 |

---

## 4. Gap register

Severity: **S1** life-safety/alert availability · **S2** functional parity · **S3** polish.
Effort: **S** < 1 dev-day · **M** 1-3 dev-days · **L** > 1 dev-week. (For this project's
round-based cadence: S = one fix-round item, M = one round, L = 2+ rounds.)

### A. Wire & defaults hygiene (all quick)

| ID | Gap | Windows behavior (ref) | Linux v1.2.1 | Sev | Effort |
|---|---|---|---|---|---|
| G-01 | On-wire software version stale | `131 1 0.38:P2PQ_SharpClient:compatible_0.35.013` (`Client/Client/State/NotifyProtocolVersionState.cs:24-28`) | `0.38:EPSP-Linux-Client:1.1.9` — VERSION file says 1.2.1 (`epsp_common.h:28`) | S3 | S |
| G-02 | Report-area default differs | First-boot `AreaCode=900` 未設定 (`Configuration.cs` ctor); shipped json 905 | default 901 (`epsp_gui.c` settings) | S3 | S |
| G-03 | Port entry restricted | Free TextBox, any port (`Setting.xaml`) | spin 6910-6999 | S3 | S |
| G-04 | DisconnectionComplement not user-visible | Toggle “接続が30分以上途切れたときに、情報を再取得する”, default true | fixed behavior, no toggle | S3 | S |
| G-05 | IPv6 admission tightening | (deferred audit item on both) | deferred in FIXES-1.2.1 §13 | S2 | S |
| G-06 | Audio-failure indicator | NAudio engine; silent failure swallowed (`SoundPlayer.cs`) | failures only logged (audit R9 deferred) | S2 | S |
| G-07 | All-channels-off confirmation | none on Windows (audit R12 recommendation) | deferred | S2 | S |
| G-08 | Station-name shortening | regex shortener + dedup by shortened name, applied in 各地の震度 (`Map/Model/StationNameShorter.cs:7`; `EPSPQuakeView.cs:67-89`) | not applied | S3 | S |
| G-09 | テスト表示 marks | station “テスト震度観測点” / region “テスト予報区” / EEW area −1 → “テスト表示” badge (`EPSPQuakeView.cs:32`, `EPSPTsunamiView.cs`, `Information.xaml:73-105`) | not marked | S3 | S |
| G-10 | Scale-46 sort position | 5弱以上（推定） sorted as 44 in detail list (`EPSPQuakeView.cs:158-162`) | plain numeric sort | S3 | S |

### B. UI model & per-event maps

| ID | Gap | Windows behavior (ref) | Linux v1.2.1 | Sev | Effort |
|---|---|---|---|---|---|
| G-11 | Unified chronological history list | ONE mixed list, newest first, 100 cap, `SelectedIndex=0` after backfill; per-type item templates (`Pages/Information.xaml:20-155`, `Program.cs:383-394`) | four type-grouped stacks (EEW/tsunami/uq/quake) with text badges | S3 | M |
| G-12 | Theme-aware icon assets | 32×24 icons: tsunami_{red,yellow,gray}, userquake_{black,white}, eruption_{black,white}, SymbolIcon World/Volume + 14×14 scale_{10..70}.png (`Resources/Icons`, `Resources/Scales`) | colored text badges | S3 | S |
| G-13 | Eruption display | foreign + free-comment contains “大規模な噴火” → eruption icon + “海外 大規模噴火” block (`EPSPQuakeView.cs:23-31`) | absent | S3 | S |
| G-14 | First-boot tutorial overlay | 4 callout boxes over the list, click-through (`Information.xaml:159-209`, `Program.cs:227-230`) | absent | S3 | S |
| G-15 | License window | bundled OSS licenses viewer (`License.resx`) | absent | S3 | S |
| G-16 | Status page panel | version string, 6 links, area-peer text panel + peer-distribution map on every 561 (`Pages/Status.xaml`, `Program.cs:588-689`) | status-bar labels only (no peer map/text) | S3 | M |
| G-17 | Station observation points on map | per-station scale icons 24/16 px at `Stations.csv` coords + 2 px black border (`Map/Model/ObservationPointsDrawer.cs:43-98`) | area polygons + epicenter only | S2 | M |
| G-18 | Foreign/world map | WORLD_1024 equirectangular, epicenter drawn, lon W → 360−lon (`EPSPQuakeView.cs:177-189`, `MapLoader.cs`) | foreign epicenters not drawn (outside JAPAN LTRB) | S3 | S |
| G-19 | Userquake map completion | A-F letter icons at area centers, point size `min(8, 1/maxConf)`, filter > 0.01, live 250 ms redraw during the 40 s window (`EPSPUserquakeView.cs:158-250`) | confidence tint only, no letters/refresh | S3 | M |
| G-20 | Tsunami map overlay | coastlines per forecast area: MajorWarning `#C800FF` w12, Warning `#FF2800` w6, Advisory `#FAF500` w6 (`Map/Model/TsunamiAreasDrawer.cs:51-95`) | none | S2 | M |
| G-21 | EEW map overlay | 府県予報区 polygons, fill Orange α.95, outline DarkOrange α.8 w8 (`Map/Model/EEWDrawer.cs:64-92`) | none | S2 | S |
| G-22 | Peer-distribution map | JAPAN_1024 + RobotoMono count labels per area, refreshed on 561 (`Map/Model/AreapeersDrawer.cs:42-107`) | none | S3 | M |
| G-23 | Per-event map trim | union of drawn shapes + margins 240/480 px, aspect-padded (`MapDrawer.cs:138-182`) | fixed full-Japan view | S3 | M (optional) |

### C. Desktop platform integration

| ID | Gap | Windows behavior (ref) | Linux v1.2.1 | Sev | Effort |
|---|---|---|---|---|---|
| G-25 | Tray icon + close-to-tray | NotifyIcon “P2P地震情報 Beta3.5”, menu 表示/「揺れた！」発信/終了; window close = hide (`MainWindow.xaml.cs:90-157`) | close = quit; no tray | S1 | M |
| G-26 | Tray double-click send methods | middle/right double-click send 揺れた！; two setting rows (`SendIfMiddleDoubleClick`, `SendIfRightDoubleClick`) | single locked button method | S2 | S (after G-25) |
| G-27 | Single instance + IPC | mutex + named pipe `p2pquake-ipc` {Show, Exit}; second instance activates the first (`Program.cs:63-89,162-207`) | second GUI spawns a second network child (port conflict) | S2 | S |
| G-28 | UPnP port mapping | Open.NAT discovery ≤3 s, map TCP `Port` when PortOpen+UseUPnP (`Client/Common/Net/UPnP/UPnPUtil.cs:15-38`) | none (114/234 detection only) | S2 | S-M |
| G-29 | Auto-update setting + arg | `AutoUpdate` toggle, `noautoupdate` argv (`Configuration.cs`; `Program.cs:60-61`) | row present-but-disabled | S2 | S (with G-30) |

### D. Self-update (absent on Linux)

| ID | Gap | Windows behavior (ref) | Linux v1.2.1 | Sev | Effort |
|---|---|---|---|---|---|
| G-30 | Update check + notify | `GET https://www.p2pquake.net/update/update.json`; entries `{path, version, sha256Digest, required, allowDigestMismatch}`; check at first 接続済み + every 7 days; “アップデートがあります” link in the nav bar (`Updater/UpdateClient.cs:26-100`; `WpfClient/Program.cs:691-697`) | none | S1 | M |
| G-31 | Full self-update | download `.tmp` → SHA-256 verify → swap → IPC `Exit` → relaunch `noautoupdate` (AutoUpdater exe + `P2PQuakeAutoUpdater2.exe` dance) | none | S1 | L |

### E. Test-parity debt (upstream NUnit → C probes)

| ID | Suite to port | Upstream size (ref) | Value | Effort |
|---|---|---|---|---|
| G-32 | `PeerManagerRaiseDataEventTest` — per-code raise + verify ok/expired/invalid, real signed packet fixtures incl. 2016 大津波警報 packet | 35 methods (~37 cases) (`ClientTest/Peer/Manager/`) | highest — it is the de-facto wire-format spec | M |
| G-33 | `VerifierTest` + `SignerTest` | 20 + 4 (`PKCSPeerCryptoTest/`) | high — extends `epsp_client --selftest` | S |
| G-34 | `PeerManagerTest` + `NetworkInquiryManagerTest` | 5 + 4 | medium — relay/dedup/inquiry edge cases (partly covered by fake-peer tests already) | M |
| G-35 | `MaintainTimerTest`, `MediatorContextCalcProtocolTimeTest`, `MediatorContextUserquakeTest`, `AggregatorMultithreadTest` | 1 + 4 + 4 + 2 | medium — timer abort + time offset + send guards | S-M |
| G-36 | `MapTest` (shortening, draw smoke) | 3 + i18n | with G-08/G-17 | S |

---

## 5. Phased roadmap

### Phase 1 — v1.2.2 “Hygiene & test debt” (all S items, one round) — **DELIVERED 2026-12-04**

**Goal:** every remaining *behavioral* micro-divergence eliminated and the wire-format spec locked
in by ported upstream tests. No UI redesign yet.

Items: **G-01, G-02, G-03, G-04, G-05, G-06, G-07, G-08, G-09, G-10, G-33, G-35, G-32**.

**Status (round 11):** G-01…G-10, G-33, G-35 shipped in v1.2.2 (see
`docs/FIXES-1.2.2.md`); also resolved the three findings of the follow-up
repository audit (F-01 test-runner arch portability, F-02 crypto NULL/OOM,
F-03 strict-warning profile — all five sources now compile clean and
`make strict` is a permanent suite gate). One behavior change pinned by the
NUnit port: signature expiry is now compared STRICTLY (`now > expire`) like
Windows; the former ±1 s grace is gone. **G-32 (PeerManagerRaiseDataEventTest)
is the only remaining Phase-1 item — next round.**

Implementation notes:
- **G-01** derive `EPSP_SOFTWARE_VERSION` from the `VERSION` file in the Makefile
  (`-DEPSP_SOFTWARE_VERSION=\"$(shell cat VERSION)\"`), bump to `1.2.2`. Keep the honest name
  `EPSP-Linux-Client` (identifies the variant on the network; format already matches Windows).
- **G-06** surface audio health in the existing settings log + a small status dot next to 音を鳴らす
  (probe: player found, last chime exit status) — no new dialog.
- **G-07** one-time confirmation when the user turns the last Enabled switch off (per audit R12).
- **G-08** port the exact `StationNameShorter` regex list; dedup by shortened name; skipped for
  ScalePrompt (Windows behavior).
- **G-32** port the NUnit fixtures into a new `tests/unit_raise_data.c` running against the real
  parser with the upstream proof keys (test-only keys from the fixture file), asserting the same
  event field mapping and verify-gating outcomes for 551/552/555/561(952-955).

**Acceptance gate:** `tests/run_tests.sh` green including the new ports (target: 70 → ~110 checks);
`-Wall -Wextra` zero warnings; ASan/UBSan clean; fake-network join unaffected; screenshots
unchanged except the marked テスト表示 badge.

### Phase 2 — v1.3.0 “UI parity & maps” (the visible round)

**Goal:** the information surface matches Windows: one history list with real icons, per-event map
rendering for every information type, status page, tutorial, license.

Items: **G-11, G-12, G-13, G-14, G-15, G-16, G-17, G-18, G-19, G-20, G-21, G-22, G-23(optional),
G-36**.

Implementation notes:
- **G-11/G-12** switch `hist_list` to a single chronological `GtkListBox` with per-type rows:
  32×24 icon (bundle the MIT-licensed `Resources/Icons` + `Resources/Scales` PNGs from
  `epspcs/WpfClient`; theme-variant selection via GTK theme name), 2-3 wrapped caption lines,
  `SelectedIndex=0` after backfill. Keep the Linux-only UNVERIFIED red marks.
- **G-17** extend `scripts/gen_map_assets.py` to also emit `map/stations.bin` (pre-projected
  `Stations.csv`); render station icons as cairo rounded-rect + number using the existing
  `SCALE_COLORS` (visually equivalent to `scale_*.png`).
- **G-20/G-21/G-22** extract `tsunami.json` + `TsunamiAreaCodes.csv`,
  `EEWPrefs2EarthquakeAreaCodes.csv`, and the areapeer area set from `epspcs/Map/Resources` and
  pre-project them through the existing gen script into the `areas.bin` format; draw with the
  exact Windows pen colors/widths.
- **G-19** A-F letters: draw letter glyphs at area centers; normalize point radius by
  `min(8, 1/maxConf)`; add a 250 ms `g_timeout_add` redraw while `protocol_time - UpdatedAt < 40 s`.
- **G-16** turn the status bar into a 状態 dialog/section: version string, the 6 links, area-peer
  text panel + G-22 map.
- Ship the GSI **4096** basemap (`japan_gsi_4096-8bit.png`) for quake/EEW detail crops if zip size
  allows (< +12 MB); otherwise keep 1024 and skip G-23 trim zoom.

**Acceptance gate:** pixel-checked screenshots (the `--screenshot` QA harness) for: unified list
(all 5 row types + icons), tsunami map (3 categories + 解除), EEW overlay (952/953/954/955), world
map (foreign quake), userquake letters + live refresh, status page; all Phase-1 gates still green.

### Phase 3 — v1.4.0 “Desktop integration”

**Goal:** the app behaves like a resident Linux desktop alert client: tray, single instance,
UPnP, all Windows send methods.

Items: **G-25, G-26, G-27, G-28, G-29, G-34**.

Implementation notes:
- **G-25** implement the StatusNotifierItem D-Bus protocol directly on `GDBus` (no new hard dep —
  falls back gracefully to no tray), menu 表示 / 「揺れた！」発信 / 終了; add “ウィンドウを閉じたとき
  トレイに格納する” behavior = Windows close-to-tray (with a quit affordance in the tray menu).
- **G-27** abstract Unix socket `\0p2pquake-ipc` accepting the same JSON `{Show,Exit}` as Windows;
  second GUI instance connects, sends `Show`, exits 0; `Exit` used later by the updater.
- **G-28** optional `libminiupnpc` (dlopen at runtime; skip silently when absent): discover ≤3 s,
  add TCP mapping on connect when ポート開放+UPnP are on, delete on graceful leave.
- **G-26** two new setting rows wired to tray double-click events; **G-29** enable the 自動更新 row
  (persisted) so Phase 4 has a toggle to honor.

**Acceptance gate:** tray present under Xvfb + real GNOME/KDE SNI hosts (manual); second-instance
test; UPnP against `upnpc` mock; upstream `PeerManagerTest` ports green.

### Phase 4 — v1.5.0 “Self-update”

**Goal:** users on old builds learn about — and can apply — security and correctness fixes.

Items: **G-30** (notify-only), then **G-31** (apply) as stretch.

Implementation notes:
- **G-30** same manifest URL/format as Windows; entries mapped onto the zip layout
  (`epsp_gui`, `epsp_client`, `sounds/…`, `voice/…`, `map/…`); SHA-256 compare exactly like
  `UpdateClient.cs:94-100`; check on first 接続済み + 7-day timer; expose the Windows-identical
  “アップデートがあります” link; clicking opens the release page (notify-only).
- **G-31** apply flow: download `.tmp` per entry → verify → move; ask IPC `Exit`; a tiny
  `update.sh`-style helper (or the CLI binary with a new `--apply-update` mode) performs the swap
  and re-execs the GUI with `noautoupdate`. Keep `P2PQuakeAutoUpdater2`-style two-step for
  self-replacement of a running binary (write new → rename at next start).
- Distros get nothing new: the updater is opt-in (自動更新 toggle from G-29, default off on Linux
  vs Windows default on — documented policy divergence for package-managed installs).

**Acceptance gate:** fake update server in `tests/` (extend `fake_server.py` with the manifest);
test asserts check → link → (apply) → swap → relaunch; no update ⇒ silent.

### Continuous — test parity queue

G-32 → G-33 → G-35 (Phase 1), G-36 (Phase 2), G-34 (Phase 3). Every ported suite becomes a
permanent regression in `tests/run_tests.sh`.

---

## 6. Explicit non-goals (platform policy — will not be ported)

| Windows behavior | Why not on Linux |
|---|---|
| Sentry crash reporting (DSN wired in `Program.cs:102`) | privacy/policy; local logs already written. Could be offered opt-in later. |
| Toast click → raise window (Win10 toast activation) | `notify-send` cannot carry actions on all servers; if wanted, move to libnotify C API with `append-actions` where supported (optional S item, not planned). |
| HKCU `Run` autostart | XDG autostart already equivalent. |
| NAudio in-process audio decode | external players (mpg123/ffplay/paplay/aplay) by design; serialization + MP3/wav segregation already shipped. |
| Japanese TTS synthesis | **Windows has no TTS engine.** Its EEW voice is 61 *pre-rendered* VOICEVOX MP3s played by resource id — fixed sentence structure, only the area-clip sequence varies (`SoundPlayerEEW.cs:40-70`, `EEWVoice.resx`; zero hits for SpeechSynthesizer/System.Speech in the tree). The Linux port already replicates this exactly (canned clips, EEW-only); EN espeak-ng stays a Linux extra. |
| `JAPAN_8192` map, `LegacyPluginSupporter`, `DummyPeer`, `CLI` publisher/gRPC, `LambdaMetricsCollector`, `MOBILE_SERVER` | dev/ops-only or unreachable code upstream. |
| 556 BBS UI | Windows also surfaces none (relay only) — already parity. |
| Windows AutoUpdater GUI | replaced by the Linux apply flow (G-31); the `silent`-mode UX is kept conceptually. |

### Linux features with no Windows counterpart (kept, documented)

EEW persistent banner + stale/disconnected marking (v1.2.1 R5), crash auto-restart (R1), bounded
queues and 60 s line deadline (R3/R4/R8), unverified-packet warning marks (Windows silently drops
invalid events; Linux marks them — deliberate safety-positive divergence), EN UI re-skin + EN TTS,
demo/screenshot QA mode, per-IP peer-session dedupe (upstream has an open FIXME for this).

---

## 7. Sequencing summary

| Phase | Release | Items | New/ported checks | Theme |
|---|---|---|---|---|
| 1 | v1.2.2 | G-01…G-10, G-32/33/35 | +40 | behavior + spec lock-in |
| 2 | v1.3.0 | G-11…G-23, G-36 | +15 | UI & map parity |
| 3 | v1.4.0 | G-25…G-29, G-34 | +14 | desktop integration |
| 4 | v1.5.0 | G-30, G-31 | +8 | self-update |

Rationale for the order: Phase 1 is cheap and de-risks everything after it (the ported upstream
tests become the spec for later phases); Phase 2 is the largest *visible* gap but does not affect
alert delivery; Phase 3 contains the two S1 items that most affect real-world alert availability on
a desktop (tray persistence, and — via G-29/G-30 — update reachability), ordered after Phase 2 only
because Phase 2 has no external dependencies and can proceed in parallel; Phase 4 depends on
G-27/G-29. If life-safety weighting is preferred over effort balance, promote G-30 (notify-only
update check, M) into Phase 1 — it is independent of G-27.

---

## 8. Verification of the comparison itself

- The `P2PQuake.exe` in the uploaded `P2PQuake_v0.35.13.zip` is **byte-identical** (MD5
  `b6f460c32c723b584f6a2403e4d109da`) to the binary previously extracted from `p2pquake.7z`; the
  new zip adds only `Resources/Sounds/` (8 MP3s, matching the Linux `sounds/` set 1:1) and
  `Updater.pdb` (build artifact, no source significance). The exe self-reports `0.35.13` and embeds
  source commit `da8da0e` — the exact tree cataloged. Conclusion: one reference, fully covered.
- `P2PQuake.json` shipped in the older zip confirms the default settings schema (per-channel
  `{Enabled,Show,Notice,Sound,VoiceGuidance}`, `MinScale:30`, `AreaCode:905`, `Port:6911`,
  `BootAtStartup/MinimizeAtBoot/AutoUpdate/PortOpen/UseUPnP/DisconnectionComplement` all true).
- Spot re-verification performed for this roadmap: agent-string format (both trees), backfill code
  set `551,552,556,9611` (both trees — the 554 handler upstream is defensive dead code),
  `116` field order and 20/4 max-connections rule, chime table thresholds, EEW marker ranges,
  Aggregator decision table, MaintainTimer constants (600/60/90/120 s), sound file set (8 = 8).

— End of roadmap —
