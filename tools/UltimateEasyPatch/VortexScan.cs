using System.Text;

namespace EasyPatch;

public static class VortexScan
{
    static readonly StringComparer CI = StringComparer.OrdinalIgnoreCase;
    static readonly string[] Stock = ["Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm"];
    static readonly UTF8Encoding Utf8 = new(false, true);

    static bool Plugin(string name) =>
        name.IndexOfAny(Path.GetInvalidFileNameChars()) < 0 &&
        !string.IsNullOrWhiteSpace(Path.GetFileNameWithoutExtension(name)) &&
        Path.GetExtension(name).ToLowerInvariant() is ".esm" or ".esp" or ".esl";

    static IEnumerable<string> Entries(string path)
    {
        if (new FileInfo(path).Length > 8 * 1024 * 1024)
            throw new InvalidDataException("Pluginliste zu groß.");
        return File.ReadLines(path, Utf8).Select(s => s.Trim())
            .Where(s => s.Length > 0 && !s.StartsWith('#') && !s.StartsWith(';'));
    }

    static HashSet<string> Dlls(string path) => Directory.Exists(path)
        ? Directory.EnumerateFiles(path, "*.dll").Select(f => Path.GetFileName(f)).ToHashSet(CI)
        : new HashSet<string>(CI);

    public static (List<Finding> Items, int Mods, int Plugins) Run(string dataPath, string pluginsFile)
    {
        var data = new DirectoryInfo(dataPath);
        if (!data.Exists || data.Parent == null) throw new DirectoryNotFoundException("Skyrim-Datenordner fehlt.");
        if (!File.Exists(pluginsFile)) throw new FileNotFoundException("plugins.txt fehlt. Vortex-Profil und Bereitstellung prüfen.", pluginsFile);
        var items = new List<Finding>();
        void Block(string subject, string detail, string action) => items.Add(new("Blocker", subject, detail, action));
        var files = data.EnumerateFiles().Where(f => Plugin(f.Name)).ToDictionary(f => f.Name, f => f.FullName, CI);
        var active = new Dictionary<string, int>(CI);
        foreach (var name in Stock)
        {
            if (files.ContainsKey(name)) active.Add(name, active.Count);
            else Block(name, "Spiel-Master fehlt.", "Skyrim-Installation und gewählten Data-Ordner prüfen.");
        }
        var ccc = Path.Combine(data.Parent.FullName, "Skyrim.ccc");
        if (File.Exists(ccc))
            foreach (var name in Entries(ccc))
                if (Plugin(name) && files.ContainsKey(name)) active.TryAdd(name, active.Count);

        var listed = new HashSet<string>(CI);
        foreach (var line in Entries(pluginsFile))
        {
            bool enabled = line.StartsWith('*');
            var name = enabled ? line[1..] : line;
            if (!Plugin(name) || name != name.Trim())
            {
                Block("plugins.txt", "Ungültiger Plugin-Eintrag.", "Liste in Vortex prüfen und neu bereitstellen.");
                continue;
            }
            if (!listed.Add(name)) Block(name, "Doppelter Eintrag in plugins.txt.", "Aktivierung in Vortex prüfen.");
            if (enabled) active.TryAdd(name, active.Count);
        }

        void Required(string name, string owner)
        {
            if (!files.ContainsKey(name))
                Block(name, "Fehlt im Data-Ordner. Benötigt von " + owner, "Installation prüfen und in Vortex bereitstellen.");
            else if (!active.ContainsKey(name))
                Block(name, "Inaktiv. Benötigt von " + owner, "Plugin in Vortex aktivieren und Reihenfolge prüfen.");
        }

        foreach (var (name, index) in active)
        {
            if (!files.TryGetValue(name, out var path))
            {
                Required(name, "plugins.txt");
                continue;
            }
            try
            {
                foreach (var master in PluginHeader.Masters(path))
                {
                    Required(master, name);
                    if (active.TryGetValue(master, out int position) && position >= index)
                        Block(name, "Master steht nicht davor: " + master, "Ladereihenfolge in Vortex prüfen und sortieren.");
                }
            }
            catch (Exception ex) when (ex is IOException or InvalidDataException or UnauthorizedAccessException)
            {
                Block(name, "TES4-Kopf nicht lesbar.", "Plugin und Zugriffsrechte prüfen.");
            }
        }

        var skse = Path.Combine(data.FullName, "SKSE", "Plugins");
        var native = Dlls(skse);
        var legacy = Dlls(Path.Combine(skse, "Legacy"));
        bool bridge = native.Contains("SKSE-Bridge.dll");
        foreach (var dll in legacy.OrderBy(x => x, CI))
        {
            if (native.Contains(dll))
                Block(dll, "DLL sowohl direkt als auch im Legacy-Ordner vorhanden.", "Dateiregeln in Vortex prüfen und Doppelladung ausschließen.");
            else if (!bridge)
                items.Add(new("Hinweis", dll, "Legacy-DLL ohne bereitgestellte SKSE-Bridge.", "Runtime und Installationsanleitung prüfen."));
            else
                items.Add(new("Info", dll, "Legacy-DLL mit SKSE-Bridge bereitgestellt.", "Ladestatus im Bridge-Protokoll prüfen."));
        }
        const string dc = "DeviousCurses.dll";
        Scan.CheckBinding(items, active.ContainsKey("BindingUpdated.esm"), native.Contains(Scan.Ddr), legacy.Contains(Scan.Ddr), true);
        if (native.Contains(dc) || bridge && legacy.Contains(dc)) Required("Devious Curses.esp", dc);
        items.Add(new("Info", "Vortex", "Geprüft wurden bereitgestellte Dateien und plugins.txt.",
            "Modanzahl, Dateiregeln und aktives Profil in Vortex prüfen. Der Scan ändert keine Dateien."));
        return (items.OrderBy(f => f.Level == "Blocker" ? 0 : f.Level == "Hinweis" ? 1 : 2).ToList(), -1, active.Count);
    }

    public static void SelfTest(string temp)
    {
        var root = Directory.CreateDirectory(Path.Combine(temp, "vortex-" + Guid.NewGuid().ToString("N"))).FullName;
        var data = Directory.CreateDirectory(Path.Combine(root, "Data")).FullName;
        var list = Path.Combine(root, "plugins.txt");
        void Header(string name, params string[] masters)
        {
            using var stream = File.Create(Path.Combine(data, name));
            using var writer = new BinaryWriter(stream);
            writer.Write("TES4"u8);
            writer.Write(new byte[20]);
            writer.Write("HEDR"u8);
            writer.Write((ushort)12);
            writer.Write(new byte[12]);
            foreach (string master in masters)
            {
                var bytes = Encoding.UTF8.GetBytes(master + "\0");
                writer.Write("MAST"u8);
                writer.Write((ushort)bytes.Length);
                writer.Write(bytes);
            }
            stream.Position = 4;
            writer.Write((int)stream.Length - 24);
        }
        foreach (var name in Stock) Header(name);
        Header("CC.esl", "Skyrim.esm");
        Header("Parent.esp", "CC.esl");
        Header("Child.esp", "Parent.esp");
        File.WriteAllText(Path.Combine(root, "Skyrim.ccc"), "CC.esl\n");
        const string valid = "# Fixture\n*PARENT.esp\n*Child.esp\n";
        File.WriteAllText(list, valid);
        var ok = Run(data, list);
        var integrated=new Scan(data,list,false);
        if(!integrated.Vortex||integrated.CanApply||integrated.CanLaunch||integrated.PluginCount!=8||!integrated.Report().Contains("Vortex"))throw new Exception("Vortex integration");
        if (ok.Mods != -1 || ok.Plugins != 8 || ok.Items.Any(f => f.Level is "Blocker" or "Patch") || File.ReadAllText(list) != valid)
            throw new InvalidOperationException("Vortex-Scan mit impliziten Mastern fehlgeschlagen.");
        void Expect(string lines, string subject)
        {
            File.WriteAllText(list, lines);
            if (!Run(data, list).Items.Any(f => f.Level == "Blocker" && CI.Equals(f.Subject, subject)))
                throw new InvalidOperationException("Vortex-Blocker fehlt für " + subject);
        }
        Expect("*Child.esp\nParent.esp", "Parent.esp");
        Expect("*Child.esp\n*Parent.esp", "Child.esp");
        Expect("*Missing.esp", "Missing.esp");
        var skse = Path.Combine(data, "SKSE", "Plugins");
        var legacy = Directory.CreateDirectory(Path.Combine(skse, "Legacy")).FullName;
        File.WriteAllBytes(Path.Combine(skse, "SKSE-Bridge.dll"), []);
        Header("BindingUpdated.esm", "Skyrim.esm");
        void CheckDdr(string entry, bool expected)
        {
            File.WriteAllText(list, valid + entry);
            if (Run(data, list).Items.Any(i => i.Subject.StartsWith("[Nexus 135618]")) != expected)
                throw new InvalidOperationException("Vortex DDR");
        }
        CheckDdr("BindingUpdated.esm", false);
        CheckDdr("*BindingUpdated.esm", true);
        File.WriteAllBytes(Path.Combine(legacy, Scan.Ddr), []);
        CheckDdr("*BindingUpdated.esm", true);
        File.Move(Path.Combine(legacy, Scan.Ddr), Path.Combine(skse, Scan.Ddr));
        CheckDdr("*BindingUpdated.esm", false);
        File.WriteAllBytes(Path.Combine(legacy, "DeviousCurses.dll"), []);
        Expect(valid, "Devious Curses.esp");
        File.WriteAllBytes(Path.Combine(skse, "DeviousCurses.dll"), []);
        Expect(valid, "DeviousCurses.dll");
    }
}
