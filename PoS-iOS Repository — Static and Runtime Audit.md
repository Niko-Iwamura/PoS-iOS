# PoS-iOS Repository — Static and Runtime Audit

**Audit date:** 2026-12-04  
**Repository:** https://github.com/Niko-Iwamura/PoS-iOS  
**Branch:** `main`  
**Latest commit:** `4f31f73ac31efc5e9894707b8e0e12191e2c70ba` (`probes`)  
**Working tree:** clean at the time of audit

## Executive summary

The repository does not currently contain an iOS application project. No `.xcodeproj`, `.xcworkspace`, `Package.swift`, Swift source, Objective-C source, iOS entitlements, or iOS test target was found. The current deliverable is a Linux GTK/C implementation of P2PQuake, packaged inside `P2PQuake-C-GTK3-1.2.1-linux-x86_64.zip`.

The v1.2.1 implementation passed its client, sanitizer, fake-network, round-7, round-9, and round-10 tests when rebuilt for the host architecture. One concrete defect was found in the release/test packaging: the regression runner attempts to execute a prebuilt x86-64 GUI binary on an ARM64 host instead of rebuilding it. A low-probability null/OOM path was also identified by GCC's static analyzer.

## Repository update

The repository was cloned from the supplied URL and updated to the latest upstream `main` state. The latest commit contains only the `p2pq-121.7z` archive addition; the newest clearly labeled Linux source bundle is v1.2.1 in the repository's ZIP archive.

The repository checkout remained clean. No source or repository files were changed during this audit.

## Scope and limitations

This audit covers the available Linux C/GTK implementation and its bundled tests. It does not constitute an iOS audit because the repository currently has no iOS source or build target. An iOS-specific audit requires the correct iOS repository, branch, or project files.

## Verification performed

### Runtime and regression tests

The following checks passed:

- Client cryptographic and parser selftest
- CLI argument validation
- Round-5 unit tests
- ASan/UBSan client checks
- Hermetic fake-network handshake and protocol tests
- Signature rejection and malformed-packet tests
- Relay and reserved-protocol tests
- Tsunami cancellation parsing and rendering
- Duplicate-IP handling
- Duration-budget handling
- Round-7 regression suite
- Round-9 Windows-notification-parity suite
- Round-10 audit-fix suite
- Audio asynchronous and serialization tests
- Source-built GUI parser selftest

The complete bundled suite reported one failure, described below. All round-10 tests passed independently:

```text
ROUND-10 REGRESSION: ALL PASS
```

### Sanitizers

The client and round-specific unit tests completed without AddressSanitizer or UndefinedBehaviorSanitizer findings.

### Static compilation

Normal `-Wall -Wextra` compilation succeeded. A stricter warning-as-error build using the following additional diagnostics did not complete:

```text
-Wpedantic -Wconversion -Wshadow -Wformat=2 -Wundef
-Wpointer-arith -Wstrict-prototypes -Wmissing-prototypes
-Wdouble-promotion -Werror
```

The failures are compiler diagnostics rather than observed runtime crashes. They are listed under static findings.

## Findings

### F-01 — Regression runner executes incompatible prebuilt GUI binary

**Severity:** Medium for release/test portability; low for the product itself  
**Category:** Test infrastructure and packaging  
**Status:** Confirmed and reproduced

The v1.2.1 archive is labeled `linux-x86_64` and contains prebuilt x86-64 binaries:

```text
epsp_gui:    ELF 64-bit LSB pie executable, x86-64
epsp_client: ELF 64-bit LSB pie executable, x86-64
```

The audit host is ARM64:

```text
aarch64
```

`tests/run_tests.sh` checks whether `./epsp_gui` is executable. If it is, the script uses that binary directly instead of rebuilding it:

```sh
if [ ! -x ./epsp_gui ]; then
    # build a selftest binary
else
    GST=./epsp_gui
fi
```

On the ARM64 host, this results in:

```text
./epsp_gui: cannot execute binary file: Exec format error
```

The bundled suite consequently reports:

```text
FAIL: GUI parser selftest
```

This is a harness/release portability defect, not a GUI parser failure. Rebuilding the GUI from the included source and running the same selftest produced:

```text
intarr truncated: OK
intarr normal: OK
intarr empty: OK
dbl finite gate: OK
geo bounds: OK
GUI selftest: OK
```

**Recommended fix:**

1. Always build the selftest binary from source in the test runner; or
2. Compare the packaged binary architecture with the host architecture before executing it; or
3. Ship architecture-specific packages and select the matching package in CI.

The runner should also fail clearly when a prebuilt binary is incompatible rather than reporting a product-level parser failure.

### F-02 — Null/OOM path in crypto selftest can call `strlen(NULL)`

**Severity:** Low  
**Category:** Defensive memory handling  
**Status:** Static-analysis finding; not reached under ordinary test conditions

GCC's `-fanalyzer` identified a path in the crypto selftest where `b64_encode()` can return `NULL` after allocation failure. The resulting `priv_b64` value is passed to `epsp_sign_payload()`, which calls the C-string decoder:

```c
uint8_t *der = b64_decode(priv_b64, &derlen);
```

The wrapper then calls:

```c
return b64_decode_n(in, strlen(in), outlen);
```

without checking whether `in` is `NULL`. Under severe memory exhaustion, this can become a null-pointer read/crash.

The normal selftest and all sanitizer runs passed because the allocation-failure branch was not triggered.

**Recommended fix:**

- Check `priv_b64` and `pub_b64` immediately after encoding in the selftest.
- Make `b64_decode()` reject `NULL` input before calling `strlen()`.
- Consider adding an allocation-failure test or fault-injection unit test for the crypto helpers.

### F-03 — Strict warning-as-error build fails on portability/precision diagnostics

**Severity:** Low to Medium for portability and maintainability  
**Category:** Static quality gate  
**Status:** Confirmed

The strict build failed on these diagnostics:

- `epsp_client.c:57`: conversion of `tv_nsec` to `double`
- `epsp_client.c:326`: `time_t`/integer conversion when generating a random seed
- `epsp_client.c:2468`, `2470`, `2522`, `2523`: implicit `float` to `double` promotion in userquake confidence calculations

These warnings did not produce runtime failures in the available tests, but they prevent a warning-as-error build and can conceal future conversion defects on other architectures.

**Recommended fix:**

- Use explicit casts with documented precision expectations for time calculations.
- Construct the random seed using an explicitly sized unsigned integer type.
- Use `INFINITY` with an explicitly double-typed expression or cast the value consistently.
- Keep the strict warning profile in CI without `-Werror` initially, then resolve diagnostics incrementally.

### Analyzer warning not classified as a product bug

GCC's analyzer reported `order[i]` as potentially uninitialized in the server-shuffle routine. The code initializes the complete array before entering the shuffle:

```c
for (int i = 0; i < N_SERVERS; i++) order[i] = i;
```

The warning appears to be an analyzer limitation involving the computed array length and was not reproduced at runtime. It is not classified as a confirmed defect.

## Test result summary

| Area | Result |
|---|---:|
| Client selftest | PASS |
| CLI validation | PASS |
| ASan/UBSan client tests | PASS |
| Hermetic fake-network tests | PASS |
| Round-7 regression | PASS |
| Round-9 regression | PASS |
| Round-10 regression | PASS |
| Source-built GUI selftest | PASS |
| Bundled GUI selftest using packaged binary | FAIL — x86-64 binary on ARM64 host |
| Strict warning-as-error build | FAIL — conversion/promotion diagnostics |
| GCC static analyzer | Findings recorded above; one likely false positive |

## Overall conclusion

The current v1.2.1 Linux implementation is functionally healthy under the available runtime and sanitizer coverage when compiled for the host architecture. The primary confirmed issue is the architecture-sensitive test/release packaging behavior. The code also contains a low-probability unchecked allocation path in the crypto selftest and is not clean under a strict warning-as-error profile.

No iOS-specific conclusion can be made from this repository until an iOS project and source tree are published or the correct repository is supplied.
