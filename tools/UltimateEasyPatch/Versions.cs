using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Http;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace EasyPatch;

public sealed class Versions
{
    private sealed record Installed(int Id, string Subject, string Version, bool Extra);
    private sealed record Checked(string Version, DateTimeOffset Until);
    private readonly List<Installed> installed = new();
#if PRIVATE_ONLINE
    private static readonly Dictionary<int, Checked> Cache = new();
    private static readonly HttpClient Api = new(new HttpClientHandler { AllowAutoRedirect = false, UseCookies = false })
    {
        Timeout = TimeSpan.FromSeconds(8),
        MaxResponseContentBufferSize = 1024 * 1024
    };
    private static DateTimeOffset resume;
    private const int Batch = 20;
#endif

    private static bool Has(string text, string pattern) =>
        Regex.IsMatch(text, @"(?:^|[^a-z0-9])(?:" + pattern + @")(?=$|[^a-z0-9])",
            RegexOptions.IgnoreCase | RegexOptions.CultureInvariant, TimeSpan.FromMilliseconds(100));

    private static string Clean(string value) =>
        new(value.Where(c => !char.IsControl(c) && CharUnicodeInfo.GetUnicodeCategory(c) != UnicodeCategory.Format).Take(80).ToArray());

    private static int[]? Numbers(string text)
    {
        if (text.Length > 64) return null;
        if (text.StartsWith("v", StringComparison.OrdinalIgnoreCase)) text = text[1..];
        string[] fields = text.Split('.');
        if (fields.Length > 8) return null;
        var result = new int[8];
        for (int i = 0; i < fields.Length; ++i)
            if (!int.TryParse(fields[i], NumberStyles.None, CultureInfo.InvariantCulture, out result[i])) return null;
        return result;
    }

    private static void Compare(Installed mod, string remote, string origin, List<Finding> items)
    {
        if (remote.Length == 0 || mod.Version.Equals(remote, StringComparison.OrdinalIgnoreCase)) return;
        var local = Numbers(mod.Version);
        var other = Numbers(remote);
        if (local != null && other != null && other.AsSpan().SequenceCompareTo(local) <= 0) return;
        var likely = local != null && other != null && !mod.Extra;
        items.Add(new Finding(likely ? "Hinweis" : "Info", mod.Subject,
            $"Lokal {Clean(mod.Version)} · {origin} {Clean(remote)}",
            likely ? "Mögliches Update. Vor dem Wechsel Dateivariante und Spielversion prüfen."
                   : "Versionen oder Zusatzdateien manuell vergleichen. Die Seitenversion kann abweichen.",likely?"Update":"Vergleich"));
    }

    private static Dictionary<string, string> ReadMeta(string path)
    {
        var values = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        if ((File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0) throw new InvalidDataException();
        using var file = File.Open(path, FileMode.Open, FileAccess.Read, FileShare.Read);
        if (file.Length > 2 * 1024 * 1024) throw new InvalidDataException();
        using var reader = new StreamReader(file, Encoding.UTF8, true);
        var general = true;
        while (reader.ReadLine() is { } line)
        {
            line = line.Trim();
            if (line.StartsWith('['))
            {
                general = line.Equals("[General]", StringComparison.OrdinalIgnoreCase);
                continue;
            }
            int equals = line.IndexOf('=');
            if (!general || equals < 1) continue;
            var key = line[..equals].Trim().ToLowerInvariant();
            if (key is not ("gamename" or "repository" or "modid" or "version" or "newestversion")) continue;
            if (!values.TryAdd(key, line[(equals + 1)..].Trim().Trim('"'))) throw new InvalidDataException();
        }
        return values;
    }

    public void Inspect(string folder, string[] dllNames, List<Finding> items)
    {
        string name = new DirectoryInfo(folder).Name;
        var path = Path.Combine(folder, "meta.ini");
        Dictionary<string, string> meta = new();
        if (File.Exists(path))
        {
            try { meta = ReadMeta(path); }
            catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or InvalidDataException)
            {
                items.Add(new Finding("Hinweis", name, "meta.ini nicht eindeutig lesbar.", "MO2-Metadaten prüfen."));
            }
        }
        var game = meta.GetValueOrDefault("gamename", "");
        var repo = meta.GetValueOrDefault("repository", "");
        var version = meta.GetValueOrDefault("version", "");
        var newest = meta.GetValueOrDefault("newestversion", "");
        int id = 0;
        if ((game.Equals("SkyrimSE", StringComparison.OrdinalIgnoreCase) || game.Equals("skyrimspecialedition", StringComparison.OrdinalIgnoreCase))
            && repo.Equals("Nexus", StringComparison.OrdinalIgnoreCase))
            int.TryParse(meta.GetValueOrDefault("modid"), NumberStyles.None, CultureInfo.InvariantCulture, out id);
        string subject = id > 0 ? $"[Nexus {id}] {name}" : name;
        bool extra = Has(name, @"add[ _-]?on|patch(?:es)?|translation|optional|hotfix|symbols?|pdb|übersetzung");
        var dlls = dllNames.Where(f => f.EndsWith(".dll", StringComparison.OrdinalIgnoreCase)).Select(f => Path.GetFileNameWithoutExtension(f)).ToArray();
        bool symbols = dlls.Length == 0 && (Has(name, "pdb|symbols?") || dllNames.Any(f => f.EndsWith(".pdb", StringComparison.OrdinalIgnoreCase)));
        var entry = new Installed(id, subject, version, extra || symbols);
        if (id > 0)
        {
            installed.Add(entry);
            items.Add(new Finding("Info", subject,
                "Installiert " + (version.Length == 0 ? "ohne Versionsangabe" : Clean(version)),
                symbols ? "Debugsymbole sind kein Laufzeit-Plugin." : extra ? "Zusatzdatei getrennt vom Hauptpaket prüfen." : "Zuordnung laut MO2-Metadaten."));
#if PRIVATE_ONLINE
            lock(Cache){
                if(Cache.TryGetValue(id,out var hit)&&hit.Until>DateTimeOffset.UtcNow&&hit.Version.Length>0)
                    Compare(entry,hit.Version,"Nexus",items);
                else Compare(entry, newest, "MO2-Cache", items);
            }
#else
            Compare(entry,newest,"MO2-Cache",items);
#endif
        }
        if (symbols || dlls.Length == 0 || extra) return;
        bool classic = Has(name, @"oldrim|skyrim[ _-]?le|1[._]5[._]97") || game.Equals("Skyrim", StringComparison.OrdinalIgnoreCase);
        bool ng = Has(name, "ng|next[ _-]?gen") || dlls.Any(d => d is { Length: > 2 } && d.EndsWith("NG", StringComparison.Ordinal));
        if (classic || ng)
            items.Add(new Finding(classic ? "Hinweis" : "Info", subject,
                classic ? "Mögliche ältere SKSE-Variante." : "Mögliche NG-Variante.",
                "Namenshinweis. Die Kompatibilität der DLL mit deiner Runtime separat prüfen.","Generation"));
    }

#if PRIVATE_ONLINE
    private static TimeSpan Retry(HttpResponseMessage response)
    {
        var retry = response.Headers.RetryAfter;
        var duration = retry?.Delta ?? retry?.Date - DateTimeOffset.UtcNow ?? TimeSpan.FromMinutes(60);
        return duration < TimeSpan.FromMinutes(1) ? TimeSpan.FromMinutes(1) : duration;
    }

    private static bool Exhausted(HttpResponseMessage response, string header) =>
        response.Headers.TryGetValues(header, out var values) && values.Any(v => v.Trim() == "0");

    public void Online(List<Finding> items,HashSet<string> priority,HashSet<string> verified)
    {
        var key = Environment.GetEnvironmentVariable("NEXUS_API_KEY")?.Trim();
        if (string.IsNullOrEmpty(key) || key.Length > 4096 || key.Any(c => c < 33 || c > 126))
        {
            items.Add(new Finding("Hinweis", "Nexus", "Kein gültiger API-Schlüssel verfügbar.", "NEXUS_API_KEY lokal setzen und die Anwendung neu starten."));
            return;
        }
        lock (Cache)
        {
            int sent = 0;
            var groups = installed.OrderByDescending(x=>priority.Contains(x.Subject)).GroupBy(x => x.Id).ToArray();
            var deadline = DateTimeOffset.UtcNow.AddSeconds(35);
            foreach (var group in groups)
            {
                if (!Cache.TryGetValue(group.Key, out var result) || result.Until <= DateTimeOffset.UtcNow)
                {
                    if (sent >= Batch || DateTimeOffset.UtcNow < resume || DateTimeOffset.UtcNow >= deadline) continue;
                    sent++;
                    try
                    {
                        using var request = new HttpRequestMessage(HttpMethod.Get,
                            $"https://api.nexusmods.com/v1/games/skyrimspecialedition/mods/{group.Key}.json");
                        request.Headers.Add("apikey", key);
                        request.Headers.Add("Application-Name", "Ultimate Easy Patch");
                        request.Headers.Add("Application-Version", typeof(Versions).Assembly.GetName().Version!.ToString());
                        request.Headers.Accept.ParseAdd("application/json");
                        using var response = Api.Send(request, HttpCompletionOption.ResponseContentRead);
                        if (response.StatusCode == HttpStatusCode.TooManyRequests)
                        {
                            resume = DateTimeOffset.UtcNow + Retry(response);
                            continue;
                        }
                        if (Exhausted(response, "x-rl-hourly-remaining"))
                            resume = DateTimeOffset.UtcNow.AddHours(1);
                        if (!response.IsSuccessStatusCode)
                        {
                            items.Add(new Finding("Hinweis", group.First().Subject, $"Nexus HTTP {(int)response.StatusCode}.",
                                "Zugriff und Verfügbarkeit prüfen."));
                            if (response.StatusCode is HttpStatusCode.NotFound or HttpStatusCode.Gone)
                                Cache[group.Key] = new Checked("", DateTimeOffset.UtcNow.AddMinutes(30));
                            else deadline=DateTimeOffset.MinValue;
                            continue;
                        }
                        using var doc = JsonDocument.Parse(response.Content.ReadAsStream());
                        var root = doc.RootElement;
                        if (root.ValueKind != JsonValueKind.Object || !root.TryGetProperty("version", out var value) ||
                            value.ValueKind != JsonValueKind.String || value.GetString() is not { Length: > 0 and <= 80 } latest)
                        {
                            items.Add(new Finding("Hinweis", group.First().Subject, "Nexus liefert keine lesbare Versionsnummer.", "Dateiliste manuell prüfen."));
                            Cache[group.Key] = new Checked("", DateTimeOffset.UtcNow.AddMinutes(30));
                            continue;
                        }
                        result = new Checked(latest, DateTimeOffset.UtcNow.AddHours(6));
                        Cache[group.Key] = result;
                    }
                    catch (Exception e) when (e is IOException or HttpRequestException or OperationCanceledException or JsonException or FormatException or ArgumentException)
                    {
                        items.Add(new Finding("Hinweis", group.First().Subject, "Nexus-Abfrage unterbrochen.", "Netzwerk und API-Zugriff prüfen."));
                        deadline=DateTimeOffset.MinValue;
                        continue;
                    }
                }
                if(result.Version.Length>0)foreach (var mod in group){
                    verified.Add(mod.Subject);
                    Compare(mod, result.Version, "Nexus", items);
                }
            }
            int ready = groups.Count(g => Cache.TryGetValue(g.Key, out var item) && item.Until > DateTimeOffset.UtcNow && item.Version.Length > 0);
            items.Add(new Finding("Info", "Nexus", $"{ready} von {groups.Length} Seitenversionen verfügbar. {sent} Abfragen.",
                resume > DateTimeOffset.UtcNow ? $"Abfragelimit erreicht. Pause bis {resume.LocalDateTime:g}."
                : ready < groups.Length ? "Erneut prüfen für die nächste Gruppe." : "Versionsdaten bleiben sechs Stunden in dieser Sitzung verfügbar."));
        }
    }

#endif
    public static void SelfTest(string temp)
    {
        var dir = Directory.CreateDirectory(Path.Combine(temp, "Fixture-NG-" + Guid.NewGuid().ToString("N")));
        var metadata = Path.Combine(dir.FullName, "meta.ini");
        const string data = "[General]\nmodid=1234\nrepository=Nexus\ngameName=SkyrimSE\nversion=1.2\nnewestVersion=1.10\n[Other]\nmodid=99";
        File.WriteAllText(metadata, data);
        var probe = new Versions();
        var findings = new List<Finding>();
        probe.Inspect(dir.FullName, new[] { "FixtureNG.dll" }, findings);
        if (probe.installed.Count != 1 || !findings.Any(f => f.Level == "Hinweis" && f.Subject.Contains("[Nexus 1234]")) ||
            !findings.Any(f => f.Detail.Contains("NG-Variante"))) throw new InvalidOperationException("Versionsvergleich fehlgeschlagen.");
        File.WriteAllText(metadata, data.Replace("SkyrimSE", "Skyrim"));
        findings.Clear();
        probe.Inspect(dir.FullName, new[] { "Fixture.pdb" }, findings);
        if (probe.installed.Count != 1 || findings.Count != 0) throw new InvalidOperationException("Falsche Nexus-Zuordnung.");
        File.WriteAllText(metadata,data);
#if PRIVATE_ONLINE
        Cache[1234]=new Checked("1.2",DateTimeOffset.UtcNow.AddMinutes(2));
        try {
            new Versions().Inspect(dir.FullName,["Test.dll"],findings);
            if(findings.Any(f=>f.Group=="Update"))throw new InvalidOperationException("Online-Version muss Vorrang haben.");
        } finally { Cache.Remove(1234); }
#endif
    }
}
