using System;
using System.Collections.Generic;
using System.Linq;

namespace EasyPatch;

public static class Recommendations
{
    private sealed record Pair(int BaseId, string BaseName, string Original, int TargetId, string Target, string Variant, string Advice);

    private static readonly Pair[] Pairs =
    [
        new(11669, "Mfg Fix", "MfgFix.dll", 133568, "Mfg Fix NG", "MfgFix.dll",
            "Für die NG-Variante die Originaldateien nach Anleitung überschreiben lassen. MCM-Zusatz separat prüfen."),
        new(78146, "Behavior Data Injector", "BehaviorDataInjector.dll", 78159, "Behavior Data Injector Universal Support", "BehaviorDataInjector.dll",
            "Das Original bleibt erforderlich. Universal Support bei passender Version in MO2 die DLL überschreiben lassen."),
        new(72014, "SCAR", "SCAR.dll", 77285, "SCAR AE Support", "SCAR.dll",
            "Basisanimationen und Verhaltensdateien behalten. Vor der Wahl der DLL die unterstützten Spielversionen abgleichen."),
        new(59596, "Crash Logger", "CrashLogger.dll", 59818, "Crash Logger SSE AE VR – PDB support", "CrashLogger.dll",
            "Nur einen passenden Crash Logger laden. Die PDB-Dateien liefern allein keinen Logger."),
        new(33746, "Dynamic Animation Replacer", "DynamicAnimationReplacer.dll", 92109, "Open Animation Replacer", "OpenAnimationReplacer.dll",
            "Animationen und Bedingungen vor der Umstellung prüfen. Beide Replacer nicht gleichzeitig laden."),
        new(24858, "ConsoleUtilSSE", "ConsoleUtilSSE.dll", 76649, "ConsoleUtilSSE NG", "ConsoleUtilSSE.dll",
            "Die von deinen Skripten benötigte API prüfen und genau eine passende ConsoleUtil-DLL laden.")
    ];

    public static void Inspect(List<Finding> items, Dictionary<string, List<string>> dlls)
    {
        var catalog = items.Where(x => x.Level == "Info" && x.Detail.StartsWith("Installiert ", StringComparison.Ordinal)
            && x.Subject.StartsWith("[Nexus ", StringComparison.Ordinal)).ToArray();
        if (catalog.Length == 0) return;
        var ci = StringComparer.OrdinalIgnoreCase;
        List<string> Providers(string key) => dlls.FirstOrDefault(x => ci.Equals(x.Key, key)).Value ?? [];
        HashSet<string> Folders(int id)
        {
            string prefix = $"[Nexus {id}] ";
            return catalog.Where(x => x.Subject.StartsWith(prefix, StringComparison.Ordinal))
                .Select(x => x.Subject[prefix.Length..]).ToHashSet(ci);
        }

        foreach (var pair in Pairs)
        {
            var oldFolders = Folders(pair.BaseId);
            var targetFolders = Folders(pair.TargetId);
            if (oldFolders.Count == 0 && targetFolders.Count == 0) continue;
            var oldList = Providers(pair.Original);
            var targetList = Providers(pair.Variant);
            bool original = oldList.Any(oldFolders.Contains);
            bool variant = targetList.Any(targetFolders.Contains);
            if (!original && !variant) continue;
            bool separate = !ci.Equals(pair.Original, pair.Variant);
            bool wins = variant && targetFolders.Contains(targetList[0]);
            bool both = separate && oldList.Count > 0 && variant;
            bool baseMissing = pair.BaseId == 78146 && variant && oldFolders.Count == 0;
            string subject = $"[Nexus {pair.TargetId}] {pair.Target}";
            string status;
            if (baseMissing)
            {
                subject = $"[Nexus {pair.BaseId}] {pair.BaseName}";
                status = $"{pair.Target} ist vorhanden. Die Basis ist in den aktiven MO2-Metadaten nicht belegt.";
            }
            else if (!variant)
                status = targetFolders.Count == 0
                    ? $"Alternative für {pair.BaseName} [Nexus {pair.BaseId}]. Im aktiven Profil nicht über Metadaten erkannt."
                    : $"Metadaten für {pair.Target} gefunden. Keine zugehörige native {pair.Variant} erkannt. Zusatzdateien und Legacy prüfen.";
            else if (both)
                status = "Beide DLL-Namen sind aktiv. Die MO2-Priorität verhindert keine parallele Ladung verschiedener Dateien.";
            else if (!wins)
                status = $"{pair.Target} ist vorhanden. Ein anderer Anbieter gewinnt den Dateikonflikt.";
            else
                status = $"{pair.Target} ist vorhanden und hat Vorrang. Kein weiterer Download vorgeschlagen.";

            var orders = new List<string>();
            void Show(string file, List<string> providers)
            {
                if (providers.Count == 0) return;
                string names = string.Join(" → ", providers.Take(4));
                if (providers.Count > 4) names += $" (+{providers.Count - 4})";
                orders.Add($"{file} · Vorrang zuerst · {names}");
            }
            Show(pair.Original, oldList);
            if (separate) Show(pair.Variant, targetList);
            string detail = status + Environment.NewLine + string.Join(Environment.NewLine, orders);
            string action = pair.Advice + " Kompatibilität mit deiner Runtime vorab auf der Modseite prüfen.";
            items.Add(new Finding(wins && !both && !baseMissing ? "Info" : "Hinweis", subject, detail, action,"Alternative"));
        }
    }

    public static void SelfTest(string temp)
    {
        static Finding Entry(int id, string name) => new("Info", $"[Nexus {id}] {name}", "Installiert 1.0", "");
        foreach (var pair in Pairs)
        {
            var findings = new List<Finding> { Entry(pair.BaseId, "Basis") };
            var providers = new Dictionary<string, List<string>>(StringComparer.OrdinalIgnoreCase) { [pair.Original] = ["Basis"] };
            Inspect(findings, providers);
            if (findings.Count != 2 || findings[^1].Level != "Hinweis" || !findings[^1].Subject.Contains($"[Nexus {pair.TargetId}]"))
                throw new InvalidOperationException("Empfehlung fehlt.");
            findings = [Entry(pair.BaseId, "Basis"), Entry(pair.TargetId, "Neu")];
            providers[pair.Variant] = pair.Original == pair.Variant ? ["Neu", "Basis"] : ["Neu"];
            Inspect(findings, providers);
            if (findings.Count != 3 || findings[^1].Level != (pair.Original == pair.Variant ? "Info" : "Hinweis"))
                throw new InvalidOperationException("Anbieterpriorität fehlerhaft.");
            if (pair.Original == pair.Variant)
            {
                providers[pair.Variant].Reverse();
                findings.RemoveAt(2);
                Inspect(findings, providers);
                if (findings[^1].Level != "Hinweis" || !findings[^1].Detail.Contains("Basis → Neu"))
                    throw new InvalidOperationException("Falscher Vorrang wurde übersehen.");
            }
        }
        List<Finding> extras = [Entry(59818, "PDBs"), Entry(11669, "MCM")];
        Inspect(extras, new());
        if (extras.Count != 2) throw new InvalidOperationException("Zusatzdateien als Anbieter erkannt.");
    }
}
