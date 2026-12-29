using System.Text.Json;
using System.Text.RegularExpressions;

namespace EasyPatch;

public static class VortexCatalog
{
    static readonly StringComparer Ci = StringComparer.OrdinalIgnoreCase;
    static readonly Dictionary<string, (int Id, string Name)> Targets = new(Ci)
    {
        ["MfgFix.dll"] = (133568, "Mfg Fix NG"),
        ["ConsoleUtilSSE.dll"] = (76649, "ConsoleUtilSSE NG"),
        ["BehaviorDataInjector.dll"] = (78159, "Behavior Data Injector Universal Support"),
        ["SCAR.dll"] = (77285, "SCAR AE Support"),
        ["CrashLogger.dll"] = (59818, "Crash Logger SSE AE VR – PDB support"),
        ["DynamicAnimationReplacer.dll"] = (92109, "Open Animation Replacer")
    };

    static bool Direct(string path) => (File.GetAttributes(path) & FileAttributes.ReparsePoint) == 0;

    static Dictionary<string, string> ReadManifest(string file, HashSet<string> deployed)
    {
        var result = new Dictionary<string, string>(Ci);
        if (!File.Exists(file)) return result;
        if (!Direct(file)) throw new InvalidDataException();
        using var stream = File.OpenRead(file);
        if (stream.Length > 64L * 1024 * 1024) throw new InvalidDataException();
        using var doc = JsonDocument.Parse(stream, new JsonDocumentOptions { MaxDepth = 16 });
        var root = doc.RootElement;
        if (root.ValueKind != JsonValueKind.Object || !root.TryGetProperty("files", out var files)
            || files.ValueKind != JsonValueKind.Array || (root.TryGetProperty("gameId", out var game)
            && (game.ValueKind != JsonValueKind.String || !Ci.Equals(game.GetString(), "skyrimse"))))
            throw new InvalidDataException();
        foreach (var row in files.EnumerateArray())
        {
            if (row.ValueKind != JsonValueKind.Object || !row.TryGetProperty("relPath", out var rel)
                || rel.ValueKind != JsonValueKind.String || row.TryGetProperty("target", out var target)
                && (target.ValueKind != JsonValueKind.String || target.GetString() != "")) continue;
            string path = rel.GetString()!.Replace('\\', '/');
            const string prefix = "SKSE/Plugins/";
            if (!path.StartsWith(prefix, StringComparison.OrdinalIgnoreCase)) continue;
            string name = path[prefix.Length..];
            if (!deployed.Contains(name)) continue;
            if (!row.TryGetProperty("source", out var source) || source.ValueKind != JsonValueKind.String
                || source.GetString() is not { Length: > 0 and <= 200 } mod || mod.Any(char.IsControl)
                || mod.IndexOfAny(['/', '\\', ':']) >= 0 || !result.TryAdd(name, mod))
                result[name] = "";
        }
        return result;
    }

    public static void Inspect(string dataPath, List<Finding> items)
    {
        if (string.IsNullOrWhiteSpace(dataPath) || !Directory.Exists(dataPath)) return;
        var skse = Path.Combine(dataPath, "SKSE");
        var plugins = Path.Combine(skse, "Plugins");
        var dlls = new HashSet<string>(Ci);
        try
        {
            if (!Direct(dataPath) || !Directory.Exists(skse) || !Direct(skse) || !Directory.Exists(plugins) || !Direct(plugins)) return;
            foreach (var file in Directory.EnumerateFiles(plugins, "*.dll"))
                if (Direct(file)) dlls.Add(Path.GetFileName(file));
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
        {
            items.Add(new("Hinweis", "SKSE-Plugins", "DLL-Liste unvollständig.", "Leserechte für Data/SKSE/Plugins prüfen."));
        }
        if (dlls.Count == 0) return;
        Dictionary<string, string> owners;
        try { owners = ReadManifest(Path.Combine(dataPath, "vortex.deployment.json"), dlls); }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or InvalidDataException or JsonException or InvalidOperationException)
        {
            owners = new(Ci);
            items.Add(new("Hinweis", "Vortex", "Manifest nicht lesbar, unpassend oder über 64 MiB.", "Anbieter manuell prüfen. Der Scan nutzt nur DLL-Namen."));
        }
        foreach (var dll in dlls.Order(Ci))
        {
            string owner = owners.GetValueOrDefault(dll, "");
            string detail = owner.Length == 0 ? dll + " · Anbieter unbekannt." : $"{dll} · Laut Vortex-Manifest von {owner}.";
            bool ng = dll.EndsWith("NG.dll", StringComparison.Ordinal)
                || Regex.IsMatch(owner + " " + dll, @"(?:^|[\s._-])(?:ng|next[ _-]?gen)(?:$|[\s._-])", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
            if (Targets.TryGetValue(dll, out var target))
            {
                bool both = target.Id == 92109 && dlls.Contains("OpenAnimationReplacer.dll");
                string text = both ? "Beide Replacer liegen im Data-Ordner. Nur einen laden."
                    : target.Id == 78159 ? "Die Basis wird weiterhin benötigt. Überschreibungsregeln prüfen."
                    : "Gleiche DLL-Namen können unterschiedliche Varianten bezeichnen. Vor einem Wechsel Anforderungen und Spielversion prüfen.";
                items.Add(new(both ? "Hinweis" : "Info", $"[Nexus {target.Id}] {target.Name}",
                    detail + (ng ? " Namenshinweis auf NG." : "") + " Vergleichsseite, kein Versionsnachweis.", text, "Alternative"));
            }
            else if (ng)
                items.Add(new("Info", "Mögliche NG-Variante", detail, "Namenshinweis. Die Laufzeitkompatibilität separat prüfen.", "Generation"));
        }
    }

    public static void SelfTest(string temp)
    {
        var data = Directory.CreateDirectory(Path.Combine(temp, "VortexFixture-" + Guid.NewGuid().ToString("N"))).FullName;
        var plugins = Directory.CreateDirectory(Path.Combine(data, "SKSE", "Plugins")).FullName;
        File.WriteAllText(Path.Combine(plugins, "MfgFix.dll"), "");
        File.WriteAllText(Path.Combine(plugins, "FixtureNG.dll"), "");
        List<Finding> results = [];
        Inspect(data, results);
        if (!results.Any(x => x.Group == "Generation") || !results.Any(x => x.Subject.StartsWith("[Nexus 133568]")))
            throw new InvalidOperationException("DLL-Namensprüfung fehlgeschlagen.");
        var file = Path.Combine(data, "vortex.deployment.json");
        File.WriteAllText(file, """
            {"gameId":"skyrimse","files":[
              {"relPath":"skse\\plugins\\MFGFIX.DLL","source":"Fixture NG"},
              {"relPath":"SKSE/Plugins/SCAR.dll","source":"Ghost"},
              {"relPath":"SKSE/Plugins/../FixtureNG.dll","source":"Other"}]}
            """);
        results.Clear();
        Inspect(data, results);
        if (results.Count != 2 || !results.Any(x => x.Detail.Contains("Fixture NG")) || results.Any(x => x.Detail.Contains("Other")))
            throw new InvalidOperationException("Vortex-Zuordnung fehlgeschlagen.");
        File.WriteAllText(file, "{");
        results.Clear();
        Inspect(data, results);
        if (!results.Any(x => x.Subject == "Vortex") || !results.Any(x => x.Group == "Alternative"))
            throw new InvalidOperationException("Fehlerhaftes Vortex-Manifest.");
    }
}
