/*
 * probe_round9_shot.c — visual check of the round-9 GUI additions.
 *
 * Builds the real window, injects synthetic events (quake, multi-
 * category tsunami, EEW, userquake eval), selects the tsunami row to
 * render the new category-grouped panel, then saves PNGs of the main
 * window and of the reworked 通知設定 settings matrix.
 *
 * Run under Xvfb; build like tests/unit_round9_gui.c.
 */
#define main gui_main
#include "/home/z/my-project/work/fix-r7/epsp_gui.c"
#undef main

/* silent stubs (no audio, no desktop notifications in the sandbox) */
void voice_init(void) {}
void voice_chime_quake(const char *k, const char *s) { (void)k; (void)s; }
void voice_chime_userquake(void) {}
void voice_chime_tsunami(void) {}
void voice_chime_eew(bool t) { (void)t; }
void voice_speak_english(const char *t) { (void)t; }
void voice_guidance_eew(int h, const int *c, int n, bool a, bool b,
                        bool c2, bool d)
{ (void)h; (void)c; (void)n; (void)a; (void)b; (void)c2; (void)d; }
void notify_send(const char *s, const char *b) { (void)s; (void)b; }
bool notify_available(void) { return false; }

static void save_shot(GtkWidget *w, const char *path)
{
    while (gtk_events_pending()) gtk_main_iteration();
    GdkWindow *win = gtk_widget_get_window(w);
    if (!win) { fprintf(stderr, "no window for %s\n", path); return; }
    int wd = gdk_window_get_width(win), ht = gdk_window_get_height(win);
    GdkPixbuf *pb = gdk_pixbuf_get_from_window(win, 0, 0, wd, ht);
    if (!pb) { fprintf(stderr, "pixbuf failed for %s\n", path); return; }
    gdk_pixbuf_save(pb, path, "png", NULL, NULL);
    g_object_unref(pb);
    printf("saved %s (%dx%d)\n", path, wd, ht);
}

int main(int argc, char **argv)
{
    gtk_init(&argc, &argv);
    conf_path_init();
    load_config();
    load_area_table();
    map_load();
    build_ui();
    apply_language();
    update_status_widgets();
    gtk_widget_show_all(ui.win);      /* the real main does this */

    /* a qualifying quake (Activator: view switches, gate passes) */
    dispatch_line(
        "{\"type\":\"earthquake\",\"occurred\":\"3日05時23分頃\","
        "\"scale\":\"4\",\"epicenter\":\"東京湾\",\"magnitude\":\"4.5\","
        "\"depth\":\"ごく浅い\",\"tsunami\":\"0\",\"kind\":\"4\","
        "\"sig_ok\":true,\"lat\":35.7,\"lon\":139.7,"
        "\"areas\":[{\"name\":\"東京２３区\",\"scale\":\"4\"}],"
        "\"detail\":\"-東京都,+4,*東京２３区\"}");

    /* multi-category tsunami (Windows RegionList) */
    dispatch_line(
        "{\"type\":\"tsunami\",\"category\":\"大津波警報\","
        "\"regions\":[\"沿岸A\",\"沿岸B\",\"沿岸C\",\"沿岸D\"],"
        "\"major\":true,\"sig_ok\":true,"
        "\"regions2\":[{\"name\":\"釧路沖\",\"cat\":2,\"imm\":true},"
        "{\"name\":\"根室沖\",\"cat\":2,\"imm\":false},"
        "{\"name\":\"八戸沖\",\"cat\":1,\"imm\":false},"
        "{\"name\":\"銚子沖\",\"cat\":1,\"imm\":false},"
        "{\"name\":\"東京湾内湾\",\"cat\":0,\"imm\":false}]}");

    /* EEW + a userquake evaluation */
    dispatch_line(
        "{\"type\":\"eew\",\"hypocenter\":\"千葉\",\"hyp_code\":763,"
        "\"regions\":[\"千葉\",\"東京\"],\"codes\":[174,175],"
        "\"cancelled\":false,\"test\":false,\"follow_up\":false,"
        "\"sig_ok\":true}");
    dispatch_line(
        "{\"type\":\"userquake_eval\",\"new\":true,\"level\":3,"
        "\"confidence\":0.9,\"count\":3,\"rate\":0.0,"
        "\"started\":\"12/03 10:00:00\",\"updated\":\"12/03 10:00:20\","
        "\"areas\":[{\"code\":250,\"count\":2,\"conf\":0.85},"
        "{\"code\":241,\"count\":1,\"conf\":0.5}]}");

    /* show the tsunami panel (the new grouped rendering) */
    select_hist(SEL_TSU);
    update_right_panel();
    fprintf(stderr, "DEBUG: sel_type=%d sel_idx=%d ntsus=%d nareas=%d "
            "neews=%d neps=%d nquakes=%d\n",
            st.sel_type, st.sel_idx, st.ntsus,
            st.ntsus ? st.tsus[0].nareas : -1,
            st.neews, st.neps, st.nquakes);
    GList *kids = gtk_container_get_children(GTK_CONTAINER(ui.hist_list));
    int nrows = g_list_length(kids);
    g_list_free(kids);
    fprintf(stderr, "DEBUG: history rows=%d\n", nrows);
    {
        GList *ch = gtk_container_get_children(GTK_CONTAINER(ui.right_body));
        fprintf(stderr, "DEBUG: right_body children=%d\n", g_list_length(ch));
        int i = 0;
        for (GList *l = ch; l && i < 25; l = l->next, i++) {
            if (GTK_IS_LABEL(l->data))
                fprintf(stderr, "  label[%d]: %s\n", i,
                        gtk_label_get_text(GTK_LABEL(l->data)));
        }
        g_list_free(ch);
    }
    while (gtk_events_pending()) gtk_main_iteration();
    {
        GtkAllocation a;
        gtk_widget_get_allocation(ui.right_body, &a);
        fprintf(stderr, "DEBUG: right_body alloc x=%d y=%d w=%d h=%d\n",
                a.x, a.y, a.width, a.height);
        gtk_widget_get_allocation(ui.rightpanel, &a);
        fprintf(stderr, "DEBUG: rightpanel alloc x=%d y=%d w=%d h=%d\n",
                a.x, a.y, a.width, a.height);
        gint wx, wy;
        gdk_window_get_origin(gtk_widget_get_window(ui.win), &wx, &wy);
        fprintf(stderr, "DEBUG: win origin %d,%d\n", wx, wy);
    }
    save_shot(ui.win, "/tmp/r9_main.png");

    /* the reworked settings matrix — tab 4 (表示・通知) active */
    gtk_notebook_set_current_page(GTK_NOTEBOOK(ui.nb_settings), 3);
    gtk_widget_show_all(ui.dlg_settings);
    gtk_window_present(GTK_WINDOW(ui.dlg_settings));
    while (gtk_events_pending()) gtk_main_iteration();
    {
        int nchk = 0, non = 0;
        for (int t = 0; t < NT_NTYPES; t++)
            for (int r = 0; r < 4; r++)
                if (ui.chk_ntf[t][r]) {
                    nchk++;
                    if (gtk_toggle_button_get_active(
                            GTK_TOGGLE_BUTTON(ui.chk_ntf[t][r]))) non++;
                }
        fprintf(stderr, "DEBUG: matrix checks=%d active=%d voice=%d\n",
                nchk, non, gtk_toggle_button_get_active(
                            GTK_TOGGLE_BUTTON(ui.chk_voice)) ? 1 : 0);
        for (int t = 0; t < NT_NTYPES; t++)
            fprintf(stderr, "  col[%d] header='%s'\n", t,
                    gtk_label_get_text(GTK_LABEL(ui.lb_ntf_col[t])));
        for (int r = 0; r < 4; r++)
            fprintf(stderr, "  row[%d] label='%s'\n", r,
                    gtk_label_get_text(GTK_LABEL(ui.lb_ntf_row[r])));
    }
    while (gtk_events_pending()) gtk_main_iteration();
    save_shot(ui.dlg_settings, "/tmp/r9_settings.png");

    return 0;
}
/* extra diagnostics appended via a second main is impossible; keep empty */
