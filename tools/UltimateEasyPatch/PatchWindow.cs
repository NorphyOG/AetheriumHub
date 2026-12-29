#nullable enable
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace EasyPatch;

public sealed class PatchWindow : Form
{
    static readonly Color Ink = Color.FromArgb(12, 21, 31);
    static readonly Color Surface = Color.FromArgb(21, 35, 49);
    static readonly Color Raised = Color.FromArgb(32, 52, 70);
    static readonly Color Snow = Color.FromArgb(235, 244, 250);
    static readonly Color Silver = Color.FromArgb(171, 195, 211);
    static readonly Color Ice = Color.FromArgb(162, 222, 248);
    static readonly string[] Levels = { "Alle", "Blocker", "Patch", "Hinweis", "Info" };
    static Color Tone(string c) => c switch {
        "Blocker" => Color.FromArgb(255, 171, 153), "Patch" => Ice,
        "Hinweis" => Color.FromArgb(243, 206, 145), _ => Silver
    };

    readonly Button folder = Key("MO2-Ordner"), inspect = Key("Profil prüfen", true);
    readonly Button patch = Key("Patch prüfen"), restore = Key("Wiederherstellen");
    readonly Button export = Key("Bericht speichern"), launch = Key("SKSE starten");
    readonly Button rescue = Key("Testplan");
    readonly Button updates = Key("Updates"), nextGen = Key("Next Gen"), library = Key("Zurücksetzen");
    readonly Label count = Line(), searchLabel=Line();
    readonly Button[] tabs = Levels.Select(l => Key(l)).ToArray();
    readonly Button nexus = Key("Nexus prüfen"), nexusLink = Key("Nexus öffnen");
    readonly Label status = Line(), detailTitle = Line(), blank = Line();
    readonly TextBox location = new() {
        PlaceholderText = "Pfad zum MO2-Ordner", AccessibleName = "MO2-Ordner",
        ForeColor = Snow, BackColor = Surface, BorderStyle = BorderStyle.FixedSingle
    };
    readonly Panel searchArea = new() { BackColor = Surface }, pane = new() { BackColor = Surface };
    readonly TextBox search = new() {
        PlaceholderText = "Mod, Master oder Hinweis suchen", AccessibleName = "Suche",
        ForeColor = Snow, BackColor = Surface, BorderStyle = BorderStyle.None
    };
    readonly ListBox results = new() {
        DrawMode = DrawMode.OwnerDrawFixed, IntegralHeight = false, BorderStyle = BorderStyle.None,
        AccessibleName = "Prüfergebnisse", BackColor = Surface, ForeColor = Snow, DisplayMember = "Subject"
    };
    readonly RichTextBox details = new() {
        DetectUrls = false, BorderStyle = BorderStyle.None, ReadOnly = true, BackColor = Surface,
        ForeColor = Snow, AccessibleName = "Details und Empfehlung", ScrollBars = RichTextBoxScrollBars.Vertical
    };
    readonly ProgressBar progress = new() { Style = ProgressBarStyle.Marquee, Visible = false, MarqueeAnimationSpeed = 28 };
    readonly Font large = new("Segoe UI", 24, FontStyle.Bold);
    readonly Font medium = new("Segoe UI", 12, FontStyle.Bold);
    readonly Font strong = new("Segoe UI", 10, FontStyle.Bold);
    string root;
    Scan? current;
    bool busy, writing;
    int category;
    string focusGroup="";
    readonly Button manager=Key("MO2  ▾"), pluginList=Key("plugins.txt");
    string listPath=Scan.DefaultList;
    bool vortex;
    string moPath="",gamePath="";

    public PatchWindow(string root)
    {
        this.root = root;
        Text = "Ultimate Easy Patch   ·   Norphy";
        BackColor = Ink;
        ForeColor = Snow;
        Font = new Font("Segoe UI", 10);
        DoubleBuffered = true;
        ResizeRedraw = true;
        AutoScaleMode = AutoScaleMode.None;
        StartPosition = FormStartPosition.CenterScreen;
        MinimumSize = new Size(U(960), U(670));
        ClientSize = new Size(U(1140), U(740));
        KeyPreview = true;
        Controls.AddRange(new Control[] { folder, location, inspect, searchArea, results, blank, pane,
            status, progress, export, restore, nexus, patch, launch, rescue });
        searchArea.Controls.Add(search);
        Controls.AddRange(new Control[] { updates,nextGen,library,count,searchLabel,manager,pluginList });
        pluginList.Visible=false;
        manager.AccessibleName="Zwischen Mod Organizer 2 und Vortex wechseln";
        manager.Click+=(_,_)=>{
            if(vortex)gamePath=location.Text;else moPath=location.Text;
            vortex=!vortex;
            current=null;
            manager.Text=vortex?"Vortex → MO2":"MO2 → Vortex";
            folder.Text=vortex?"Skyrim-Ordner":"MO2-Ordner";
            location.AccessibleName=folder.Text;
            location.Text=vortex?gamePath:moPath;
            pluginList.Visible=vortex;
            patch.Visible=restore.Visible=rescue.Visible=!vortex;
            SetState(false,vortex?"In Vortex bereitstellen. Skyrim- oder Data-Ordner wählen. Die aktive plugins.txt ist voreingestellt.":"MO2-Ordner wählen und Profil prüfen.");
            Arrange();Quick("");
        };
        manager.Text="MO2 → Vortex";
        pluginList.Click+=(_,_)=>{
            using var picker=new OpenFileDialog{Title="Aktive Vortex-Liste wählen · "+listPath,FileName="plugins.txt",Filter="Pluginliste|plugins.txt",CheckFileExists=true};
            if(picker.ShowDialog(this)!=DialogResult.OK)return;
            listPath=picker.FileName;
            current=null;
            pluginList.Text=listPath.Equals(Scan.DefaultList,StringComparison.OrdinalIgnoreCase)?"plugins.txt":"Eigene Liste";
            SetState(false,"Geänderte Liste prüfen. "+listPath);
            Quick("");
        };
        pane.Controls.AddRange(new Control[] { detailTitle, details, nexusLink });
        searchLabel.Text="Suche";
        searchLabel.ForeColor=Ice;
        count.TextAlign=ContentAlignment.MiddleRight;
        void Quick(string term){category=0;focusGroup=term;if(term=="")search.Clear();Filter();}
        updates.Click+=(_,_)=>Quick("Update");
        nextGen.Click+=(_,_)=>Quick("NG");
        library.Click+=(_,_)=>Quick("");
        rescue.Click+=async (_,_)=>{
            if(MessageBox.Show(this,(current?.UdCrash==true?"UDNative-Absturz im letzten Protokoll. Nur in einer Profilkopie mit Endung -UD-Test und lokalen Spielständen fortfahren.":"Einen Testplan für fehlende Master berechnen?")+"\n\nBetroffene Mods und Plugins werden zur Deaktivierung vorgeschlagen. Keine bestehenden Spielstände laden. Erst „Patch prüfen“ erlaubt das Schreiben.","Testplan",MessageBoxButtons.OKCancel,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)==DialogResult.OK)
                await Inspect("Testplan · Keine Spielstände laden.",true);
        };
        blank.BackColor = Surface;
        blank.TextAlign = ContentAlignment.MiddleCenter;
        detailTitle.Font = medium;
        detailTitle.ForeColor = Ice;
        results.DrawItem += DrawFinding;
        results.SelectedIndexChanged += (_, _) => Describe();
        search.TextChanged += (_, _) => Filter();
        location.Text = root;
        location.TextChanged += (_, _) => {
            this.root = location.Text.Trim().Trim('"');
            current = null;
            SetState(false, "Geänderten Pfad mit F5 prüfen.");
            Filter();
        };
        location.KeyDown += (_, e) => {
            if (e.KeyCode == Keys.Enter) { e.SuppressKeyPress = true; inspect.PerformClick(); }
        };
        for (int i = 0; i < tabs.Length; ++i) {
            int choice = i;
            Controls.Add(tabs[i]);
            tabs[i].Click += (_, _) => { category = choice; focusGroup=""; Filter(); };
        }
        folder.Click += async (_, _) => {
            using var picker = new FolderBrowserDialog {
                Description = vortex?"Skyrim-Ordner oder bereitgestellten Data-Ordner auswählen":"MO2-Ordner mit ModOrganizer.exe auswählen", UseDescriptionForTitle = true,
                ShowNewFolderButton = false, SelectedPath = Directory.Exists(this.root) ? this.root : ""
            };
            if (picker.ShowDialog(this) != DialogResult.OK) return;
            location.Text = picker.SelectedPath;
            await Inspect();
        };
        inspect.Click += async (_, _) => await Inspect();
        export.Click += (_, _) => Export();
#if PRIVATE_ONLINE
        nexus.Click += async (_, _) => await Updates();
#else
        nexus.Text="Startprotokoll";
        nexus.Click+=(_,_)=>{Quick("");search.Text="SKSE-Startprotokoll";};
#endif
        nexusLink.Click += (_, _) => {
            if (SelectedId() is not string id) return;
            try {
                System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo(
                    "https://www.nexusmods.com/skyrimspecialedition/mods/" + id) { UseShellExecute = true });
            }
            catch (Exception ex) { MessageBox.Show(this, ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Warning); }
        };
        patch.Click += async (_, _) => {
            if (current is not { CanApply: true } plan || !Approve(plan)) return;
            await Execute("Sicherung und Patch laufen …", () => "Gesichert unter " + plan.Apply(), true);
        };
        restore.Click += async (_, _) => {
            if (current is not { } plan) return;
            var home = Path.Combine(plan.Profile, "EasyPatchBackups");
            using var picker = new FolderBrowserDialog {
                Description = "Sicherung des gewählten Profils auswählen", UseDescriptionForTitle = true,
                ShowNewFolderButton = false, SelectedPath = Directory.Exists(home) ? home : plan.Profile
            };
            if (picker.ShowDialog(this) != DialogResult.OK) return;
            string dir = picker.SelectedPath;
            if (MessageBox.Show(this, $"Die gesicherten Profil- und Pluginlisten wiederherstellen?\n\nProfil\n{plan.Profile}\n\nSicherung\n{dir}",
                "Wiederherstellung bestätigen", MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
            await Execute("Profil wird wiederhergestellt …", () => { plan.Restore(dir); return "Profil wiederhergestellt"; }, true);
        };
        launch.Click += async (_, _) => {
            if (current is not { CanLaunch: true } plan) return;
            await Execute("Warte auf Skyrim über SKSE …", () => { plan.Launch(); return "Skyrim-Prozess gestartet. Das Hauptmenü ist noch nicht bestätigt."; }, false);
        };
        KeyDown += (_, e) => {
            if (e.Control && e.KeyCode == Keys.F && !busy) { search.Focus(); search.SelectAll(); e.SuppressKeyPress = true; }
            if (e.KeyCode == Keys.F5 && !busy) { inspect.PerformClick(); e.SuppressKeyPress = true; }
        };
        FormClosing += (_, e) => {
            if (!writing || e.CloseReason != CloseReason.UserClosing) return;
            e.Cancel = true;
            status.Text = "Bitte warten, bis der Profilvorgang abgeschlossen ist.";
        };
        Resize += (_, _) => Arrange();
        DpiChanged += (_, _) => Arrange();
        Shown += async (_, _) => {
            Arrange();
            if (Directory.Exists(this.root)) await Inspect();
        };
        SetState(false, "Wähle die Installation von Mod Organizer 2 aus.");
        Filter();
        Arrange();
    }

    static Label Line() => new() {
        ForeColor = Silver, BackColor = Color.Transparent, TextAlign = ContentAlignment.MiddleLeft,
        AutoEllipsis = true, UseMnemonic = false
    };

    sealed class CommandButton:Button
    {
        protected override void OnPaint(PaintEventArgs e)
        {
            if(Enabled){base.OnPaint(e);return;}
            e.Graphics.Clear(Surface);
            TextRenderer.DrawText(e.Graphics,Text,Font,ClientRectangle,Color.FromArgb(146,169,185),
                TextFormatFlags.HorizontalCenter|TextFormatFlags.VerticalCenter|TextFormatFlags.SingleLine|TextFormatFlags.NoPrefix);
        }
    }

    static Button Key(string label, bool active = false)
    {
        var b = new CommandButton { FlatStyle = FlatStyle.Flat, Text = label, UseMnemonic = false, Cursor = Cursors.Hand };
        b.FlatAppearance.BorderSize = 0;
        Accent(b, active);
        return b;
    }

    static void Accent(Button b, bool active)
    {
        b.BackColor = active ? Ice : Raised;
        b.ForeColor = active ? Ink : Snow;
        b.FlatAppearance.MouseOverBackColor = active ? Snow : Color.FromArgb(48, 77, 99);
        b.FlatAppearance.MouseDownBackColor = active ? Silver : Color.FromArgb(60, 98, 124);
    }

    int U(int n) => (int)Math.Round(n * DeviceDpi / 96d);

    void Arrange()
    {
        if (ClientSize.Width < 1) return;
        int w = ClientSize.Width, h = ClientSize.Height, pad = U(24), gap = U(12);
        int inside = w - pad * 2, left = (inside - gap) * 55 / 100;
        int row = U(38), y = U(136);
        manager.SetBounds(pad,y,U(124),row);
        folder.SetBounds(manager.Right+gap, y, U(128), row);
        inspect.SetBounds(w - pad - U(134), y, U(134), row);
        pluginList.SetBounds(inspect.Left-gap-U(120),y,U(120),row);
        location.SetBounds(folder.Right + gap, y + (row - location.PreferredHeight) / 2, (vortex?pluginList.Left:inspect.Left)-folder.Right-2*gap, location.PreferredHeight);
        y += row + gap;
        int tab = (inside + U(4)) / (tabs.Length+2);
        for (int i = 0; i < tabs.Length; ++i) tabs[i].SetBounds(pad + i * tab, y, tab - U(4), row);
        updates.SetBounds(pad+5*tab,y,tab-U(4),row);
        nextGen.SetBounds(pad+6*tab,y,w-pad-(pad+6*tab),row);
        y += row + gap;
        int sw = left-U(56);
        searchLabel.SetBounds(pad,y,U(56),row);
        searchArea.SetBounds(pad+U(56),y,sw,row);
        search.SetBounds(gap, (row - search.PreferredHeight) / 2, sw - 2 * gap, search.PreferredHeight);
        library.SetBounds(w-pad-U(132),y,U(132),row);
        count.SetBounds(pad+left+gap,y,inside-left-2*gap-U(132),row);
        y += row + gap;
        int bottom = h - row - U(18);
        int listHeight = Math.Max(U(85), bottom - y - U(48));
        results.ItemHeight = U(62);
        results.SetBounds(pad, y, left, listHeight);
        blank.Bounds = results.Bounds;
        pane.SetBounds(results.Right + gap, y, inside - left - gap, listHeight);
        detailTitle.SetBounds(U(20), gap, pane.Width - U(178), U(34));
        nexusLink.SetBounds(pane.Width - U(152), gap, U(132), U(34));
        details.SetBounds(U(20), detailTitle.Bottom + U(10), pane.Width - U(40), pane.Height - U(72));
        status.SetBounds(pad, bottom - U(42), inside, U(34));
        progress.SetBounds(pad, results.Bottom, inside, U(3));
        export.SetBounds(pad, bottom, U(156), row);
        restore.SetBounds(export.Right + gap, bottom, U(160), row);
        nexus.SetBounds((vortex?export.Right:restore.Right) + gap, bottom, U(138), row);
        rescue.SetBounds(nexus.Right+gap,bottom,U(106),row);
        int action=Math.Min(U(150),(w-pad-rescue.Right-2*gap)/2);
        launch.SetBounds(w - pad - action, bottom, action, row);
        patch.SetBounds(launch.Left - gap - action, bottom, action, row);
    }

    void SetState(bool working, string message)
    {
        busy = working;
        progress.Visible = working;
        status.Text = message;
        location.ReadOnly = working;
        manager.Enabled=pluginList.Enabled=!working;
        folder.Enabled = inspect.Enabled = search.Enabled = !working;
        foreach (var t in tabs) t.Enabled = !working;
        export.Enabled = nexus.Enabled = !working && current != null;
        restore.Enabled=!vortex&&export.Enabled;
        updates.Enabled=nextGen.Enabled=library.Enabled=!working&&current!=null;
        rescue.Enabled=!vortex&&!working&&current!=null&&(current.UdCrash||current.Items.Any(f=>f.Level=="Blocker"));
        patch.Enabled = !working && current?.CanApply == true;
        launch.Enabled = !working && current?.CanLaunch == true;
        Accent(inspect, !patch.Enabled && !launch.Enabled);
        Accent(patch, patch.Enabled);
        Accent(launch, !patch.Enabled && launch.Enabled);
        Invalidate();
    }

    async Task Inspect(string note = "",bool testPlan=false)
    {
        if (busy) return;
        current = null;
        category = 0;
        focusGroup="";
        search.Clear();
        SetState(true, "Profil und Abhängigkeiten werden geprüft …");
        Filter();
        try {
            if(string.IsNullOrWhiteSpace(root))throw new IOException("Zuerst einen Ordner wählen.");
            var data = await Task.Run(() => vortex?Scan.Deployed(root,listPath):Scan.Run(root,testPlan));
            if (IsDisposed) return;
            current = data;
            string message = vortex?(data.CanLaunch?"Bereit für SKSE. Änderungen in Vortex vornehmen und danach neu bereitstellen.":"Vortex · Nur Analyse. Änderungen in Vortex vornehmen, bereitstellen und erneut prüfen."):
                data.CanApply ? "Änderungen vor dem Anwenden prüfen." :
                data.UdCrash ? "UDNative-Absturz im Protokoll. Profil prüfen und Testplan in einer Kopie verwenden." :
                data.CanLaunch ? "Start über MO2 verfügbar. Lies vorher die Hinweise." :
                data.Items.Any(x=>x.Level=="Blocker") ? "Blocker prüfen. Bei fehlenden Mastern bietet der Testplan eine Vorschau." :
                data.Items.Any(x=>x.Level=="Patch") ? "Vor dem Patch MO2 und Skyrim schließen und F5 drücken." :
                System.Diagnostics.Process.GetProcessesByName("SkyrimSE").Length>0?"Skyrim läuft. Zum Ändern Spiel und MO2 schließen, dann F5 drücken.":"Start nicht verfügbar. SKSE-Eintrag in MO2 prüfen.";
            SetState(false, note.Length == 0 ? message : note + "   ·   " + message);
        }
        catch (Exception ex) {
            if (IsDisposed) return;
            SetState(false, note + "   " + ex.Message);
        }
        Filter();
    }

    async Task Execute(string title, Func<string> work, bool rescan)
    {
        if (busy) return;
        writing = true;
        SetState(true, title);
        string note;
        try { note = await Task.Run(work); }
        catch (Exception ex) {
            note = "Vorgang fehlgeschlagen. Bitte erneut prüfen.";
            if (!IsDisposed) MessageBox.Show(this, ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
            rescan = true;
        }
        finally { writing = false; }
        if (IsDisposed) return;
        SetState(false, note);
        if (rescan) await Inspect(note);
        else launch.Enabled = false;
    }

    internal async Task CheckFilters(string path,string destination)
    {
        location.Text=path;
        await Inspect();
        if(current==null)throw new Exception(status.Text);
        void Capture(string name){
            Refresh();
            using var bmp=new Bitmap(ClientSize.Width,ClientSize.Height);
            using var surface=new Panel();
            using var full=new Bitmap(Width,Height);
            DrawToBitmap(full,new Rectangle(Point.Empty,Size));
            full.Save(Path.Combine(destination,name+".png"),System.Drawing.Imaging.ImageFormat.Png);
        }
        nextGen.PerformClick();
        if(results.Items.Count==0||results.Items.Cast<Finding>().Any(x=>x.Group is not ("Generation" or "Alternative")))throw new Exception("NG filter");
        Capture("Next-Gen");
        Size=MinimumSize;
        updates.PerformClick();
        if(results.Items.Count==0||results.Items.Cast<Finding>().Any(x=>x.Group!="Update")||rescue.Right>patch.Left)throw new Exception("Updates layout");
        Capture("Updates");
        search.Text="____kein_treffer_56789";
        if(!blank.Visible||results.Visible)throw new Exception("Leerzustand");
        library.PerformClick();
        if(results.Items.Count!=current.Items.Count)throw new Exception("Alle Treffer");
        manager.PerformClick();
        if(!vortex||current!=null||patch.Visible||restore.Visible||rescue.Visible||!pluginList.Visible)throw new Exception("Vortex controls");
        var fixture=Directory.CreateTempSubdirectory("EasyPatch-Vortex-UI-").FullName;
        VortexScan.SelfTest(fixture);
        var game=Directory.GetDirectories(fixture).Single();
        listPath=Path.Combine(game,"plugins.txt");
        location.Text=Path.Combine(game,"Data");
        await Inspect();
        if(current?.Vortex!=true||current.CanLaunch||current.CanApply||results.Items.Count==0||patch.Visible||restore.Visible)throw new Exception("Vortex preview");
        Capture("Vortex");
        manager.PerformClick();
        if(vortex||root!=path||current!=null)throw new Exception("MO2 controls");
    }

    void Filter()
    {
        var all = current?.Items ?? new List<Finding>();
        Accent(updates,focusGroup=="Update");
        Accent(nextGen,focusGroup=="NG");
        updates.Text="Updates "+all.Count(x=>x.Group=="Update");
        nextGen.Text="Next Gen  "+all.Count(x=>x.Group is "Alternative" or "Generation");
        string query = search.Text.Trim();
        for (int i = 0; i < tabs.Length; ++i) {
            int n = i == 0 ? all.Count : all.Count(x => x.Level == Levels[i]);
            string label=i switch{2=>"Patches",3=>"Hinweise",4=>"Infos",_=>Levels[i]};
            tabs[i].Text = $"{label}  {n:N0}";
            Accent(tabs[i], category == i&&focusGroup=="");
        }
        results.BeginUpdate();
        results.Items.Clear();
        foreach (var item in all.Where(x => category == 0 || x.Level == Levels[category])
                     .Where(x=>focusGroup switch{"NG"=>x.Group is "Alternative" or "Generation","Update"=>x.Group=="Update",_=>true})
                     .Where(x => query.Length == 0 || $"{x.Subject} {x.Detail} {x.Action}".Contains(query, StringComparison.OrdinalIgnoreCase))
                     .OrderBy(x=>x.Level=="Blocker"?0:x.Level=="Patch"?1:x.Subject=="Nexus"||x.Subject=="UDNative.dll"||x.Detail.StartsWith("Absturz ")?2:x.Subject=="SKSE-Startprotokoll"||focusGroup=="NG"&&x.Group=="Alternative"?3:4).ThenBy(x => Array.IndexOf(Levels, x.Level))) results.Items.Add(item);
        results.EndUpdate();
        count.Text=current==null?"":$"{results.Items.Count:N0} von {all.Count:N0} Treffern";
        results.Visible = results.Items.Count > 0;
        blank.Visible = results.Items.Count == 0;
        blank.Text = busy ? "Prüfung läuft …" : current == null ? "Profil prüfen, um Befunde anzuzeigen" :
            all.Count > 0 ? "Keine Treffer. Suche oder Filter ändern." : "Keine Befunde in den geprüften Regeln";
        if (results.Items.Count != 0) results.SelectedIndex = 0;
        Describe();
    }

    void DrawFinding(object? sender, DrawItemEventArgs e)
    {
        if (e.Index < 0 || e.Index >= results.Items.Count || results.Items[e.Index] is not Finding f) return;
        bool selected = (e.State & DrawItemState.Selected) != 0;
        var r = e.Bounds;
        using var fill = new SolidBrush(selected ? Raised : Surface);
        e.Graphics.FillRectangle(fill, r);
        if (selected) e.Graphics.FillRectangle(Brushes.LightBlue, r.X, r.Y, U(3), r.Height);
        var format = TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix;
        string kind=Kind(f);
        string subject=Regex.Replace(f.Subject,@"^\[Nexus \d+\] ","");
        TextRenderer.DrawText(e.Graphics,kind,strong,new Rectangle(U(14),r.Y+U(6),U(104),U(24)),Tone(f.Level),format);
        int space=Math.Max(1,r.Width-U(128));
        TextRenderer.DrawText(e.Graphics,subject,strong,new Rectangle(U(114),r.Y+U(6),space,U(24)),Snow,format);
        TextRenderer.DrawText(e.Graphics,f.Detail.Split('\n')[0],Font,new Rectangle(U(114),r.Y+U(30),space,U(24)),Silver,format);
        using var rule=new Pen(Ink);
        e.Graphics.DrawLine(rule,r.Left,r.Bottom-1,r.Right,r.Bottom-1);
        if (results.Focused && selected) e.DrawFocusRectangle();
    }

    static string Kind(Finding f)=>f.Group switch{
        "Alternative"=>"Variante","Generation"=>"Erkennung","Update"=>"Update","Vergleich"=>"Vergleich",
        _=>f.Detail.StartsWith("Absturz ")?"Absturz":f.Detail.StartsWith("Automatischer Freeze")?"Ladepause":f.Level
    };
    void Describe()
    {
        nexusLink.Visible = SelectedId() != null;
        details.Clear();
        if (results.SelectedItem is not Finding f) {
            detailTitle.Text = "Profilprüfung";
            details.Text = current == null ? status.Text : blank.Text;
            return;
        }
        detailTitle.Text = Kind(f);
        detailTitle.ForeColor = Tone(f.Level);
        void Write(string text, Font font, Color color) {
            details.SelectionStart = details.TextLength;
            details.SelectionFont = font;
            details.SelectionColor = color;
            details.SelectedText = text;
        }
        Write(Regex.Replace(f.Subject,@"^\[Nexus \d+\] ","") + "\n\n", medium, Snow);
        Write(f.Detail + "\n\n", Font, Silver);
        Write(f.Level == "Patch" ? "Geplante Änderung\n" : "Empfehlung\n", strong, Ice);
        Write(f.Action, Font, Snow);
        details.Select(0, 0);
        details.ScrollToCaret();
    }

    string? SelectedId()
    {
        if (results.SelectedItem is not Finding f) return null;
        var m = Regex.Match(f.Subject, @"\[Nexus ([1-9][0-9]{0,9})\]", RegexOptions.CultureInvariant);
        return m.Success && int.TryParse(m.Groups[1].Value, out _) ? m.Groups[1].Value : null;
    }

#if PRIVATE_ONLINE
    async Task Updates()
    {
        if (busy || current is not { } data) return;
        if (string.IsNullOrWhiteSpace(Environment.GetEnvironmentVariable("NEXUS_API_KEY"))) {
            MessageBox.Show(this, "Setze NEXUS_API_KEY als Umgebungsvariable und starte Easy Patch erneut.", "Nexus-API-Schlüssel fehlt", MessageBoxButtons.OK, MessageBoxIcon.Information);
            return;
        }
        if (MessageBox.Show(this, "Erkannte Nexus-Mod-IDs zur Versionsprüfung an api.nexusmods.com senden?\n\nDie Anmeldung erfolgt mit NEXUS_API_KEY. Es werden keine Moddateien übertragen.",
            "Nexus prüfen", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
        SetState(true, "Versionsinformationen werden von Nexus abgerufen …");
        string note = "Nexus-Prüfung abgeschlossen. Details stehen in der Liste.";
        try { await Task.Run(() => data.CheckUpdates()); }
        catch (Exception) { note = "Nexus-Prüfung unvollständig. Netzwerkverbindung und API-Schlüssel prüfen."; }
        if (IsDisposed) return;
        SetState(false, note);
        category = 0;
        focusGroup="";
        search.Clear();
        Filter();
    }

#endif
    void Export()
    {
        if (current is not { } data) return;
        using var picker = new SaveFileDialog { FileName = "EasyPatch-Bericht.txt", Filter = "Textdatei|*.txt", OverwritePrompt = true };
        if (picker.ShowDialog(this) != DialogResult.OK) return;
        try {
            File.WriteAllText(picker.FileName, data.Report());
            status.Text = "Bericht gespeichert unter " + picker.FileName;
        }
        catch (Exception ex) { MessageBox.Show(this, ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Warning); }
    }

    bool Approve(Scan plan)
    {
        var actions = plan.Items.Where(x => x.Level == "Patch").ToArray();
        if (actions.Length == 0) return false;
        using var dialog = new Form {
            Text = "Patchplan prüfen", ClientSize = new Size(U(740), U(500)), StartPosition = FormStartPosition.CenterParent,
            BackColor = Ink, ForeColor = Snow, Font = Font, MinimizeBox = false, MaximizeBox = false, FormBorderStyle = FormBorderStyle.FixedDialog
        };
        var summary = Line();
        summary.Text = $"{actions.Length} Änderungen im Profil {Path.GetFileName(plan.Profile)}\nVor dem Schreiben wird eine Sicherung erstellt. MO2 und Skyrim müssen geschlossen sein.";
        summary.SetBounds(U(20), U(8), U(700), U(64));
        var preview = new RichTextBox {
            ReadOnly = true, BorderStyle = BorderStyle.None, BackColor = Surface, ForeColor = Snow, DetectUrls = false,
            Text = plan.Profile + "\n\n" + string.Join("\n\n", actions.Select((x, i) => $"{i + 1}.  {x.Subject}\n{x.Detail}\n{x.Action}"))
        };
        preview.SetBounds(U(20), U(76), U(700), U(350));
        var apply = Key("Sichern und anwenden", true);
        var cancel = Key("Abbrechen");
        cancel.SetBounds(U(352), U(444), U(140), U(38));
        apply.SetBounds(U(504), U(444), U(216), U(38));
        cancel.DialogResult = DialogResult.Cancel;
        apply.DialogResult = DialogResult.OK;
        dialog.Controls.AddRange(new Control[] { summary, preview, cancel, apply });
        dialog.CancelButton = cancel;
        dialog.ActiveControl = cancel;
        return dialog.ShowDialog(this) == DialogResult.OK;
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        base.OnPaint(e);
        int width = ClientSize.Width, height = U(120);
        if (width < 2) return;
        var g = e.Graphics;
        using var sky = new LinearGradientBrush(new Rectangle(0, 0, width, height), Color.FromArgb(17, 34, 50), Color.FromArgb(49, 88, 112), 0f);
        g.FillRectangle(sky, 0, 0, width, height);
        g.SmoothingMode = SmoothingMode.AntiAlias;
        float unit = height / 120f;
        PointF P(float x, float y) => new(width + x * unit, y * unit);
        using var moon = new SolidBrush(Color.FromArgb(219, 239, 248));
        var stars=new Random(731);
        using var star=new SolidBrush(Color.FromArgb(140,193,222,239));
        for(int i=0;i<64;i++){
            float radius=(float)(0.6+stars.NextDouble()*1.25)*unit;
            g.FillEllipse(star,width-(float)stars.NextDouble()*Math.Min(width/2,U(650)),(float)stars.NextDouble()*U(84),radius,radius);
        }
        g.FillEllipse(moon, width - U(144), U(17), U(42), U(42));
        void Ridge(Color color, params PointF[] points) {
            using var brush = new SolidBrush(color);
            g.FillPolygon(brush, points);
        }
        Ridge(Color.FromArgb(74, 113, 137), P(-470,120), P(-335,51), P(-288,74), P(-206,37), P(-158,67), P(-104,38), P(0,79), P(0,120));
        Ridge(Color.FromArgb(32, 63, 86), P(-470,120), P(-321,77), P(-242,17), P(-147,76), P(-90,54), P(0,105), P(0,120));
        Ridge(Color.FromArgb(141, 183, 206), P(-242,17), P(-279,73), P(-260,61), P(-292,108), P(-205,40));
        Ridge(Color.FromArgb(209, 232, 242), P(-242,17), P(-310,69), P(-267,46), P(-267,54), P(-244,34), P(-226,49), P(-229,37), P(-193,48));
        Ridge(Color.FromArgb(17, 39, 57), P(-490,120), P(-354,86), P(-299,99), P(-198,71), P(-151,94), P(-105,88), P(0,35), P(0,120));
        Ridge(Ink, P(-370,120), P(-224,98), P(-104,111), P(0,72), P(0,120));
        var title = new Rectangle(U(23), U(28), width - U(340), U(52));
        var flags = TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix | TextFormatFlags.EndEllipsis;
        TextRenderer.DrawText(g, "AETHERIUM HUB     /     NORPHY     ·     BETA 0.1.5", strong, new Rectangle(U(26), U(8), width / 2, U(25)), Ice, flags);
        TextRenderer.DrawText(g, "Ultimate Easy Patch", large, title, Snow, flags);
        string sub = vortex?(current is {} v?$"Vortex     ·     {v.PluginCount:N0} Plugins     ·     Bereitgestellte Dateien":"Skyrim Special Edition     /     Vortex"):current is { } data ? $"{Path.GetFileName(data.Profile)}     ·     {data.ModCount:N0} Mods     ·     {data.PluginCount:N0} Plugins" : "Skyrim Special Edition     /     Mod Organizer 2";
        TextRenderer.DrawText(g, sub, Font, new Rectangle(U(26), U(79), width - U(380), U(28)), Silver, flags);
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing) { large.Dispose(); medium.Dispose(); strong.Dispose(); }
        base.Dispose(disposing);
    }
}
