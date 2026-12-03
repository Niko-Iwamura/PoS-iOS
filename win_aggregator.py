#!/usr/bin/env python3
"""
win_aggregator.py — faithful port of the Windows C# userquake evaluation
(epsp-peer-cs v0.35.11, Client/App/Userquake/Aggregator.cs) + differential
driver against the GTK C implementation (uqdiff_win.c harness).

Every method maps 1:1 to the C# original:
  evaluate()            <- Aggregator.Evaluate()
  calc_confidence()     <- Aggregator.CalcConfidence()
  calc_max_area_rate()  <- CalcMaxAreaRate()
  calc_max_region_rate()<- CalcMaxRegionRate()
  calc_area_confidences() <- CalcAreaConfidences()

Known C# edge behaviours reproduced deliberately:
  * C# throws KeyNotFoundException in CalcAreaConfidences when an area
    with >= 3 reports is absent from areaPeers (direct indexer at
    Aggregator.cs:236).  We raise CsKeyError to flag that scenario.
  * areas promoted to the display set but absent from areaPeers keep
    the placeholder Confidence = 0 (Aggregator.cs:201/219/239).
  * the count-based promotion rule reads FULL-list counts inside the
    per-prefix loop (Aggregator.cs:224) — a quirk, kept as-is.
"""
import random
import subprocess
import sys

INF = float("inf")


class CsKeyError(Exception):
    """C# would throw KeyNotFoundException here."""


def fmt_code(code):
    return "%03d" % code


class Aggregator:
    def __init__(self, positions):
        # positions: {code:int -> (x, y)}  (AreaPositions.Items)
        self.pos = positions

    # ---------------- Aggregator.Evaluate ----------------
    def evaluate(self, userquakes, area_peers):
        confidence_value = [0, 0.97015, 0.96774, 0.97024, 0.98052]
        n = len(userquakes)
        best = max(self.calc_confidence(userquakes[:c], area_peers)
                   for c in range(1, max(n, 1) + 1))
        confidence = confidence_value[best]
        area_confidences = self.calc_area_confidences(userquakes, area_peers)
        return best, confidence, area_confidences

    # ---------------- Aggregator.CalcConfidence ----------------
    def calc_confidence(self, userquakes, area_peers):
        n = len(userquakes)
        if n < 3:
            return 0
        span = userquakes[-1][1] - userquakes[0][1]
        speed = n / span if span > 0 else INF
        total_peers = sum(area_peers.values())
        rate = n / total_peers if total_peers > 0 else INF
        area_rate = self.calc_max_area_rate(userquakes, area_peers)
        region_rate = self.calc_max_region_rate(userquakes)

        pairs = [(1.4, 4), (1.2, 3), (1.0, 2), (0.875, 1)]
        for factor, confidence in pairs:
            if speed >= 0.25 * factor and area_rate >= 0.05 * factor:
                return confidence
            if speed >= 0.15 * factor and area_rate >= 0.30 * factor:
                return confidence
            if rate >= 0.01 * factor and area_rate >= 0.035 * factor:
                return confidence
            if (rate >= 0.006 * factor and area_rate >= 0.04 * factor
                    and region_rate >= min(1.0 * factor, 1.0)):
                return confidence
            if (speed >= 0.18 * factor and area_rate >= 0.04 * factor
                    and region_rate >= min(1.0 * factor, 1.0)):
                return confidence
        return 0

    def calc_max_area_rate(self, userquakes, area_peers):
        by_area = {}
        for area, _ in userquakes:
            by_area[area] = by_area.get(area, 0) + 1
        best = None
        for area, cnt in by_area.items():
            if area // 100 == 9 or area not in area_peers:
                v = 0
            else:
                v = cnt / area_peers[area]
            best = v if best is None or v > best else best
        return best if best is not None else 0

    def calc_max_region_rate(self, userquakes):
        by_region = {}
        for area, _ in userquakes:
            by_region[area // 100] = by_region.get(area // 100, 0) + 1
        best = None
        n = len(userquakes)
        for region, cnt in by_region.items():
            v = 0 if region == 9 else cnt / n
            best = v if best is None or v > best else best
        return best if best is not None else 0

    # ---------------- Aggregator.CalcAreaConfidences ----------------
    def calc_area_confidences(self, userquakes, area_peers):
        result = {}          # area -> (count, confidence); order preserved
        n = len(userquakes)
        if n < 3:
            return result

        # first two reports are always display candidates
        for area, _ in userquakes[:2]:
            result[area] = (0, 0.0)      # placeholder: Confidence = 0

        # display judgement, per prefix length 3..n
        for i in range(3, n + 1):
            prefix = userquakes[:i]
            xs = [self.pos[a][0] for a in result]
            ys = [self.pos[a][1] for a in result]

            # proximity rule for the prefix's LAST report
            last_area = prefix[-1][0]
            if last_area in self.pos:
                px, py = self.pos[last_area]
                if (min(xs) - 35 <= px <= max(xs) + 35
                        and min(ys) - 45 <= py <= max(ys) + 45):
                    result[last_area] = (0, 0.0)

            # count rule over the FULL list (C# quirk)
            by_area = {}
            for area, _ in userquakes:
                by_area[area] = by_area.get(area, 0) + 1
            for area, cnt in by_area.items():
                if area not in self.pos:
                    continue
                if area in result:
                    continue
                # C# direct indexer: throws when absent from areaPeers
                if area not in area_peers:
                    raise CsKeyError(
                        "area %d with %d reports absent from areaPeers "
                        "(Aggregator.cs:236 would throw)" % (area, cnt))
                if ((cnt >= 3 and cnt / area_peers[area] >= 0.5)
                        or (cnt >= 5 and cnt / area_peers[area] >= 0.1)):
                    result[area] = (0, 0.0)

        # confidence values (full-list aggregates, per C#)
        by_area, by_pref, by_region = {}, {}, {}
        for area, _ in userquakes:
            by_area[area] = by_area.get(area, 0) + 1
            by_pref[area // 10] = by_pref.get(area // 10, 0) + 1
            by_region[area // 100] = by_region.get(area // 100, 0) + 1
        peer_by_pref, peer_by_region = {}, {}
        for area, peers in area_peers.items():
            peer_by_pref[area // 10] = peer_by_pref.get(area // 10, 0) + peers
            peer_by_region[area // 100] = (
                peer_by_region.get(area // 100, 0) + peers)
        total_peers = sum(area_peers.values())

        for area, cnt in by_area.items():
            if area not in area_peers:
                continue
            if area not in result:
                continue
            c = cnt / area_peers[area] * 100.0
            share = cnt / total_peers
            if share < 0.01:
                c *= share * 100.0
            else:
                c *= 1.2
            c *= by_pref[area // 10] / peer_by_pref[area // 10] * 5.0 + 1.0
            c *= by_region[area // 100] / peer_by_region[area // 100] * 5.0 + 1.0
            c = max(0.0, min(c, 100.0))
            result[area] = (cnt, c / 100.0)

        # areas outside the display set -> confidence -1
        for area, cnt in by_area.items():
            if area not in result:
                result[area] = (cnt, -1.0)
        return result


# ----------------------------------------------------------------- driver
def load_positions(text):
    pos = {}
    for line in text.splitlines():
        parts = line.split()
        if len(parts) == 3:
            pos[int(parts[0])] = (int(parts[1]), int(parts[2]))
    return pos


def gen_scenario(rng, positions):
    """Random scenario mirroring real episodes.

    Areas: mapped (in AreaPositions); the peer table covers a random
    subset (areas with >= 1 peers — the 561 wire never lists 0-peer
    areas).  Reports may come from uncovered areas too (0-peer area:
    the stale-table case).
    """
    codes = sorted(positions)
    k = rng.randint(3, 40)
    covered = rng.sample(codes, rng.randint(3, len(codes)))
    peers = {a: rng.randint(1, 400) for a in covered}

    n_reports = rng.choice([rng.randint(1, 5), rng.randint(5, 40),
                            rng.randint(40, 150)])
    t, reports = 0.0, []
    for _ in range(n_reports):
        # 85 % from covered areas, 15 % from uncovered (0-peer) areas
        uncovered = [c for c in codes if c not in peers]
        if rng.random() < 0.85 or not uncovered:
            area = rng.choice(covered)
        else:
            area = rng.choice(uncovered)
        # keep the per-area report count below 3 for uncovered areas in
        # most scenarios so the C# crash path stays the exception, not
        # the rule (it is reported separately)
        if area not in peers:
            same = sum(1 for a, _ in reports if a == area)
            if same >= 2 and rng.random() < 0.8:
                area = rng.choice(covered)
        reports.append((area, t))
        t += rng.choice([0.0, 0.5, 1.0, 2.0, 3.5, 5.0])
    return peers, reports


def main():
    harness = sys.argv[1] if len(sys.argv) > 1 else "/tmp/uqdiff_win"
    n_scen = int(sys.argv[2]) if len(sys.argv) > 2 else 2000

    pos_text = subprocess.run([harness, "dump-pos"],
                              capture_output=True, text=True, check=True).stdout
    positions = load_positions(pos_text)
    assert len(positions) == 138, len(positions)
    agg = Aggregator(positions)

    rng = random.Random(20261203)
    lines, expected = [], []
    n_cs_throw = 0
    while len(lines) < n_scen:
        peers, reports = gen_scenario(rng, positions)
        try:
            level, _, areas = agg.evaluate(reports, peers)
        except CsKeyError:
            # C# crashes on this scenario: keep it to prove the C side
            # survives it, but it cannot be part of the value comparison
            n_cs_throw += 1
            lines.append("P %s R %s" % (
                ",".join("%d=%d" % kv for kv in sorted(peers.items())),
                ",".join("%d@%.1f" % r for r in reports)))
            expected.append(None)
            continue
        lines.append("P %s R %s" % (
            ",".join("%d=%d" % kv for kv in sorted(peers.items())),
            ",".join("%d@%.1f" % r for r in reports)))
        expected.append((level, areas))

    out = subprocess.run([harness, "run"], input="\n".join(lines) + "\n",
                         capture_output=True, text=True, check=True).stdout
    got_lines = out.strip().splitlines()
    assert len(got_lines) == len(lines), (len(got_lines), len(lines))

    exact = 0
    placeholder_only = 0          # documented divergence: a SHOWN area that
                                  # is absent from the peer table keeps the
                                  # C# placeholder (Count=0, Confidence=0);
                                  # the C keeps the real count and conf -1
    mismatch = []
    crash_scenarios_ok = 0
    for i, (line, exp, got) in enumerate(zip(lines, expected, got_lines)):
        if exp is None:
            # C# would throw; the C harness must still produce a result
            if got.startswith("L"):
                crash_scenarios_ok += 1
            else:
                mismatch.append((i, "C harness produced no result", line))
            continue
        level, areas = exp
        scen_peers = dict_from_line(line)
        gl = int(got[1:got.index(" ")])
        ga = {}
        for item in got[got.index("A") + 1:].split(","):
            if not item:
                continue
            code, cnt, conf = item.split(":")
            ga[int(code)] = (int(cnt), float(conf))
        if gl != level:
            mismatch.append((i, "level %d vs %d" % (gl, level), line))
            continue
        if set(ga) != set(areas):
            mismatch.append((i, "area sets differ: %s vs %s"
                             % (sorted(ga), sorted(areas)), line))
            continue
        ok, ph = True, False
        for a, (cnt, conf) in areas.items():
            gcnt, gconf = ga[a]
            if gcnt != cnt or abs(gconf - conf) > 1e-6:
                # the one documented divergence: C# placeholder
                # (0, 0.0) for a shown 0-peer area vs C (real count, -1)
                if (a not in scen_peers and conf == 0.0 and cnt == 0
                        and gconf == -1.0):
                    ph = True
                    continue
                mismatch.append((i, "area %d: C (count=%d conf=%.6f) vs "
                                 "C# (count=%d conf=%.6f)"
                                 % (a, gcnt, gconf, cnt, conf), line))
                ok = False
                break
        if not ok:
            continue
        if ph:
            placeholder_only += 1
        else:
            exact += 1

    print("scenarios:            %d" % len(lines))
    print("  exact matches:      %d" % exact)
    print("  placeholder-only:   %d  (C# keeps conf 0 for shown 0-peer"
          " areas; C keeps -1 — documented)" % placeholder_only)
    print("  C# would throw:     %d  (C survived all: %s)"
          % (n_cs_throw, crash_scenarios_ok == n_cs_throw))
    print("  real mismatches:    %d" % len(mismatch))
    for m in mismatch[:10]:
        print("    #%d %s\n      %s" % m)
    return 0 if not mismatch else 1


def dict_from_line(line):
    """peer table of a scenario line -> {code: peers}"""
    out = {}
    for pair in line[2:line.index(" R ")].split(","):
        if "=" in pair:
            k, v = pair.split("=")
            out[int(k)] = int(v)
    return out


if __name__ == "__main__":
    sys.exit(main())
