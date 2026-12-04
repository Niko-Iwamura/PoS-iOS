# FIXES 1.2.2 — Round 11: audit-document bugfix + roadmap Phase 1 (hygiene & test debt)

**Date:** 2026-12-04
**Input:** the repository audit document *"PoS-iOS Repository — Static and Runtime Audit"*
(commit `767153b`, findings F-01/F-02/F-03) + the live-session probes (`Probes2.7z`,
`704acc1` — no new defects; 295 key-exhaustion handled correctly) + the Windows-parity
roadmap (`WINDOWS-PARITY-ROADMAP.md`) Phase 1 items G-01…G-10, G-33, G-35.
**Baseline:** v1.2.1 (`work/fix-1.2.0`, repo commit `21f81e2`).
**Deliverable:** `P2PQuake-C-GTK3-1.2.2-linux-x86_64.zip` (VERSION `1.2.2`); delta
`patches/0013-round11.patch` (2 000 lines).

## 1. Audit findings (the document's bug list) — all fixed

### F-01 — Regression runner executed an incompatible prebuilt GUI binary (Medium)
`tests/run_tests.sh` used the packaged x86-64 `./epsp_gui` whenever it was executable,
so on an ARM64 host the suite misreported an *Exec format error* as
"FAIL: GUI parser selftest" (a packaging defect, not a parser defect).

**Fix (audit rec. 1 + 2):** the runner now ALWAYS builds the selftest GUI from source
when a compiler exists (it must — the ASan build earlier in the suite already required
one); the packaged binary is only a last resort when no compiler is present, and it is
executed behind an exit-status check: rc 126 (cannot execute / architecture mismatch)
now reports a clear packaging message ("install gtk+-3.0 dev headers and rebuild with
`make gui`") instead of a product-level parser failure.

### F-02 — Null/OOM path in the crypto selftest could call strlen(NULL) (Low)
`b64_encode()` returns NULL on allocation failure; the selftest fed that NULL into
`epsp_sign_payload()` → `b64_decode()` → `strlen(NULL)` (GCC `-fanalyzer` finding).

**Fix (all three audit recommendations):**
- `b64_decode()` rejects NULL before `strlen()`;
- the selftest checks `priv_b64`/`pub_b64` right after encoding and SKIPs cleanly
  ("SKIP (out of memory: b64 encode)");
- the NULL path is now regression-tested: selftest section 4 asserts
  `b64_decode(NULL) == NULL`, `epsp_sign_payload(NULL, …) == false`,
  `epsp_pubkey_from_b64(NULL) == NULL` — printed as
  `strict base64: OK (null guards: OK)`.

### F-03 — Strict warning-as-error build failed (Low-Medium)
The audit's strict profile (`-Wpedantic -Wconversion -Wshadow -Wformat=2 -Wundef
-Wpointer-arith -Wstrict-prototypes -Wmissing-prototypes -Wdouble-promotion`) failed on
6 diagnostics (audit list) plus more the audit never reached (its host had no GTK dev
headers, and `epsp_util.c` was never checked).

**Fix:**
- `epsp_client.c`: explicit `(double)tv_nsec` conversion; the peer-echo RNG seed folds
  `time_t` through `uintmax_t`; the four userquake `INFINITY` ternaries cast to
  `(double)INFINITY`.
- `epsp_util.c` (new, beyond the audit list): the `days_from_civil` −3/9 month offset
  goes through unsigned arithmetic; `protocol_time()` casts `time(NULL)`.
- `epsp_gui.c` (beyond the audit list — 24 diagnostics): the bilingual logging pattern
  `log_append(L(ja,en), …)` violated `-Wformat-nonliteral` and lost ALL specifier
  checking.  New `LOG_JA_EN(ja, en, …)` macro branches FIRST so each translation is a
  compile-checked literal (15 call sites rewritten); 4 function-pointer→`gpointer`
  conversions hop through `uintptr_t`; `gulong hid` → `guint` (matches
  `g_signal_lookup`'s return); 2 `g_timeout_add*` interval casts.
- GTK headers are fed through `-isystem` so only project code is diagnosed.
- New `make strict` target runs the whole profile over all 5 sources (GUI checks are
  skipped with a note when gtk+-3.0 dev headers are absent) — and the master suite
  runs it as a permanent gate: **all 5 sources are now warning-free under the full
  audit profile.**

The analyzer's `order[i]` warning (server shuffle) is confirmed a false positive —
the array is fully initialized before the shuffle; documented, no change.

## 2. Roadmap Phase 1 — hygiene & defaults (G-01…G-10)

| ID | Change |
|---|---|
| G-01 | On-wire software version derived from the `VERSION` file (`-DEPSP_SOFTWARE_VERSION` in the Makefile); the stale `1.1.9` agent string is now `1.2.2`. Header fallback kept in sync. |
| G-02 | First-boot report area default `901 不明` → `900 未設定`, matching the Windows `Configuration` ctor (AreaCode=900). 901 remains selectable. |
| G-03 | Port entry was artificially restricted to 6910-6999; Windows is a free TextBox — the spin now accepts any port 1-65535 (default 6911). |
| G-04 | DisconnectionComplement (≥30 min offline → clear + re-fetch history) is now a real setting like Windows: 接続 tab toggle 「接続が30分以上途切れたときに、情報を再取得する」 (default ON, `dcomp=` key). |
| G-05 | (IPv6 admission tightening — deferred, unchanged from round 10.) |
| G-06 | Audio-failure indication: when any channel wants sound but no player/clips exist, the settings event log gets a one-time warning naming the detected engine and the installable players (was log-only/silent — audit R9). |
| G-07 | Turning the LAST information type's 有効 off now shows a one-time warning dialog (no earthquake/tsunami/EEW alerts at all) — audit R12. |
| G-08 | 各地の震度 station names are shortened exactly like Windows `StationNameShorter` (special-name list incl. 余市町/四日市市/大町町…, 大阪堺市…区 rule, generic cut at the first 市区町村; skipped for 震度速報), deduplicated by the shortened name, grouped by prefecture then scale, names joined by 、. The client now carries the prefecture per station (`"pref"` in the areas JSON). |
| G-09 | Windows テスト表示 markers: history rows mark quake (station 「テスト震度観測点」), tsunami (region 「テスト予報区」) and EEW (area code −1). The settings テスト buttons now inject the exact Windows `MediatorContext.Test*` payloads: the quake carries 東京千代田区 + テスト震度観測点 at the MinScale combo's scale (was a fixed 5弱 with a single area), and the EEW carries Areas {174, 175, −1}. EEW region lists skip −1 (it is the marker, not a region). |
| G-10 | Detail-list sorting: 5弱以上（推定） (scale 46) sorts as 44, exactly like Windows `ConvertScaleIntForSort`. |

## 3. Roadmap Phase 1 — upstream NUnit ports (G-33, G-35)

Two new permanent suites, wired into `tests/run_tests.sh`:

**`tests/unit_nunit_crypto.c` — G-33: PKCSPeerCryptoTest port (26 checks, ALL PASS).**
- New Windows-compatible rich API `epsp_verify_server_data()` /
  `epsp_verify_userquake_rich()` returning `{is_expired, is_valid_signature}`,
  mirroring `PKCSPeerCrypto/Verifier.cs` exactly (key chain first; expired/invalid key
  short-circuits with the key's own result; data digest = MD5 of CP932 bytes).
- All 20 VerifierTest cases with the EXACT upstream fixtures (real 2018-02-26 JMA
  quake packets incl. the 2016-style 大津波警報-grade detail strings, real userquake
  key chains, tampered/corrupted variants) + 3 active SignerTest cases (sign with the
  BouncyCastle 384-bit fixture key, VB6 ≤48-byte signature assert, expire = sign+60 s,
  key/data expiry boundaries).
- **Behavior change pinned by the port:** expiry comparison is now STRICT
  (`now > expire`, like `Verifier.IsExpired`). The former ±1 s grace diverged from
  Windows at exactly expire+1 s (caught by `VerifyUserquake_DataIsExpired`). The
  551/552/561 path and the 555 report/key paths all use the strict compare now.

**`tests/unit_nunit_client.c` — G-35: MediatorContext/MaintainTimer/Aggregator port
(18 checks, ALL PASS).**
- `CalcProtocolTime` ×4: offset default/zero/+5 s/−5 s within 1 s.
- `SendUserquake` ×4: no key / expired key / not configured (no peer id) → refused
  with `false` and nothing aggregated; valid → signs, sends to 0 peers fine and the
  own report is aggregated locally. `send_userquake()` now returns `bool` and gained
  the missing Windows PeerId guard.
- `MaintainTimer` constants pinned as named macros: `EPSP_JOIN_WATCH_S_DEFAULT 90`
  (processTimeoutCount 9×10 s), `ECHO_INTERVAL 600` (60×10 s),
  `EPSP_LOWCONN_THRESH_S_DEFAULT 60` (6×10 s).
- `AggregatorMultithread`: 8 threads hammer the real AddUserquake+evaluate path for
  1.5 s (8 036 reports) — crash-free under ASan/UBSan and **OnNew fires exactly once**
  per episode (EventOrderTest), OnUpdate for the rest.

G-32 (PeerManagerRaiseDataEventTest, 35 methods) is sized as its own round in the
roadmap — next up.

## 4. Verification (final tree, all re-run)

- `make all` — zero warnings (`-Wall -Wextra`).
- `make strict` — all 5 sources warning-free under the full audit profile (new gate,
  also run by the master suite).
- `tests/run_tests.sh` — **ALL TESTS PASSED** (master suite incl. ASan/UBSan client
  build, selftest with the new null-guard checks, CLI validation, round-5 units,
  hermetic fake-network join + protocol tests, scenarios A/B/C, round-7, round-9,
  round-10 regressions, the two new NUnit ports, and the strict gate).
- `tests/nunit_crypto_regress.sh` / `tests/nunit_client_regress.sh` — exit 0
  standalone (26 + 18 checks).
- GUI smoke: `--demo --screenshot` under Xvfb — window renders, grouped 各地の震度
  panel verified by scale-color pixel counts (1/2/3/4/5弱 rows present).
- Round-9/round-10 GUI unit stubs extended for the new `voice_available` /
  `voice_engine_name` calls (G-06).

## 5. Files touched

`epsp_client.c` (pref emit, strict casts, send_userquake bool+guards, strict expiry,
join-watch/lowconn default macros), `epsp_common.h` (rich verify API, spec-pin
macros, version plumbing), `epsp_verify.c` (NULL guards, rich API, strict expiry),
`epsp_util.c` (strict casts), `epsp_gui.c` (LOG_JA_EN, strict fixes, G-02/03/04/06/
07/08/09/10), `Makefile` (VERSION-derived agent string, `strict` target), 
`tests/run_tests.sh` (F-01 + new gates), `tests/unit_nunit_crypto.c` + runner,
`tests/unit_nunit_client.c` + runner, `tests/unit_round9_gui.c` /
`tests/unit_round10_gui.c` (stubs), `VERSION` → 1.2.2, `patches/0013-round11.patch`.
