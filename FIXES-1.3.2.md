# FIXES 1.3.2 (round 26 — v1.3.1 persona-report fixes)

**Date:** 2026-12-08
**Scope:** the user's `BUGREPORT-1.3.1-persona-255yo.md` (the `v131 test`
upload, commit `295511e`) — a "255-year-old, English-reading, no computer
knowledge" persona test of v1.3.1.  The report lists P-01..P-07 plus two
"still open" items.  Per the release instruction, **only code bugs** are
fixed here; English-language wording issues are recorded but not changed.
Source of truth for every decision: the WPF client (`work/epspcs`,
`WpfClient`) and the v0.35.13 binary.

## Item classification

| Item | Kind | Decision |
| --- | --- | --- |
| P-01 English mode half translated | English-language | **Not changed** (out of scope); the JA/EN area and grade tables already exist, the raw packet text is a translation gap, not a code defect |
| P-02 list wording jargon; tsunami flag absent from list | English wording + Windows parity | **Not changed** — the Windows list item is time + destination only and carries no tsunami flag either (`Information.xaml:20-40`) |
| P-03 "Felt it!" sends with no confirmation | Code (missing Windows feedback) | **Fixed — BUG-131-01**: the Windows post-send message is now shown; no pre-send confirmation is added because Windows has none |
| P-04 "No connection" tab vs "Port: open / 3 peers" | Windows parity | **Not changed** — the reference client shows exactly the same pair (proof below) |
| P-05 real-network history wording | English-language | **Not changed** |
| P-06 Settings opens on the Startup tab | Windows parity | **Not changed** — `Setting.xaml` opens on 起動 (Boot) too |
| P-07 garbled data shown as-is in the list | Code (Windows drops malformed summaries) | **Fixed — BUG-131-02**: a 551 summary that is not exactly 11 fields with numeric tsunami/kind never becomes a row |
| Still open: backfill contacts api.p2pquake.net | Documented parity | **Not changed** (`P2PQ_NO_BACKFILL=1` opt-out; Windows `ReadHistories` uses the same URL) |
| Still open: window 1180x720 / compact text | Parity / cosmetic | **Not changed** (Windows default is 800x480) |

## BUG-131-01: the report is sent — tell the user, like Windows

**Reported (P-03).** The Felt-it! button is the boldest, always-visible
control; one click sends a real user report to the network and the app
shows no confirmation or feedback.  A confused user can broadcast a false
report without knowing it.

**Windows behaviour (code proof).**  The reference client has **no
pre-send confirmation**: `MainWindow.xaml.cs:85-88` is

```csharp
private void ShakeButton_Click(object sender, RoutedEventArgs e)
{
    SendUserquake();
}
```

and `SendUserquake()` (`MainWindow.xaml.cs:40-44`) raises `OnUserquake`
directly.  What Windows does have is **feedback after the send**:
`Program.cs:582-586`

```csharp
private static void Window_OnUserquake(object sender, EventArgs e)
{
    client.SendUserquake();
    MessageBox.Show("地震感知情報を発信しました。", "P2P地震情報",
        MessageBoxButton.OK, MessageBoxImage.Information);
}
```

**Root cause.**  Our `on_yureta()` wrote the equivalent sentence
「感知情報を発信しました (%s)」 only to the in-app event log
(`epsp_gui.c` `LOG_JA_EN`).  A first-time user who never opens the log
pane sees nothing at all after clicking.

**Fix.**  After the successful write to the client pipe, `on_yureta()`
now shows the same modal message as Windows:

```c
GtkWidget *sent = gtk_message_dialog_new(GTK_WINDOW(ui.win),
    GTK_DIALOG_DESTROY_WITH_PARENT, GTK_MESSAGE_INFO,
    GTK_BUTTONS_OK, "%s",
    L("地震感知情報を発信しました。",
      "Your earthquake report has been sent."));
gtk_dialog_run(GTK_DIALOG(sent));
gtk_widget_destroy(sent);
dialog_run_unwind();   /* FINDING-131-09 */
```

The tray-menu path (`on_tray_shake`) calls the same handler, so both
entry points give the same feedback.  **A pre-send confirmation is
deliberately NOT added**: the Windows client has none, and the user asked
for Windows behaviour.  The button stays greyed out with an explaining
tooltip when a report cannot actually be sent (`uq_report_ready()`),
unchanged from v1.2.11 (BUG-129-01).

## BUG-131-02: malformed 551 summaries never become history rows

**Reported (P-07).**  The fake-network run showed rows such as
`?  ?  M?`, `12時34分頃 ? ? M?` and mojibake like
`?≠ヤ??㊧炎旧克署葬灯楓利…`.  They are marked ✗ / 「–」, but to a lay
user the program looks broken.

**Windows behaviour (code proof).**  `PeerManager.RaiseEarthquakeEvent`
accepts a 551 only when the summary has **exactly 11 comma-separated
fields** and fields 2 (tsunami) / 3 (kind) are numeric:

```csharp
string[] abstracts = packet.Data[2].Split(',');
if (abstracts.Length != 11)
{
    return;                                   // no event, no row
}
e.TsunamiType = (DomesticTsunamiType)int.Parse(abstracts[2]);
e.InformationType = (QuakeInformationType)int.Parse(abstracts[3]);
```

(`Client/Peer/Manager/PeerManager.cs:180-189`.)  A truncated or
non-numeric summary therefore never reaches `OnEarthquake`, and
`MediatorContext.cs:129` additionally suppresses every event whose
signature is invalid when verification is on:

```csharp
peerContext.OnEarthquake += (s, e) => { if (!Verification || e.IsValid) { OnEarthquake(s, e); } };
```

**Root cause.**  Our `on_earthquake()` accepted *any* number of summary
fields (`nf`), substituted `"?"` for missing ones and emitted the event
to the GUI unconditionally.  The three-field 「12時34分頃,3,0」 packet
and the empty-body packet became rows.

**Fix.**  New `quake_summary_valid()` in `epsp_client.c`:

```c
static bool quake_summary_valid(const slice_t *f, int nf)
{
    return nf == 11 && slice_is_digits(f[2]) && slice_is_digits(f[3]);
}
```

`on_earthquake()` applies it immediately after `split_bytes()`, before
the first allocation and before `emit_jsonf()`.  A failing packet is
logged (`551 ignored: malformed summary (N fields)`) and dropped — no
console quake block, no JSON event, no history row.

**What is intentionally kept.**  A *structurally valid* packet whose
signature fails is still shown with the red ✗ badge and the
`SIGNATURE FAILED — DO NOT BELIEVE THIS` banner.  This is a deliberate
security divergence from Windows (which suppresses it when verification
is on): the persona report lists the red `SIGNATURE FAILED` banner
under "Good", and it
is the only way a user can see that a forged packet arrived.  Windows
displays a validly-signed 11-field packet verbatim even when its text is
mojibake (it decodes the CP932 bytes as-is), so the remaining mojibake
rows in the report's signed test packets are Windows behaviour, not a
defect; the unreadable *truncated* rows are gone.

## P-04: "No connection" with "Port: open / 3 peers" — Windows parity

**Reported.**  The tab says "No connection" while the top-right says
"Port: open  3 peers"; "3 peers" is the network size, not connections.

**Windows behaviour (code proof).**  The status tab uses
`ChoiceByState`, which returns 「接続なし」 when the state is
ConnectedState but `client.Connections == 0`
(`Program.cs:700-708`).  The port label is set to 開放/未開放 whenever
the state is ConnectedState (`Program.cs:669-673`), and the peer label
is the last areapeers total (`Program.cs:596-601`):

```csharp
var portStatus = "-";
if (client.ReadonlyState.GetType().Name == "ConnectedState")
{
    portStatus = client.IsPortOpened ? "開放" : "未開放";
}
...
viewModel.NumberOfPeersLabel = $"{client.PeerCount} ピア";
```

So the exact pair 「接続なし」 + 「ポート: 開放」 + 「N ピア」 is what
the reference client shows after every peer drops.  Our v1.3.1 top bar
already mirrors these three sources (`epsp_gui.c`
`update_status_widgets()`); no change is made.

## P-06: Settings opens on the Startup tab — Windows parity

`Setting.xaml:29-34` marks the 起動 (Boot) item `IsSelected="True"`,
and its panel (`Setting.xaml:56-65`) holds the same three toggles: start
at login, start minimized, auto-update.  Our dialog opens on the same
tab with the same three rows; only the auto-update toggle is greyed
because the Linux build has no updater.  Not a code defect.

## Test gates added

- `tests/unit_round26_client.c` — R26-A: the 551 gate accepts the
  official 11-field layouts (including 震度速報 with empty
  epicenter/magnitude) and rejects 3-field, empty, 12-field,
  non-numeric-tsunami, non-numeric-kind, empty-tsunami and empty-kind
  summaries; R26-B: the `slice_is_digits` primitives.  ASan+UBSan clean.
- `tests/unit_round26_gui.c` — R26-C: with the exact
  `uq_report_ready()` preconditions set, `on_yureta()` writes the report
  byte to the client pipe AND shows the modal post-send message; a
  timer answers the dialog so the test can assert both facts.
- `tests/round26_regress.sh` — builds and runs both units under
  ASan+UBSan (the GUI one on Xvfb), plus source gates S1 (the 551 gate
  precedes the first allocation and the JSON emit in `on_earthquake`),
  S2 (the Windows post-send message is a modal dialog after the write in
  `on_yureta`), S3 (no pre-send confirmation was added).  Wired into
  `tests/run_tests.sh`.
