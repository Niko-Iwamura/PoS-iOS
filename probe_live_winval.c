/*
 * probe_live_winval.c — live-data Windows-parity validation of the
 * v1.1.9 backfill (round 8).
 *
 * Feeds REAL pages from api.p2pquake.net (the exact URL the production
 * backfill_fetch uses: codes=551,552,556,9611) through backfill_ingest
 * and asserts the Windows-parity properties on the ingested records:
 *
 *   R7-1  quake rows are strictly NEWEST-first (Windows ReadAndAddHistories
 *         order) and the counts match the API page contents
 *   R7-4  no backfilled EEW is flagged live (banner can never rise)
 *   R7-5  every parsed 9611 episode has a real first-area code (not -1)
 *         and only conf >= 0 areas (Windows Confidence >= 0 filter)
 *   R7-6  the LARGEST 551 in the window keeps every point (no 8 KB cut)
 *   R7-7  ScalePrompt rows: Depth/Magnitude blank; Destination rows:
 *         Scale = "3以上" (live-wire appearance)
 *
 * Inputs (argv, in order):
 *   page0..page4  the five mixed-code history pages (offset 0..400)
 *   uqpage        a codes=9611 history page
 *   expect        a line "MAXPTS <n>" and "MAXREC <epicenter>|<occurred>"
 *                 produced by the fetch script from the same pages
 *
 * Build (GUI pattern; run under Xvfb):
 *   cc -O1 -g -std=gnu11 -D_GNU_SOURCE $(pkg-config --cflags gtk+-3.0) \
 *      -I<fix-tree> probe_live_winval.c <fix-tree>/epsp_voice.c \
 *      <fix-tree>/epsp_util.c <fix-tree>/epsp_verify.c \
 *      $(pkg-config --libs gtk+-3.0) -L<sysroot-lib> -lpthread -lm -lssl -lcrypto
 */
#define main gui_main
#include "epsp_gui.c"
#undef main

static int g_fail;
#define CHECK(cond, name) do {                                   \
    if (cond) printf("  OK   %s\n", name);                       \
    else { printf("  FAIL %s\n", name); g_fail++; }              \
} while (0)

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc((size_t)n + 1);
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(buf); return NULL; }
    buf[n] = '\0';
    fclose(f);
    return buf;
}

/* "D日HH時MM分" — kept for reference; ordering is checked against the
 * API's own record order (the window can span a month boundary and the
 * Windows format carries no month).                                */
__attribute__((unused))
static int occurred_key(const char *s, int *day, int *hm)
{
    int d, h, m;
    if (sscanf(s, "%d日%d時%d分", &d, &h, &m) != 3) return -1;
    *day = d; *hm = h * 60 + m;
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 8) {
        printf("usage: %s page0..page4 uqpage expect\n", argv[0]);
        return 2;
    }
    bfill_job_t *job = calloc(1, sizeof *job);
    for (int i = 0; i < 5; i++) {
        job->pages[i] = slurp(argv[1 + i]);
        if (!job->pages[i]) { printf("cannot read %s\n", argv[1 + i]); return 2; }
    }
    char *uqpage = slurp(argv[6]);
    char *expect = slurp(argv[7]);
    int maxpts = 0;
    char maxrec_epi[128] = "", maxrec_occ[64] = "";
    {
        char *p = strstr(expect, "MAXPTS ");
        if (p) maxpts = atoi(p + 7);
        char *q = strstr(expect, "MAXREC ");
        if (q) sscanf(q + 7, "%127[^|]|%63s", maxrec_epi, maxrec_occ);
    }

    /* ---- count records per code in the raw pages (the oracle) ---- */
    int api551 = 0, api556 = 0, api9611 = 0, api552 = 0;
    for (int i = 0; i < 5; i++) {
        const char *p = job->pages[i];
        const char *os; size_t on;
        while ((p = json_next_object_range(p, &os, &on)) != NULL) {
            char *obj = malloc(on + 1);
            memcpy(obj, os, on); obj[on] = '\0';
            int code = 0;
            jget_int(obj, "code", &code);
            if (code == 551) api551++;
            else if (code == 552) api552++;
            else if (code == 556) api556++;
            else if (code == 9611) api9611++;
            free(obj);
        }
    }

    /* ---- expected 551 sequence straight from the API pages ----
     * (the window can span a month boundary and "d日HH時mm分" carries
     * no month, so ordering is verified against the API's own record
     * order — which is what Windows ReadAndAddHistories consumes)   */
    char exp_occ[220][40], exp_epi[220][128];
    int n_exp = 0;
    for (int i = 0; i < 5; i++) {
        const char *p = job->pages[i];
        const char *os; size_t on;
        while ((p = json_next_object_range(p, &os, &on)) != NULL &&
               n_exp < 220) {
            char *obj = malloc(on + 1);
            memcpy(obj, os, on); obj[on] = '\0';
            int code = 0;
            jget_int(obj, "code", &code);
            if (code == 551) {
                /* time "YYYY/MM/DD HH:MM:SS" -> "D日HH時MM分" */
                const char *tq = jfind(obj, "time");
                int Y, M, D, h, m;
                if (tq && *tq == '"' &&
                    sscanf(tq + 1, "%d/%d/%d %d:%d", &Y, &M, &D, &h, &m) == 5)
                    snprintf(exp_occ[n_exp], 40, "%d日%02d時%02d分", D, h, m);
                jget_str(obj, "name", exp_epi[n_exp], 128);
                n_exp++;
            }
            free(obj);
        }
    }

    /* ---- run the production backfill on the real pages ---- */
    int ok_pages = backfill_ingest(job);
    CHECK(ok_pages == 5, "all five real pages ingested");

    /* R7-1: the ingested rows are exactly the API's newest-first order */
    int seq_ok = 1;
    int cmp_n = st.nquakes;
    if (n_exp < cmp_n) cmp_n = n_exp;
    for (int i = 0; i < cmp_n; i++)
        if (strcmp(st.quakes[i].occurred, exp_occ[i]) ||
            strcmp(st.quakes[i].epicenter, exp_epi[i])) { seq_ok = 0; break; }
    CHECK(seq_ok && n_exp == st.nquakes,
          "R7-1: quake rows == the API's newest-first order (Windows order)");
    CHECK(st.nquakes == (api551 < 100 ? api551 : 100),
          "R7-1: ingested quake count == API 551 count (cap 100)");

    /* R7-4: no backfilled EEW is live */
    int live_eew = 0;
    for (int i = 0; i < st.neews; i++)
        if (st.eews[i].live) live_eew++;
    CHECK(st.neews == (api556 < 100 ? api556 : 100) && live_eew == 0,
          "R7-4: EEW rows ingested, none flagged live (banner stays down)");

    /* R7-7: display normalisations on real rows */
    int nsp = 0, sp_blank = 0, ndest = 0, dest_3 = 0;
    for (int i = 0; i < st.nquakes; i++) {
        quake_rec_t *q = &st.quakes[i];
        if (!strcmp(q->kind, "1")) {
            nsp++;
            if (!q->depth[0] && !q->mag[0]) sp_blank++;
        } else if (!strcmp(q->kind, "2")) {
            ndest++;
            if (!strcmp(q->scale, "3以上")) dest_3++;
        }
    }
    CHECK(nsp == 0 || sp_blank == nsp,
          "R7-7: all ScalePrompt rows have blank Depth/Magnitude");
    CHECK(ndest == 0 || dest_3 == ndest,
          "R7-7: all Destination rows show scale 3以上");

    /* R7-6: the largest 551 keeps every point */
    if (maxpts > 0) {
        int found = -1;
        for (int i = 0; i < st.nquakes; i++)
            if (!strcmp(st.quakes[i].epicenter, maxrec_epi) &&
                !strcmp(st.quakes[i].occurred, maxrec_occ)) { found = i; break; }
        CHECK(found >= 0, "R7-6: the largest 551 record is present");
        if (found >= 0)
            CHECK(st.quakes[found].nareas == maxpts,
                  "R7-6: largest record keeps ALL points (no 8 KB cut)");
    }

    /* ---- the dedicated 9611 page ---- */
    if (uqpage) {
        bfill_job_t *uj = calloc(1, sizeof *uj);
        uj->pages[0] = uqpage;
        backfill_ingest(uj);
        int eps_before = st.neps;
        (void)eps_before;
    }
    int bad_first = 0, neg_conf = 0;
    for (int i = 0; i < st.neps; i++) {
        uq_ep_t *ep = &st.eps[i];
        if (ep->nareas > 0 && ep->areas[0].code <= 0) bad_first++;
        for (int k = 0; k < ep->nareas; k++)
            if (ep->areas[k].conf < 0) neg_conf++;
    }
    CHECK(st.neps > 0, "R7-5: 9611 episodes ingested from the live page");
    CHECK(bad_first == 0, "R7-5: first area code parsed (not -1)");
    CHECK(neg_conf == 0, "R7-5: only conf >= 0 areas kept (Windows filter)");

    printf("%s (%d checks failed)\n", g_fail ? "LIVE-VALIDATION FAILED"
                                             : "LIVE-VALIDATION OK", g_fail);
    return g_fail ? 1 : 0;
}
