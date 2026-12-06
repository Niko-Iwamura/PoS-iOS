# P2PQuake C/GTK3 1.2.8 — Normal-user test report

- **Date:** 2026-12-06
- **Commit tested:** `b9a6ff8` "v128" — `P2PQuake-C-GTK3-1.2.8-linux-x86_64.zip` (`VERSION` 1.2.8)
- **Method:** used the way an ordinary user would: the shipped prebuilt `epsp_client` / `epsp_gui`, the `run_*.sh`
  wrappers, command-line options, `gui.ini` edits, install in an odd path, a 4-minute run against the **live** P2PQuake
  network, shutdown/crash behaviour, and a rebuild with plain `make`. The GUI ran on a Broadway display (no clicking possible).
- **Note:** nothing was sent to the live network (the ENTER / 揺れた！ report path was deliberately not used).

## Result: no crash, hang, leak or data-corruption bug found at user level

### 1.2.7 bugs re-checked on 1.2.8 (all fixed)

| 1.2.7 bug | Re-test | Result |
|---|---|---|
| BUG-127-01 stuck line tail | `poc127/idle_tail.c` | line #1 now completes at t=1.5 s (reader resume); pending tail = 0 at t=5 s |
| BUG-127-02 map index SEGV | `poc127/map_poc.c` + `map_poc_min.bin` | `map_load_file` → rejected (npoly=0) |
| BUG-127-03 detail text dropped | `real_long.jsonl` and 1200 seed lines through `dispatch_line()` | 0 "Failed to set text" warnings (was 4 / 571) |
| BUG-127-04 false `truncated` | `poc127/trunc_flag.c` | 1023→False, **1024→False**, 1025→True |

### What was exercised and worked

| Scenario | Result |
|---|---|
| `epsp_client --selftest` | PASS |
| 60 s live run, area 010, `--log` | joined (network size 2186), 3 peers, areapeers event logged, clean `bye` |
| 4-minute client + GUI soak (two instances, ports 6911/6912) | client RSS 5.6 MB, GUI RSS 99 MB, CPU ≈ 0 %, no growth, no errors |
| Bad options (`--port 0/99999/abc`, `--duration -5`, `--area 0100`, `--json-fd abc`, unknown option) | clear message, rc=2 |
| `--log /nonexistent/x` | warning, client continues |
| Second client on the same port | "cannot listen … (outbound-only mode)", still joins |
| SIGINT on client | clean exit with stats |
| GUI killed with SIGKILL | spawned client exits by itself within 4 s (no orphan) |
| GUI killed with SIGTERM | no orphan, no zombie |
| Install path with spaces, non-ASCII, quotes, `&`, `()`; started from `/` | client and GUI work, `gui.ini` written next to the binary |
| `gui.ini` with junk (`port=abc`, `area=xyz`, `port=70000`, `lang=fr`, empty) | GUI starts with defaults, rewrites a sane file |
| GUI `area=010` | spawns `--area=010` (zero-padded correctly) |
| `run_client.sh` from another cwd | works |
| Offline (no network namespace) | 5 servers tried, "join failed — retrying in 15 s", no busy loop |
| `make` from source | builds clean in ~3 s |

## Minor observations (not crashes)

1. **`--area` accepts any 3-digit code, including ones not in `epsp-area.csv`** (e.g. `--area 999`). The client joins and
   later prints "Press ENTER to send 感知情報 for area 999". A typo would put a user's reports under a non-existent area.
   Suggest validating against the area table. *(Severity: Low, UX.)*
2. **`--json-fd 77` (a closed/invalid fd) logs "JSON event queue overflow: 1 events dropped"** — misleading; the real
   problem is a bad descriptor. *(Info.)*
3. **Join sometimes logs `expected 236, got (timeout)`** (seen 3 times in ~10 starts, also in the second-client-on-same-IP
   case) and then recovers on the retry. The server answered 116 too late (10 s limit); looks server-side, the client's
   retry works. The message could say "no reply to peer-id request" instead. *(Info.)*
4. **`gui.ini` `area=xyz` → saved as 901, but `area=-5` / `area=1234` → 900.** Both are "invalid"; the fallback differs.
   *(Info, cosmetic.)*
5. **Read-only install directory:** the GUI starts but cannot save settings and prints nothing to stderr (the GUI log
   panel could not be checked). *(Info; unverified in the UI.)*

## Not covered

- Clicking through settings / 接続先 dialogs, the 揺れた！ button, EN toggle, tray/notification behaviour (needs a real
  display or an automation tool — none available here).
- Receiving a real earthquake/EEW/tsunami (none occurred during the runs; signed real events cannot be forged).
- GUI offline behaviour (Broadway uses an abstract socket that a new network namespace hides).
- Audio output (`--sound`): players `aplay/paplay/pw-play` exist but no event arrived to trigger one.
