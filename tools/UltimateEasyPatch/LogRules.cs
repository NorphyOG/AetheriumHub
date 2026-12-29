using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace EasyPatch;

public static class LogRules
{
    static readonly string[] Names = {
        "skse64.log", "AetheriumHub.log", "DeviousCurses.log", "SKSE-Bridge.log",
        "skse64_loader.log", "SKSEMenuFramework.log", "EngineFixes.log", "OpenAnimationReplacer.log","AutoInputSwitch.log"
    };

    static readonly Regex Dll = new(@"(?:^|[^A-Za-z0-9_.-])([A-Za-z0-9_][A-Za-z0-9_.-]{0,80}\.dll)\b", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant | RegexOptions.NonBacktracking);
    static readonly Regex Blocked = new(@"\b[1-9][0-9]* blocked\b", RegexOptions.IgnoreCase | RegexOptions.NonBacktracking);
    static readonly Regex Version = new(@"Skyrim runtime ([0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,5}(?:\.[0-9]{1,5})?)", RegexOptions.NonBacktracking);

    static bool Has(string line, string term) => line.Contains(term, StringComparison.OrdinalIgnoreCase);

    static string ReadTail(string path)
    {
        using var input = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
        int size = (int)Math.Min(input.Length, 1024 * 1024);
        var buffer = new byte[size];
        long offset = input.Seek(-size, SeekOrigin.End);
        input.ReadExactly(buffer);
        string text = Encoding.UTF8.GetString(buffer);
        if (offset == 0) return text;
        int start = text.IndexOf('\n');
        return start < 0 ? "" : text[(start + 1)..];
    }

    static DateTime HubStart(string log)
    {
        foreach (var line in log.Split('\n').Reverse())
            if (line.Length > 20 && line[0] == '[' && (Has(line, "Aetherium Hub v") || Has(line, "AetheriumHub v")) && Has(line, "loading (SKSE=")
                && DateTime.TryParseExact(line.AsSpan(1, 19), "yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture, DateTimeStyles.AssumeLocal, out var time))
                return time.ToUniversalTime();
        return DateTime.MinValue;
    }

    static DateTime ParseReportTime(string value, string format)
    {
        return DateTime.TryParseExact(value, format, CultureInfo.InvariantCulture, DateTimeStyles.AssumeLocal, out var time)
            ? time.ToUniversalTime() : DateTime.MinValue;
    }

    static void Reports(string folder, DateTime cutoff, DateTime now, HashSet<string> findings)
    {
        foreach (var prefix in new[] { "crash-", "freezedump-" })
        {
            bool crash = prefix == "crash-";
            try
            {
                var candidates = new DirectoryInfo(folder).EnumerateFiles(prefix + "*.log", SearchOption.TopDirectoryOnly)
                    .Take(4096)
                    .Where(f => f.Name.Length == prefix.Length + 23 && (f.Attributes & FileAttributes.ReparsePoint) == 0)
                    .Select(f => (File: f, Time: ParseReportTime(f.Name.Substring(prefix.Length, 19), "yyyy-MM-dd-HH-mm-ss")))
                    .Where(f => f.Time >= cutoff.AddSeconds(-5) && f.Time <= now.AddMinutes(2))
                    .OrderByDescending(f => f.Time).Take(4);
                foreach (var candidate in candidates)
                {
                    using var stream = new FileStream(candidate.File.FullName, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
                    byte[] header = new byte[(int)Math.Min(16384L, stream.Length)];
                    stream.ReadExactly(header);
                    var lines = Encoding.UTF8.GetString(header).TrimStart('\uFEFF').Split('\n').Take(24).Select(x => x.Trim()).ToArray();
                    string label = crash ? "CRASH TIME: " : "TIME: ";
                    string? time = lines.FirstOrDefault(x => x.StartsWith(label, StringComparison.Ordinal));
                    if (time == null || !lines.Any(x => x.StartsWith("CrashLoggerSSE ", StringComparison.Ordinal))) continue;
                    var instant = ParseReportTime(time[label.Length..], "yyyy-MM-dd HH:mm:ss");
                    if (instant < cutoff || instant > now.AddMinutes(2) || (instant - candidate.Time).Duration() > TimeSpan.FromMinutes(1)) continue;
                    string stamp = instant.ToLocalTime().ToString("dd.MM. HH:mm:ss", CultureInfo.InvariantCulture);
                    if (crash)
                    {
                        var line = lines.FirstOrDefault(x => x.StartsWith("Unhandled exception ", StringComparison.Ordinal));
                        if (line == null) continue;
                        var exception = Regex.Match(line, @"^Unhandled exception ""(EXCEPTION_[A-Z0-9_]{1,60})""", RegexOptions.NonBacktracking);
                        var location = Regex.Match(line, @" at 0x[0-9A-Fa-f]+ ([A-Za-z0-9_.-]{1,80}\.(?:dll|exe)\+[A-Fa-f0-9]{1,16})\b",
                            RegexOptions.IgnoreCase | RegexOptions.CultureInvariant | RegexOptions.NonBacktracking);
                        string kind = exception.Success ? exception.Groups[1].Value : "Unbehandelte Ausnahme";
                        string at = location.Success ? $" bei {location.Groups[1].Value}" : "";
                        string function = Has(line, "GetObjectHandlePolicy") ? " (GetObjectHandlePolicy)" : "";
                        string tip = location.Success && location.Groups[1].Value.StartsWith("UDNative.dll+", StringComparison.OrdinalIgnoreCase)
                            ? "Unforgiving Devices, Papyrus und die native oder über SKSE-Bridge geladene DLL im Testprofil prüfen."
                            : "Vollständigen Crashbericht und letzte Änderungen im Testprofil abgleichen.";
                        findings.Add($"Absturz {stamp} · {kind}{at}{function}. Die Fehlerstelle allein belegt keine Ursache. {tip}");
                    }
                    else
                    {
                        var freeze = lines.FirstOrDefault(x => x.StartsWith("FREEZE DUMP (automatic)", StringComparison.OrdinalIgnoreCase));
                        if (freeze == null) continue;
                        var seconds = Regex.Match(freeze, @"for ([0-9]{1,7}) s\b", RegexOptions.NonBacktracking);
                        string duration = seconds.Success ? $" für {seconds.Groups[1].Value} Sekunden" : "";
                        findings.Add($"Automatischer Freeze-Bericht {stamp} · Der Hauptthread reagierte{duration} nicht auf Aufgaben. Ladephase und Datenträger prüfen. Der Bericht allein belegt keinen Absturz.");
                    }
                    break;
                }
            }
            catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
            {
                findings.Add("CrashLogger-Bericht aktuell nicht lesbar. Nach dem Start erneut prüfen.");
            }
        }
    }

    public static IEnumerable<string> Analyze(string logDirectory)
    {
        if (string.IsNullOrWhiteSpace(logDirectory) || !Directory.Exists(logDirectory)) return Array.Empty<string>();
        var now = DateTime.UtcNow;
        var logs = new Dictionary<string, (DateTime Time, string Text)>();
        var findings = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var name in Names)
        {
            try
            {
                var file = new FileInfo(Path.Combine(logDirectory, name));
                if (!file.Exists || (file.Attributes & FileAttributes.ReparsePoint) != 0) continue;
                var stamp = file.LastWriteTimeUtc;
                if (stamp < now.AddHours(-24) || stamp > now.AddMinutes(2)) continue;
                logs[name] = (stamp, ReadTail(file.FullName));
            }
            catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
            {
                findings.Add($"{name} ist nicht lesbar. Nach dem Start erneut prüfen.");
            }
        }
        var newest = logs.Count == 0 ? now : logs.Values.Max(x => x.Time);
        var anchor = logs.TryGetValue("skse64.log", out var skse) ? skse.Time : newest;
        var cutoff = anchor.AddMinutes(-60);
        if (logs.TryGetValue("AetheriumHub.log", out var hub) && hub.Time >= cutoff)
        {
            var start = HubStart(hub.Text);
            if (start > cutoff && start <= hub.Time.AddSeconds(2)) cutoff = start;
        }
        Reports(logDirectory, cutoff > now.AddHours(-24) ? cutoff : now.AddHours(-24), now, findings);
        foreach (var (name, data) in logs)
        {
            if (data.Time < cutoff) continue;
            string text = data.Text;
            if(name=="AutoInputSwitch.log"){
                int begin=text.LastIndexOf("AutoInputSwitch v",StringComparison.OrdinalIgnoreCase);
                if(begin>=0)text=text[begin..];
                var failed=new[]{"MapToUserEvent","IsGamepadConnected"}.Where(h=>Has(text,"Failed to install "+h+" hook")).ToArray();
                if(failed.Length>0)findings.Add("AutoInputSwitch.dll · Eingabe-Hooks fehlgeschlagen ("+string.Join(", ",failed)+"). Bei fehlender Steuerung zuerst Tastatur und Controller getrennt prüfen. In einer Profilkopie Auto Input Switch deaktivieren und neu starten. Vorher Abhängigkeiten prüfen. Eine Erfolgsmeldung des DLL-Laders bestätigt die Hooks nicht.");
                continue;
            }
            if (name == "DeviousCurses.log")
            {
                int begin = text.LastIndexOf("Initializing DeviousCurses", StringComparison.OrdinalIgnoreCase);
                if (begin >= 0) text = text[begin..];
                if (text.LastIndexOf("Devious Curses ESP is not loaded", StringComparison.OrdinalIgnoreCase) >
                    text.LastIndexOf("ESP Loaded.", StringComparison.OrdinalIgnoreCase))
                {
                    string runtime = Version.Match(text).Groups[1].Value;
                    string extra = System.Version.TryParse(runtime, out var game) && game >= new System.Version(1, 6, 1130)
                        ? " Diese Spielversion unterstützt das erweiterte ESL-Format bereits." : "";
                    findings.Add("DeviousCurses.dll findet Devious Curses.esp nicht. Basismod und Master im aktiven MO2-Profil prüfen. Bei Unforgiving Devices den UD-Patch erst nach beiden Hauptmods laden." + extra);
                }
                if (Has(text, "Unable to get translation file"))
                    findings.Add("Devious Curses konnte die Sprachdatei nicht lesen. Übersetzungen im Basispaket und die Priorität der Anbieter in MO2 prüfen.");
                continue;
            }
            string module = "";
            using var reader = new StringReader(text);
            while (findings.Count < 32 && reader.ReadLine() is string line)
            {
                if (line.Length > 4096) continue;
                bool bridge = name == "SKSE-Bridge.log";
                if (bridge && Has(line, "module path:"))
                {
                    module = Dll.Match(line).Groups[1].Value;
                    continue;
                }
                if (bridge && Has(line, "SKSEPlugin_Load returned true"))
                {
                    module = "";
                    continue;
                }
                bool addr = Has(line, "failed to open address library") || Has(line, "failed to load address library") ||
                    ((Has(line, "versionlib-") || Has(line, "version-") || Has(line, "ID table")) &&
                     (Has(line, "not found") || Has(line, "couldn't open") || Has(line, "missing file")));
                bool rejected = Has(line, "incompatible with current version") || Has(line, "reported as incompatible") ||
                    Has(line, "disabled, incompatible") || Has(line, "failed to load plugin") || Has(line, "couldn't load plugin") ||
                    Has(line, "SKSEPlugin_Load returned false") || Has(line, "failed to load correctly");
                bool blocked = bridge && Blocked.IsMatch(line);
                bool fatal = Has(line, "[critical]") || Has(line, "[fatal]");
                if (!(addr || rejected || blocked || fatal)) continue;
                var dll = Dll.Match(line).Groups[1].Value;
                var source = dll.Length > 0 ? dll : bridge && module.Length > 0 ? module : name;
                if (bridge && (blocked || rejected || fatal || addr))
                    findings.Add($"{source} meldet ein Problem in SKSE-Bridge. Native DLL für die Spielversion suchen und doppelte Kopien in Plugins und Legacy prüfen. Experimentelle ShadowVM-Optionen einzeln bewerten.");
                else if (addr)
                    findings.Add($"{source} kann die Adressdaten nicht laden. Spielversion, Address Library und native DLL abgleichen. Nur ausdrücklich unterstützte DLLs mit SKSE-Bridge im Ordner Legacy testen.");
                else if (rejected)
                    findings.Add($"{source} meldet einen Ladefehler. SKSE und Plugin-Version mit der Spielversion abgleichen und die passende DLL im aktiven Profil auswählen.");
                else
                    findings.Add($"{source} meldet einen kritischen Fehler. {name} und den zugehörigen Mod vor dem nächsten Start prüfen.");
            }
        }
        return findings.Take(32).ToArray();
    }

    public static void SelfTest(string temp)
    {
        string folder = Directory.CreateDirectory(Path.Combine(temp, "logrules-" + Guid.NewGuid().ToString("N"))).FullName;
        string dc = Path.Combine(folder, "DeviousCurses.log");
        string bridge = Path.Combine(folder, "SKSE-Bridge.log");
        string skse = Path.Combine(folder, "skse64.log");
        File.WriteAllText(skse, "Threshold.dll REL/ID.h(219): failed to open address library file\nNTRFramework.dll: disabled, incompatible with current version of the game");
        File.WriteAllText(bridge, @"module path: C:\Private\Legacy\GRIP.dll" + "\nSKSEPlugin_Load returned true\nsummary GRIP.dll: 2 ok, 1 warned, 0 blocked, 0 left writable");
        File.WriteAllText(dc, "Skyrim runtime 1.7.104.0\n[critical] Devious Curses ESP is not loaded.");
        var results = Analyze(folder).ToArray();
        if (results.Length != 3 || !results.Any(x => Has(x, "Threshold.dll")) || !results.Any(x => Has(x, "NTRFramework.dll")) ||
            !results.Any(x => Has(x, "ESL-Format"))) throw new InvalidDataException("LogRules Erkennung");
        File.AppendAllText(dc, "\nESP Loaded.");
        File.AppendAllText(bridge, "\nmodule path: C:\\Private\\Legacy\\Test.dll\nSKSEPlugin_Load returned false");
        File.SetLastWriteTimeUtc(skse, DateTime.UtcNow.AddDays(-2));
        var failure = Analyze(folder).Single();
        if (!Has(failure, "Test.dll") || Has(failure, "Private")) throw new InvalidDataException("LogRules Datenschutz");
        File.SetLastWriteTimeUtc(bridge, DateTime.UtcNow.AddHours(-3));
        if (Analyze(folder).Any()) throw new InvalidDataException("LogRules veraltete Hinweise");
        var input=Path.Combine(folder,"AutoInputSwitch.log");
        File.WriteAllText(input,"AutoInputSwitch v1.3.1.0\n[critical] Failed to install MapToUserEvent hook\n[critical] Failed to install IsGamepadConnected hook\nFinished installing hooks");
        var hint=Analyze(folder).Single();
        if(!Has(hint,"MapToUserEvent")||!Has(hint,"IsGamepadConnected"))throw new InvalidDataException("AutoInputSwitch");
        File.AppendAllText(input,"\nAutoInputSwitch v2\nFinished installing hooks");
        if(Analyze(folder).Any())throw new InvalidDataException("AutoInputSwitch stale");
        var now = DateTime.Now;
        var crash = now.AddMinutes(-3);
        var freeze = now.AddMinutes(-6);
        var hub = Path.Combine(folder, "AetheriumHub.log");
        void Start(DateTime time) => File.WriteAllText(hub, $"[{time:yyyy-MM-dd HH:mm:ss}.000] [INFO] AetheriumHub v3.3.1 loading (SKSE=0x02030010)");
        Start(now.AddMinutes(-10));
        File.WriteAllText(Path.Combine(folder, $"crash-{crash.AddSeconds(-1):yyyy-MM-dd-HH-mm-ss}.log"),
            $"CRASH TIME: {crash:yyyy-MM-dd HH:mm:ss}\nCrashLoggerSSE v1-29-3-0\nUnhandled exception \"EXCEPTION_ACCESS_VIOLATION\" at 0x7FFC7650D749 UDNative.dll+01CD749\tmov rax | D:\\Private\\GetObjectHandlePolicy(void)\n[1] Other.dll+123");
        File.WriteAllText(Path.Combine(folder, $"freezedump-{freeze:yyyy-MM-dd-HH-mm-ss}.log"),
            $"THREAD DUMP (Automatic Freeze Detection)\nTIME: {freeze:yyyy-MM-dd HH:mm:ss}\nCrashLoggerSSE v1-29-3-0\nFREEZE DUMP (automatic): the main thread (id 0) has not run a queued task for 252 s");
        results = Analyze(folder).ToArray();
        if (results.Length != 2 || !results.Any(x => Has(x, "UDNative.dll+01CD749") && Has(x, "GetObjectHandlePolicy") && Has(x, "EXCEPTION_ACCESS_VIOLATION"))
            || !results.Any(x => Has(x, "252 Sekunden")) || results.Any(x => Has(x, "Private") || Has(x, "Other.dll")))
            throw new InvalidDataException("LogRules CrashLogger");
        Start(now.AddMinutes(-1));
        if (Analyze(folder).Any()) throw new InvalidDataException("LogRules ältere Spielsitzung");
    }
}
