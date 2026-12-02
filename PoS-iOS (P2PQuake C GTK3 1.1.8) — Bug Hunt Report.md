# PoS-iOS (P2PQuake C/GTK3 1.1.8) — Bug Hunt Report

Static and runtime analysis of the latest archive in `Niko-Iwamura/PoS-iOS`, 2 December 2026.

## Scope

The repo is named `PoS-iOS`, but it holds the P2PQuake C/GTK3 Linux client, not an iOS app. The newest commit (28a55ec, 2026-12-02) adds `1-1-8.7z`, which contains `P2PQuake-C-GTK3-1.1.8-linux-x86_64.zip`. That tree is what was analysed.

## Methods

- **Static:** a build with `-Wall -Wextra`, cppcheck, a grep for risky libc calls, and a manual read of the packet and JSON parsers.
- **Runtime:** an ASan/UBSan build, the shipped regression suite, a mutation fuzzer, a fuzz harness on the GUI's JSON helpers, and a benchmark of the userquake evaluation.
- **Shipped suite:** it passes (no failures) once the server hostnames resolve. The first run showed 36 failures only because the sandbox had no DNS.
- **Network fuzzing:** about 17,000 mutated packets over about 1,300 connections, with no sanitizer findings.
- **Not tested:** a live GUI window (no Xvfb run) and the real P2PQuake network.

## Bugs

### 1. Userquake evaluation slows to a crawl in a big earthquake (high)

**Cause:** `uq_eval_locked()` in `epsp_client.c` re-evaluates every prefix of the report list on each new report. Each prefix evaluation is itself quadratic, so total work grows roughly as the fourth power of the report count. It all runs while holding `uq_mx`.

**Measured** (reports all within the 40 s window, optimized build, no log or JSON output):

| Reports | Total evaluation time |
| --- | --- |
| 250 | 0.34 s |
| 500 | 4 s |
| 1000 | 61 s |
| 2000 | did not finish in 280 s |

**Impact:** a large quake with a thousand or so verified reports would stall the client for about a minute or more.

**Fix:** keep running per-area and per-region counts and evaluate only the newest prefix. The code's own comment says the level can only grow within an episode, so a cached best level is safe. The report array also has no maximum size, so add a cap.

### 2. Out-of-bounds read in the GUI's `jget_str()` (medium, latent)

**Cause:** in `epsp_gui.c`, if a `\uXXXX` escape is cut off by the end of the string, `p += 4` skips past the NUL terminator.

**Evidence:** ASan reproduces it with a truncated input like `{"name":"abc\u12`, and the fuzz harness found it independently.

**Reachability:** it could not be triggered from the shipped client, because the client sizes each JSON line exactly. It becomes real if the JSON source is ever swapped or corrupted.

**Fix:** stop parsing, or substitute `?`, unless all four hex digits are present.

### 3. Resync problem in the GUI's line accumulator (low, from reading the code)

**Cause:** in `on_json_input()`, when the 256 KB buffer overflows, it sets `accn = 0` and keeps appending the same chunk. The tail of the oversized line is then parsed as if it were a new line.

**Reachability:** it needs a single line over about 230 KB, so it only matters under a flood.

**Fix:** set a "discard until the next newline" flag instead of resetting the count.

## Noise

- The cppcheck "uninitialised `kept.port`" warning at `epsp_client.c:1165` is a false positive. The copy is zero-length when no candidates are kept.
- The four `-Wformat-truncation` warnings only cut strings that are already bounded.

## Next step

A patch for bug 1 (incremental evaluation) and bug 2 (bounds check), followed by a re-run of the benchmark and fuzzers against it.
