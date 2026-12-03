/*
 * uqdiff_win.c — Windows-validation differential harness (round 8).
 *
 * Runs the REAL production userquake evaluation of the fixed tree
 * (uq_best_level + uq_calc_area_confidences from epsp_client.c, the
 * O(n) rewrite of round 7) on scenario lines read from stdin, so a
 * driver can compare the results against a faithful port of the
 * Windows C# reference (epsp-peer-cs v0.35.11 Aggregator.cs).
 *
 * Modes:
 *   uqdiff_win dump-pos          -> prints the 138 area positions
 *                                   (code x y), the port of AreaPositions.cs
 *   uqdiff_win run  < scen.txt   -> one result line per scenario line
 *
 * Scenario line grammar (whitespace-separated fields):
 *   P <code>=<peers>,<code>=<peers>,...   area-peer table (may be partial)
 *   R <area>@<secs>,<area>@<secs>,...     report list, time-ordered
 * e.g.
 *   P 641=100,645=40,666=5 R 641@0.0,641@1.5,645@2.0,666@2.5
 *
 * Result line:
 *   L<level> A<code>:<count>:<conf>,...   (areas in first-appearance
 *   order; conf = -1 for areas outside the display set)
 *
 * Build (client pattern, no GTK):
 *   cc -O1 -g -std=gnu11 -D_GNU_SOURCE -I<fix-tree> \
 *      uqdiff_win.c <fix-tree>/epsp_util.c <fix-tree>/epsp_verify.c \
 *      -lpthread -lm -lssl -lcrypto -o /tmp/uqdiff_win
 */
#define main epsp_client_main
#include <epsp_client.c>
#undef main

#include <string.h>

/* dump the embedded area-position table (the AreaPositions.cs port) */
static void dump_positions(void)
{
    size_t na = sizeof k_area_pos / sizeof k_area_pos[0];
    for (size_t i = 0; i < na; i++)
        printf("%d %d %d\n", k_area_pos[i].code,
               (int)k_area_pos[i].x, (int)k_area_pos[i].y);
}

/* parse "a=1,b=2" pairs into the client's area-peer table */
static void parse_peers(client_t *cs, const char *s)
{
    cs->ap_n = 0;
    while (*s && cs->ap_n < (long)(sizeof cs->ap / sizeof cs->ap[0])) {
        char *end;
        long code = strtol(s, &end, 10);
        if (end == s || *end != '=') break;
        s = end + 1;
        long peers = strtol(s, &end, 10);
        if (end == s) break;
        cs->ap[cs->ap_n].code = (int)code;
        cs->ap[cs->ap_n].peers = (int)peers;
        cs->ap_n++;
        s = end;
        if (*s == ',') s++;
    }
}

int main(int argc, char **argv)
{
    if (argc >= 2 && !strcmp(argv[1], "dump-pos")) {
        dump_positions();
        return 0;
    }
    if (argc < 2 || strcmp(argv[1], "run")) {
        fprintf(stderr, "usage: %s dump-pos | run\n", argv[0]);
        return 2;
    }

    char line[65536];
    while (fgets(line, sizeof line, stdin)) {
        client_t *cs = calloc(1, sizeof *cs);   /* zeroed: mutexes usable */
        static uq_ent_t uq[30000];

        const char *p = strstr(line, "P ");
        if (!p) continue;
        parse_peers(cs, p + 2);

        const char *r = strstr(line, "R ");
        if (!r) { free(cs); continue; }
        size_t n = 0;
        r += 2;
        while (*r && n < 30000) {
            char *end;
            long area = strtol(r, &end, 10);
            if (end == r || *end != '@') break;
            r = end + 1;
            double ts = strtod(r, &end);
            if (end == r) break;
            r = end;
            memset(&uq[n], 0, sizeof uq[n]);
            uq[n].area = (int)area;
            uq[n].ts = ts;
            n++;
            if (*r == ',') r++;
        }

        int level = uq_best_level(uq, n, cs);
        uq_area_res_t res[UQ_RES_MAX];
        int nres = 0;
        uq_calc_area_confidences(uq, n, cs, res, &nres, UQ_RES_MAX);

        printf("L%d A", level);
        for (int i = 0; i < nres; i++)
            printf("%s%d:%d:%.6f", i ? "," : "",
                   res[i].code, res[i].count, res[i].conf);
        printf("\n");
        fflush(stdout);
        free(cs);
    }
    return 0;
}
