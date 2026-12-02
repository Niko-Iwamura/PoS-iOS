# PoS-iOS repository audit

**Audit date:** 2026-12-02  
**Repository:** `https://github.com/Niko-Iwamura/PoS-iOS`  
**Latest cloned commit:** `28a55ec` (`main`, shallow clone)

## Scope and important qualification

The latest repository state does **not** contain an iOS/Xcode project or Swift/Objective-C source. It contains archive bundles for a Linux GTK/C client (`P2PQuake-C-GTK3`) and related Windows/JQuake materials. The newest embedded source package is `P2PQuake-C-GTK3` version **1.1.8**, so the static/runtime checks below target that package. No iOS runtime or Xcode build could be executed in this environment.

## Verification performed

- Cloned the latest repository state and inspected the complete top-level tree.
- Installed the required archive and C development tooling, extracted the 1.1.8 source bundle.
- Ran `tests/run_tests.sh`: the client self-tests, CLI validation, round-5 unit tests, and ASan/UBSan unit test passed.
- Ran `make` with `-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wformat=2 -Wundef -Wpointer-arith -Wstrict-prototypes`: build succeeded.
- Ran `./epsp_client --selftest`: passed.
- Ran `./epsp_gui --selftest`: passed.
- Attempted the hermetic fake-network test. It reached the joined state and then stopped because the test launches the client in a non-interactive background context while the client reads stdin; the harness therefore did not complete its assertions.

## Findings

### 1. Latest-tree identity truncation/inconsistent deduplication — Medium-low

**Locations:**

- `epsp_client.c:821-860` (`store_keys`)
- `epsp_client.c:2519-2550` (`on_userquake` key identity)
- `epsp_client.c:2578-2582` (stored report identity)
- `epsp_client.c:2778-2823` (`send_userquake` local aggregation)
- `epsp_common.h:162` (`char pub[256]`)

`store_keys()` copies the server-provided public key with `strndup()` using the packet field length and does not enforce the 256-byte identity limit. The public key can therefore be longer than the fixed `char pub[256]` fields used by the local userquake identity/deduplication structures.

The compiler flags this at `epsp_client.c:2821-2822`:

```text
warning: '%s' directive may be truncated ... writing up to 2047 bytes into a region of size 256
```

The code paths are inconsistent:

- `send_userquake()` sends the full `pub` on the wire but stores only its first 255 bytes in the local aggregation.
- `on_userquake()` accepts a remote identity only when `flen[2] < sizeof pub`; longer identities are left as an empty string.
- Consequently, a long local key and its full wire form can be treated as different identities, inflating local counts; multiple oversized remote identities can all collapse to the same empty identity and be dropped as duplicates.

**Impact:** incorrect userquake counts/confidence and inconsistent behavior for valid-but-larger key sizes or malformed/oversized key material. It also explains the compiler truncation warning.

**Recommended fix:** define one protocol maximum for each key field, reject keys exceeding the maximum before verification/storage, and use the same validated canonical key representation for wire transmission, local aggregation, and duplicate detection. Do not silently truncate identity values.

### 2. Bundled fake-network regression test is non-hermetic in non-TTY execution — Low (test infrastructure)

**Locations:**

- `tests/run_tests.sh:75-85` (client launched without stdin redirection)
- `epsp_client.c:2846-2863` (stdin reader)

The test starts the client in a background shell job without redirecting stdin. In this environment the client prints:

```text
Listening on the P2PQuake network. Press ENTER to send ...
```

and then is stopped while trying to read the controlling terminal. The fake peer reaches the joined state and injects packets, but the shell test does not reach its assertion phase. This is a harness defect, not evidence of a client crash.

**Recommended fix:** launch the client with `</dev/null` for a network-only test, or provide a dedicated pipe and close it after the injection sequence. Also make the harness fail explicitly when the client is stopped rather than waiting for the long timeout.

### 3. Repository/platform mismatch — Blocking scope issue

The repository name and user request indicate iOS, but the latest commit contains no `.xcodeproj`, `.xcworkspace`, `Package.swift`, Swift, Objective-C, iOS entitlements, or iOS tests. The actual shipped code is Linux GTK/C plus archives. Therefore an iOS bug audit cannot be completed against this repository as currently published.

**Recommended fix:** publish the iOS source/project in this repository or provide the correct repository URL/branch. Once available, run `xcodebuild test` on the supported scheme and execute iOS runtime/UI tests.

## Existing audit material in the repository

`REVIEW-1.1.6.md` already documents twelve findings against the older 1.1.6 C tree, including double CP932 conversion, fixed-size JSON truncation, unverified 561 state updates, forged-alert chimes, legacy 950/951 handling, chime mapping, counter aggregation, timeout UB, version skew, thread-unsafe fallback buffers, GUI truncation, and signed-overflow risk. Those findings are historical repository content; this audit did not assume they still apply unchanged to 1.1.8.

## Overall result

- **No iOS code was available to test.**
- **1.1.8 C/GTK source builds successfully.**
- **Direct client and GUI self-tests pass.**
- **ASan/UBSan unit coverage passes.**
- **One latest-tree data-integrity defect was identified around unbounded public-key storage versus fixed-width userquake deduplication.**
- **The full fake-network suite is currently blocked by its non-TTY stdin handling.**
