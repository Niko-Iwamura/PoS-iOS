# FIXES 1.2.3 — Round 12: architecture-aware packaged launchers (audit 2026-12-04 F-01)

**Date:** 2026-12-04
**Input:** the audit *"PoS-iOS Repository — v1.2.2 Static and Runtime Audit"*
(commit `051e6e8`, `122_bughunt.7z`) — findings F-01 (launcher architecture blindness,
Confirmed) and F-02 (no functional/runtime defect in v1.2.2 — no action).  The
`-fanalyzer` log's two warnings (CWE-457 `order[i]`, CWE-401 iconv `cd`) remain the
documented false positives from FIXES-1.2.2; the live-network logs
(ARM64 GUI + headless client, joined, 1 715 peers, key allocated, clean exit) found
no product defect.
**Baseline:** v1.2.2 (repo commit `50f6932`, zip byte-identical to the round-11
delivery).
**Deliverable:** `P2PQuake-C-GTK3-1.2.3-linux-x86_64.zip` (VERSION `1.2.3`); delta
`patches/0014-round12.patch`.

## 1. The finding — F-01: packaged launchers do not detect host architecture

The v1.2.2 zip is `linux-x86_64`, but both launchers only tested whether the binary
file exists and is executable — never whether it matches the host CPU.  On the ARM64
audit host:

| command | v1.2.2 behavior | why |
| --- | --- | --- |
| `./epsp_gui --selftest` | `cannot execute binary file: Exec format error` (126) | kernel refuses the x86-64 ELF |
| `./run_gui.sh --selftest` | **`ERROR: GTK3 runtime libraries not found (install libgtk-3-0).`** (1) | `ldd` cannot inspect a foreign-arch ELF, so the `grep libgtk-3` sanity check false-fails — misleading: GTK3 *was* installed |
| `./run_client.sh …` | `Exec format error` at `exec` | the incompatible binary is trusted blindly |

## 2. The fix — all five audit recommendations

### New helper `epsp_arch.sh` (rec. 1: detect architecture before use)
A POSIX-sh ELF reader with **zero external dependencies** (works on minimal systems
where `file`/`readelf` are absent):
- `host` — host architecture name from `uname -m` (x86-64, aarch64, arm, riscv64,
  ppc64le, s390x, loongarch64, i386, mips);
- `elf FILE` — the file's ELF architecture name (`non-elf` otherwise).  Decodes the
  16-bit `e_machine` field at ELF offset 18 honoring the header's own endianness
  byte (little- AND big-endian ELF headers decode correctly — verified by forging
  an s390x header in the regression);
- `match FILE` — exit 0 when the binary fits this host; exit 1 with
  `mismatch: <arch> binary on <host> host` on stderr when it definitely does not.
  Unknown hosts and non-ELF executables **never block** (fail-open, like v1.2.2).

### Auto-rebuild on mismatch (rec. 2)
Both launchers gate the packaged binary through `epsp_arch.sh match` **before
anything else**.  On a mismatch with `make`+`cc` available, the foreign binary is
removed and rebuilt from source:
- `run_gui.sh`: `rm -f ./epsp_gui && make gui` (then a re-check that the rebuilt
  binary is native — a failed or cross-compiled build cannot slip through to a
  confusing exec error);
- `run_client.sh`: `rm -f ./epsp_client && make client`.
The `rm` is essential: the freshly-extracted foreign binary is *newer* than the
sources, so without it `make` would consider the target up to date and re-fail at
`exec` (covered by the regression: the forged binary is deliberately left newer
than the copied sources).

### Precise message without a toolchain (rec. 3)
When the architecture mismatches and no toolchain can rebuild, both launchers now
print exactly the audit's requested shape and exit 1:

```
ERROR: this package's aarch64 binary cannot run on x86-64, and no make/cc
toolchain is available to rebuild it.
       Build from source (see README-C.md) or use an x86-64 package.
```

### Both launchers (rec. 4) — and the GTK check demoted (rec. 5)
The same gate protects `run_gui.sh` and `run_client.sh`.  The GTK3 runtime sanity
check in `run_gui.sh` now runs **only after** the binary is known to be executable
on this host, so "GTK3 runtime libraries not found" can only ever mean what it says.

### Bonus: headless rebuilds no longer need GTK dev headers
`run_client.sh` now runs `make client` (not `make all`): rebuilding the CLI on a
headless foreign-arch box no longer requires the gtk+-3.0 dev headers.  The
missing-binary path keeps the previous rebuild behavior.

## 3. Regression gate — `tests/round12_regress.sh` (16 checks)

Forges foreign-architecture binaries by patching `e_machine` of a native build
(aarch64 on non-aarch64 hosts, x86-64 on aarch64 hosts) and asserts:

**epsp_arch.sh units** — host recognized; native binary accepted; foreign ELF
decoded by name; foreign binary rejected; big-endian (s390x) header decoded and
rejected; non-ELF file reported `non-elf` and never blocks.

**Launcher e2e (toolchain present)** — `run_client.sh`/`run_gui.sh` with a forged
foreign binary: auto-rebuild message, `--selftest` rc 0, rebuilt binary is native.
(The GUI leg is skipped gracefully when gtk dev headers are absent, mirroring the
main suite's GUI-selftest guard.)

**Launcher e2e (no toolchain — stub PATH without make/cc)** — both launchers:
precise packaging message (`package's <foreign> binary cannot run on <host>` +
"Build from source"), exit 1, and — the audit's core complaint — the output must
**not** contain `GTK3 runtime libraries not found`.

**v1.2.2 behavior preserved** — a native binary still runs with no toolchain
installed (no rebuild, no warning, straight to exec).

Wired into `tests/run_tests.sh` as a suite gate (`round-12 launcher arch gate`).

**Suite hardening found during packaged-tree verification:** the six
sub-suite guards used `[ -x tests/<name>.sh ]`, so an extraction that drops
the executable bit (e.g. Python `zipfile.extractall`) silently SKIPPED six
gates — a false green (observed: 63 instead of 69 PASS lines, rc 0).  The
guards now use `[ -f … ]` and invoke the scripts via `sh`, so permission
loss can no longer mask a failing sub-suite.

## 4. Verification

- `tests/run_tests.sh` — full suite (69 PASS gates incl. round-12's 16 checks)
  reports `ALL TESTS PASSED` on the packaged tree, extracted with
  permission-dropping `zipfile.extractall` (proving the hardened guards).
- All three launcher paths re-verified manually on x86-64 with forged aarch64
  binaries: rebuild+selftest (rc 0), precise error (rc 1, correct arch names),
  native passthrough (rc 0); big-endian forged s390x header decodes correctly.
- `make strict` — still warning-free (no C changes this round; the two known
  `-fanalyzer` false positives are unchanged and documented).
- Live-network behavior is untouched (no `.c` changes), matching the audit's
  F-02 "no functional defect" conclusion.

## 5. Files touched

`epsp_arch.sh` (new), `run_gui.sh`, `run_client.sh`, `tests/round12_regress.sh`
(new), `tests/run_tests.sh` (round-12 gate + `-x`→`-f`/`sh` guard hardening),
`epsp_common.h` (version fallback → 1.2.3), `VERSION` → 1.2.3,
`README-C.md` (v1.2.3 section, file table), `patches/0014-round12.patch`,
`docs/FIXES-1.2.3.md`.
