# Review report — v1.1.6 (round 6: independent audit)

Date: 2026-12-01
Scope: independent audit of the shipped v1.1.6 tree (`work/fix2/P2PQuake-C-GTK3`,
`VERSION` = 1.1.6) against the official reference implementation
(`github.com/p2pquake/epsp-peer-cs`, the Windows v0.35 client), the EPSP v0.38
specification, and the JQuake/P2PQuake reference material in the `PoS-iOS`
repository.

Method:

* Restored the sandbox build environment (the sandbox ships only the GTK3
  runtime; the dev headers/pkg-config files live in the local Debian root
  under `work/gtkdev/root` — the glib dev package had to be re-bridged) and
  rebuilt both binaries from source. `tests/run_tests.sh`: **62/62 PASS**.
* Read every line of `epsp_client.c`, `epsp_util.c`, `epsp_verify.c`,
  `epsp_voice.c`, `epsp_gui.c` and `epsp_common.h`.
* Cross-checked the protocol behaviour against the reference client's state
  machine (`Client/Peer/Manager/PeerManager.cs`, `Client/Client/State/*`,
  `PKCSPeerCrypto/Verifier.cs`, `WpfClient/Notifications/SoundPlayer.cs`)
  and the spec (`docs/EPSP_specification_v0.38.txt`).
* Wrote a probe for every suspected defect; outputs are quoted below and the
  probe sources are in `round6-probes/`.
* Ran the full hermetic fake-network flow under ThreadSanitizer:
  **0 warnings** (the round-5 claim reproduces).

Severity: **High** = a core feature is broken for real network data;
**Medium** = wrong behaviour or a DoS vector in realistic use;
**Low** = cosmetic, robustness or portability.

---

## Findings summary

| # | Severity | Finding | Location |
|---|----------|---------|----------|
| 1 | **High** | Earthquake `areas[]` names and scales are **double-converted** (CP932→UTF-8 twice) → mojibake; the map never paints observed areas and the details panel is garbled | `epsp_client.c:1740-1747` |
| 2 | Medium | `emit_jsonf()` **truncates every event body at 8192 bytes** → large 551s lose the tail of `areas`, `--log` gets invalid JSON | `epsp_util.c:981,992` |
| 3 | Medium | An **unverified 561 overwrites `total_peers`** → the relay hop limit can be inflated arbitrarily (loop protection bypass) and the network-size display is spoofable | `epsp_client.c:1883-1887`, `epsp_gui.c:1946-1950` |
| 4 | Medium | The GUI **plays the EEW chime for an unverified 561** (and for a forged cancellation), contradicting the forged-packet alarm policy used for 551/552 | `epsp_gui.c:1796-1804,1854-1869` |
| 5 | Medium-low | Legacy **950/951 EEW packets are treated as live alarms** (950: banner + sound; 951: chime); the reference ignores the deprecated 950/951 formats | `epsp_client.c:1920-1933` |
| 6 | Low-medium | **Earthquake chime selection is wrong** for intensity 4/5弱/5強/6+/7, and `P2PQ_Snd9` (the *userquake* chime in Windows) is used for earthquakes | `epsp_voice.c:208-215`, `epsp_gui.c:1678-1680` |
| 7 | Low-medium | The GUI **sums the running `users` counter across userquake events** → report counts inflated to N(N+1)/2 | `epsp_client.c:2106-2125`, `epsp_gui.c:1163,1441` |
| 8 | Low-medium | `jrecv()` **casts `HUGE_VAL` to `int` (undefined behaviour)**; with the project's own `-O1` ASan build shape the run-forever join timeout collapses to 1 ms | `epsp_client.c:122-131` |
| 9 | Low | `EPSP_SOFTWARE_VERSION` is still **"1.1.4"** in a 1.1.6 package (About dialog, 131/614/634 agent strings) | `epsp_common.h:28`, `epsp_gui.c:2274` |
| 10 | Low | `area_name()`/`area_name_en()` return a **static fallback buffer** that is not thread-safe (multiple peer reader threads) | `epsp_util.c:885-901` |
| 11 | Low | Right-panel **detail / EEW region text / area rows are silently truncated** (512 B, ~448 B, 120 rows) | `epsp_gui.c:1389-1411,1491-1495` |
| 12 | Low | `on_areapeers()` **sums attacker-controlled counts** with signed-overflow UB | `epsp_client.c:1875` |

---

## 1. [High] Earthquake `areas[]` names and scales are double-converted

**Symptom.** For every 551 received from the network, the `areas` array in the
JSON event stream contains mojibake instead of the observation-area names, and
Japanese scales (`5弱`, `5強`, …) are corrupted as well. The GUI matches map
polygons **by name** (`map_find_poly()` → `strcmp()` against
`map/areas.bin`), so no intensity polygon is ever painted for a real 551; the
"各地の震度" panel shows garbled names, and the scale colour for `5強`/`6強`
falls back to the weaker `5弱`/`6弱` colour because `strstr("強")` no longer
matches.

**Evidence** (`round6-probes/probe_areas_json.c`):

```
5弱          wire (CP932) = 35 8e e3
              once = 5弱    json_escape(once) = "5蠑ｱ"
5強          wire (CP932) = 35 8b ad
              once = 5強    json_escape(once) = "5蠑ｷ"
宮城県中部   wire (CP932) = 8b 7b 8f e9 8c a7 92 86 95 94
              once = 宮城県中部
              json_escape(once) = "螳ｮ蝓守恁荳ｭ驛ｨ"
```

End-to-end through `handle_data()` (`probe_handle_551.c`, synthetic 551):

```
"areas":[{"name":"螳ｮ蝓守恁荳ｭ驛ｨ","scale":"3"},
         {"name":"莉吝ｱｱ蟶?","scale":"2"}]
```

**Root cause.** `on_earthquake()` converts the detail tokens to UTF-8 and
then passes the *already UTF-8* text to `json_escape()`, which converts
CP932→UTF-8 again:

```c
char *nm = cp932_to_utf8(np, nn);                 /* UTF-8 */
char *jn = json_escape((const uint8_t *)nm, strlen(nm));   /* CP932->UTF-8 AGAIN */
char *js = json_escape((const uint8_t *)cur_scale, strlen(cur_scale));
```

`json_escape()` is the raw-CP932 variant; the UTF-8 variant is
`json_escape_str()` (the same file already uses it correctly for the
top-level `occurred`/`epicenter`/`detail` fields).

**Impact.** The earthquake map — the application's central view — never fills
observed-area polygons for network data, and the details panel shows garbage.
This violates the documented behaviour ("matched by name, exactly as the
Windows client does", README §Map) and corrupts the `--log` JSON API.

**Fix.** Use the UTF-8 variant for the two pre-converted strings:

```c
char *jn = json_escape_str(nm);
char *js = json_escape_str(cur_scale);
```

Also guard the GUI's truncated-array comparison
(`epsp_gui.c:1644`: `obj > strchr(p, ']')` compares against NULL when the
line was cut — see finding 2).

---

## 2. [Medium] `emit_jsonf()` truncates event bodies at 8192 bytes

**Symptom.** Every JSON event is formatted into a fixed `char body[8192]`
with `vsnprintf`. A 551 with a realistic number of observation points (the
188-area 詳細震度 format) produces a body of 9–15 KB; the tail is cut and the
emitted line is no longer valid JSON. The GUI keeps only the complete area
objects; the rest of the map is missing. `--log` consumers receive malformed
lines.

**Evidence** (`probe_emit_truncate.c`, 300 areas ≈ 13.4 KB body):

```
body length passed to emit_jsonf: 13419 bytes
emitted line length: 8268 bytes
complete area objects in emitted line: 183
line tail: ...{"name":"宮城県中部183","scale":}
```

**Root cause.** `epsp_util.c:981` `char ts[40], pts[40], body[8192];` and
`vsnprintf(body, sizeof body, fmt, ap)`.

**Impact.** The largest earthquakes — exactly the ones users care about —
render partially even after finding 1 is fixed; the documented JSON event
stream contains invalid JSON.

**Fix.** Size the body dynamically (`vsnprintf(NULL, 0, …)` then `malloc`)
with a generous cap (e.g. 1 MB), or raise the buffer and make the truncation
explicit (drop whole area objects rather than cutting mid-token). Capping the
emitted `areas` to a bounded count (the client already stops at 512) would
also bound the body.

---

## 3. [Medium] An unverified 561 overwrites `total_peers`

**Symptom.** `on_areapeers()` updates `cs->total_peers` from the packet body
**regardless of `sig_ok`**. Any connected peer can send a forged 561 with
e.g. `999,999999999` and set the client's idea of the network size to a
billion.

**Root cause.** `epsp_client.c:1883-1887`:

```c
if (any) {
    pthread_mutex_lock(&cs->state_mx);
    cs->total_peers = total;      /* <- no sig_ok check */
    pthread_mutex_unlock(&cs->state_mx);
}
```

**Impact.** `relay()` derives the hop limit from `sqrt(total_peers)`
(`epsp_client.c:1598`). With a forged total of 10^9 the limit becomes
≈31,600, so every packet with `hops ≤ 999` is relayed — the protocol's
loop/amplification protection is defeated. The GUI's "Network size" and
top-bar counters are spoofed as well (`epsp_gui.c:1946-1950` updates
`st.net_size` without checking `sig_ok`).

The reference client gates this state on the signature:
`Client/Peer/Context.cs:42`
`if (!PeerConfig.Verification || e.IsValid) PeerState.AreaPeerDictionary = e.AreaPeerDictionary;`.

**Fix.** Only update `total_peers` when `sig_ok` is true (the event may still
be emitted with `sig_ok:false` for display), and let the GUI update
`st.net_size` only for `sig_ok:true` events. Also clamp/validate the parsed
counts (finding 12).

---

## 4. [Medium] The GUI plays the EEW chime for an unverified 561

**Symptom.** A 561 that fails signature verification is folded into the
`test` flag (`e->test = true` when `sig_ok:false`), and the final branch
plays the EEW chime for every test packet — including forged ones and forged
cancellations:

```c
if (jget_bool(line, "sig_ok", &sok) && !sok) { e->test = true; e->verified = false; }
...
} else if (e->test && st.sound) {
    voice_chime_eew(true);          /* <- forged 561 rings the alarm chime */
}
```

**Impact.** Forged 551/552 packets are silent (the client and the GUI both
check `sig_ok`), but a forged 561 raises the alarm sound — the opposite of
the stated policy ("only VERIFIED packets may raise the alarm", round 4).
A forged 954 cancellation also chimes.

**Fix.** Keep `verified` separate from `test` and chime only when
`e->verified` (real or test distribution), never for an unverified packet.

---

## 5. [Medium-low] Legacy 950/951 EEW packets raise the real alarm

**Symptom.** `on_eew_check()` maps 950 to `is_eew` and 951 to `is_test`, and
the 950 path is labelled 警報 and raises the full alarm (CLI sound, GUI
banner + chime + voice guidance).

**Reference behaviour.** The Windows client treats 950/951 as the deprecated
配信試験 format: `Client_OnEEWTest()` is empty ("Deprecated:
緊急地震速報（警報）に置き換えます") and `SoundPlayer` does not subscribe to
`OnEEWTest` — 950/951 produce **no UI and no sound**. Only 952–955 (the
Ver0.36+ 部分配信 format) are handled as real alarms.

**Impact.** A legacy 950/951 packet on the live network triggers a false
alarm (banner and sound) in this client while the reference ignores it.

**Fix.** Treat 950/951 as legacy test packets: do not set the alarm label,
do not play the alarm, do not reveal the banner (route them to the
test/unverified display path or ignore them entirely, like the reference).

---

## 6. [Low-medium] Earthquake chime selection is wrong

**Symptom.** `voice_chime_quake()` maps the intensity digit directly to the
sound file and sends 5+ to `P2PQ_Snd9`:

```c
if (scale_digit > 4) scale_digit = 9;
snprintf(path, sizeof path, "%sP2PQ_Snd%d.mp3", g_sound_dir, scale_digit);
```

**Reference behaviour** (`WpfClient/Notifications/SoundPlayer.cs:117-125`,
with `ScaleConverter.Str2Int`: 3→30, 4→40, 5弱→45, 5強→50, 6弱→55, 6強→60,
7→70):

```
scale >= 55 -> Snd4     (6弱, 6強, 7)
scale >= 45 -> Snd3     (5弱, 5弱以上, 5強)
scale >= 30 -> Snd2     (3, 4)
else         -> Snd1    (1, 2)
```

`P2PQ_Snd9` is the **userquake** chime in the Windows client
(`MediatorContext_OnNewUserquakeEvaluation → P2PQ_Snd9`), not an earthquake
sound. So this client plays the wrong clip for every intensity that actually
sounds (≥ 4): 4 → Snd4 instead of Snd2; 5弱/5強/6弱/6強/7 → the userquake
chime instead of Snd3/Snd4. It also never plays `Snd9` for userquakes.

**Fix.** Implement the reference mapping (3–4→Snd2, 5弱/5強→Snd3, 6+→Snd4,
optionally 1–2→Snd1) and use `Snd9` for userquake evaluations if that
feature is wanted.

---

## 7. [Low-medium] The GUI sums the running `users` counter

**Symptom.** The client's `on_userquake()` emits `users` as the number of
distinct public keys seen for the area **so far** in the 30 s window (a
running total). The GUI inserts one record per event and **sums** `users`
across records:

```c
/* epsp_gui.c:1163 */ total += st.uqs[i].users;
/* epsp_gui.c:1441 */ agg[k].users += st.uqs[i].users;
```

Three distinct reports for the same area produce events with
`users = 1, 2, 3`, so the GUI displays 1+2+3 = **6 reports** instead of 3
(N reports → N(N+1)/2).

**Fix.** Either emit a per-event delta (`1` per accepted report) and keep
summing in the GUI, or make the GUI take the latest `users` value per area
instead of summing.

---

## 8. [Low-medium] `jrecv()` casts `HUGE_VAL` to `int` (UB)

**Symptom.** With no `--duration` (the default for the GUI and the plain
CLI), `deadline_left()` returns `HUGE_VAL`; `jrecv()` then evaluates
`(int)(left * 1000.0)`, which is undefined behaviour. With the project's own
`-O1` build shape the conversion yields `INT_MIN`, the `ms < 1` clamp turns
it into **1 ms**, and every server reply is polled with a 1 ms timeout — on a
real network the join never completes.

**Evidence** (instrumented `jrecv` in the real client, run-forever mode):

```
-O1 build: PROBE jrecv: left=inf ms=1     tmo=10000
-O2 build: PROBE jrecv: left=inf ms=10000 tmo=10000
```

`round6-probes/probe_jrecv_hugeval.c` reproduces the 1 ms result with the
same code shape. The shipped Makefile build (`-O2`) happens to fold the
conversion to `INT_MAX` and is saved by the `ms > tmo_ms` clamp; the ASan /
UBSan build in `tests/run_tests.sh` is `-O1` and only works because the
tests always pass `--duration`.

**Fix.** Handle the "no deadline" case explicitly:

```c
int ms = tmo_ms;                        /* HUGE_VAL / no deadline */
if (left < (double)INT_MAX / 1000.0) {  /* finite deadline */
    ms = (int)(left * 1000.0);
    if (ms < 1) ms = 1;
    if (ms > tmo_ms) ms = tmo_ms;
}
```

---

## 9. [Low] Version string is still "1.1.4"

`epsp_common.h:28` defines `EPSP_SOFTWARE_VERSION "1.1.4"` while the package
is 1.1.6 (`VERSION`). The GUI About dialog (`epsp_gui.c:2274`) and the
131/614/634 agent strings (`agent_str()`) therefore announce 1.1.4. Bump the
constant (or generate it from `VERSION`) so builds are traceable.

## 10. [Low] `area_name()` fallback buffer is not thread-safe

`area_name()`/`area_name_en()` return a `static char fallback[32]` for codes
missing from the CSV. They are called from multiple peer reader threads
(`on_eew_check`, `on_userquake`) without a lock, so concurrent unknown codes
race on the buffer (C11 data race / garbled text). TSan did not hit it in the
fake flow because every code used there is known. Use a thread-local buffer
or a constant string.

## 11. [Low] Silent display truncation

The right panel formats the 551 detail into a 512-byte buffer
(`epsp_gui.c:1404-1411`), EEW region text into ~448 bytes
(`epsp_gui.c:1491-1495`) and shows at most 120 area rows
(`epsp_gui.c:1389-1402`). Long 遠地地震 free text, long EEW region lists and
large intensity tables are cut without any indication. Use a scrollable
label/text view or larger buffers.

## 12. [Low] `on_areapeers()` sums untrusted counts with signed overflow

`total += strtol(...)` (`epsp_client.c:1875`) on attacker-controlled 561
bodies can overflow `long` (UB). Validate each count (e.g. `0 … 10^6`) and
stop at a sane total; this also bounds finding 3.

---

## Behavioural differences (not defects)

These differ from the Windows client but are defensible; listed for
completeness:

* **Hop-exceeded packets** are displayed locally but not relayed
  (`relay()` returns); the reference drops them entirely.
* **116 5th field** sends `max(connections, 4)`; the reference sends its
  configured `MaxConnections` (4, or 20 when the port is open).
* **Earthquake sound threshold** is intensity ≥ 4; the Windows default
  `MinScale` is 10 (every quake chimes, with the severity-specific clip).
* **Userquake window** is 30 s (spec recommendation); the reference uses
  40 s since the last report, and computes a confidence evaluation rather
  than raw counts.
* **615/635 inquiry echo** is relayed but not answered; the spec makes full
  support optional and relaying mandatory.
* **Echo key renewal** starts 30 min before expiry (spec); the reference
  renews only once the key has expired.

## Test-coverage gaps

The 62-check suite does not cover the paths above. Suggested additions:

1. `areas[]` encoding: feed a CP932 551 through `handle_data()` and assert
   the JSON names equal the UTF-8 names (`round6-probes/probe_handle_551.c`).
2. `emit_jsonf()` size: a >8 KB body must be emitted complete and parse as
   JSON (`probe_emit_truncate.c`).
3. Unverified 561 must not change `total_peers` (assert before/after).
4. GUI `on_eew` with `sig_ok:false` must not chime (needs a headless GTK
   test or a unit-testable helper).
5. Run the fake-network flow **without `--duration`** on the `-O1` build to
   lock in finding 8.
6. Chime mapping table test against the reference `calcSoundType`.

## Priority order

1. Finding 1 (map/details broken for every real 551) — small, local fix.
2. Finding 3 (hop-limit bypass) — one-line `sig_ok` gate.
3. Finding 2 (large-quake truncation) — dynamic body sizing.
4. Finding 4 (forged 561 chime) — separate `verified`/`test`.
5. Findings 5–8 — behavioural corrections.
6. Findings 9–12 — hygiene.

## Appendix — probe sources

`round6-probes/` contains:

| File | Purpose | Build |
| --- | --- | --- |
| `probe_areas_json.c` | shows `json_escape()` double-converting UTF-8 | `cc -I<src> … epsp_util.c epsp_verify.c` |
| `probe_handle_551.c` | end-to-end 551 through `handle_data()` | build `epsp_client.c` with `-Dmain=epsp_client_main`, link the rest |
| `probe_emit_truncate.c` | shows the 8192-byte body cap | `cc -I<src> … epsp_util.c epsp_verify.c` |
| `probe_jrecv_hugeval.c` | reproduces the `HUGE_VAL`→`int` UB | `cc -O1` / `cc -O2` |

The full 62-check regression suite still passes on the restored tree; none of
the findings above are covered by it.
