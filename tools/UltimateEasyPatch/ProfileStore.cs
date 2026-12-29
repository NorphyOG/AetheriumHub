using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;

namespace EasyPatch;

public static class ProfileStore
{
    private static readonly string[] Names = { "modlist.txt", "plugins.txt", "loadorder.txt" };
    private const string Folder = "EasyPatchBackups";
    private const int Limit = 16 * 1024 * 1024;
    private sealed record Manifest(string Profile, string[] Before, string[] After);

    private static string DirectoryPath(string value)
    {
        var path = Path.TrimEndingDirectorySeparator(Path.GetFullPath(value));
        for (DirectoryInfo? dir = new DirectoryInfo(path); dir != null; dir = dir.Parent)
            if (!dir.Exists || (dir.Attributes & FileAttributes.ReparsePoint) != 0)
                throw new IOException($"Ungültiger Ordner oder Verknüpfung: {dir.FullName}");
        return path;
    }

    private static byte[] Read(string path, int max = Limit)
    {
        DirectoryPath(Path.GetDirectoryName(path)!);
        if ((File.GetAttributes(path) & (FileAttributes.Directory | FileAttributes.ReparsePoint)) != 0)
            throw new IOException($"Nur reguläre Dateien sind erlaubt: {path}");
        using var stream = File.Open(path, FileMode.Open, FileAccess.Read, FileShare.Read);
        if (stream.Length > max) throw new InvalidDataException($"Datei zu groß: {path}");
        var bytes = new byte[checked((int)stream.Length)];
        stream.ReadExactly(bytes);
        return bytes;
    }

    private static string Hash(byte[] bytes) => Convert.ToHexString(SHA256.HashData(bytes));

    private static void Check(string path, byte[] expected)
    {
        if (!Read(path).AsSpan().SequenceEqual(expected))
            throw new IOException($"Datei geändert. Bitte neu prüfen: {path}");
    }

    private static void WriteNew(string path, byte[] bytes)
    {
        DirectoryPath(Path.GetDirectoryName(path)!);
        using (var stream = new FileStream(path, FileMode.CreateNew, FileAccess.Write, FileShare.None))
        {
            stream.Write(bytes);
            stream.Flush(true);
        }
        Check(path, bytes);
    }

    private static byte[][] Snapshot(Dictionary<string, byte[]> source)
    {
        if (source.Count != Names.Length || source.Keys.Except(Names, StringComparer.Ordinal).Any())
            throw new ArgumentException("Genau modlist.txt, plugins.txt und loadorder.txt erforderlich.");
        return Names.Select(n => source[n] is { Length: <= Limit } data
            ? data.ToArray() : throw new InvalidDataException($"Ungültige Profildatei: {n}")).ToArray();
    }

    private static FileStream Lock(string profile) =>
        new(Path.Combine(profile, ".easy-patch.lock"), FileMode.CreateNew, FileAccess.Write,
            FileShare.None, 1, FileOptions.DeleteOnClose);

    private static void Commit(string profile, string backup, byte[][] before, byte[][] after,
        Action finish, Action<int>? afterReplace = null)
    {
        var changed = new Stack<(int Index, string Previous)>();
        var id = Guid.NewGuid().ToString("N");
        try
        {
            for (int i = 0; i < Names.Length; i++)
                Check(Path.Combine(profile, Names[i]), before[i]);
            for (int i = 0; i < Names.Length; i++)
            {
                if (before[i].AsSpan().SequenceEqual(after[i])) continue;
                var target = Path.Combine(profile, Names[i]);
                var staged = Path.Combine(backup, $"{id}-{i}.new");
                var previous = Path.Combine(backup, $"{id}-{i}.previous");
                WriteNew(staged, after[i]);
                Check(target, before[i]);
                File.Replace(staged, target, previous);
                changed.Push((i, previous));
                Check(previous, before[i]);
                afterReplace?.Invoke(i);
            }
            for (int i = 0; i < Names.Length; i++)
                Check(Path.Combine(profile, Names[i]), after[i]);
            finish();
        }
        catch (Exception cause)
        {
            var failures = new List<Exception> { cause };
            foreach (var (index, previous) in changed)
            {
                try
                {
                    var target = Path.Combine(profile, Names[index]);
                    var original = Read(previous);
                    Check(target, after[index]);
                    File.Replace(previous, target, previous + ".reverted");
                    Check(target, original);
                }
                catch (Exception ex) { failures.Add(ex); }
            }
            var status = failures.Count == 1 ? "Vorgang abgebrochen" : "Rücknahme unvollständig. Profil vor dem Start prüfen";
            throw new IOException($"{status}. {cause.Message} Sicherung: {backup}", new AggregateException(failures));
        }
    }

    public static string Apply(string profile, Dictionary<string, byte[]> before, Dictionary<string, byte[]> after)
    {
        profile = DirectoryPath(profile);
        var old = Snapshot(before);
        var next = Snapshot(after);
        using var gate = Lock(profile);
        for (int i = 0; i < Names.Length; i++)
            Check(Path.Combine(profile, Names[i]), old[i]);
        var parent = DirectoryPath(Directory.CreateDirectory(Path.Combine(profile, Folder)).FullName);
        var backup = DirectoryPath(Directory.CreateDirectory(Path.Combine(parent, $"{DateTime.UtcNow:yyyyMMdd-HHmmss}-{Guid.NewGuid():N}")).FullName);
        for (int i = 0; i < Names.Length; i++)
            WriteNew(Path.Combine(backup, Names[i]), old[i]);
        var manifest = new Manifest(profile, old.Select(Hash).ToArray(), next.Select(Hash).ToArray());
        var json = JsonSerializer.SerializeToUtf8Bytes(manifest);
        WriteNew(Path.Combine(backup, "manifest.json"), json);
        Commit(profile, backup, old, next, () => WriteNew(Path.Combine(backup, "applied.sha256"), Encoding.ASCII.GetBytes(Hash(json))));
        return backup;
    }

    public static void Restore(string profile, string backup)
    {
        profile = DirectoryPath(profile);
        backup = DirectoryPath(backup);
        if (!string.Equals(Path.GetDirectoryName(backup), Path.Combine(profile, Folder), StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException("Sicherung gehört zu einem anderen Profil.");
        using var gate = Lock(profile);
        var json = Read(Path.Combine(backup, "manifest.json"), 256 * 1024);
        Check(Path.Combine(backup, "applied.sha256"), Encoding.ASCII.GetBytes(Hash(json)));
        var manifest = JsonSerializer.Deserialize<Manifest>(json);
        if (manifest == null || !string.Equals(profile, manifest.Profile, StringComparison.OrdinalIgnoreCase) ||
            manifest.Before?.Length != Names.Length || manifest.After?.Length != Names.Length)
            throw new InvalidDataException("Ungültiges Sicherungsmanifest.");
        var original = Names.Select(n => Read(Path.Combine(backup, n))).ToArray();
        var current = Names.Select(n => Read(Path.Combine(profile, n))).ToArray();
        if (!original.Select(Hash).SequenceEqual(manifest.Before))
            throw new InvalidDataException("Die Sicherung wurde verändert.");
        if (!current.Select(Hash).SequenceEqual(manifest.After))
            throw new IOException("Profil wurde nach dem Patch verändert. Keine Dateien überschrieben.");
        Commit(profile, backup, current, original, () => { });
    }

    public static void SelfTest(string temp)
    {
        var profile = Directory.CreateDirectory(Path.Combine(temp, "profile-" + Guid.NewGuid().ToString("N"))).FullName;
        var old = Names.ToDictionary(n => n, n => Encoding.UTF8.GetBytes(n + "\r\n"));
        var next = Names.ToDictionary(n => n, n => Encoding.UTF8.GetBytes(n + "\r\n*Test.esp\r\n"));
        foreach (var n in Names) WriteNew(Path.Combine(profile, n), old[n]);
        static void Reject(Action action)
        {
            try { action(); }
            catch (Exception e) when (e is IOException or InvalidDataException or ArgumentException) { return; }
            throw new InvalidOperationException("Ungültiger Vorgang zugelassen.");
        }
        Reject(() => Apply(profile, next, old));
        Reject(() => Apply(profile, old, new Dictionary<string, byte[]>(next) { ["../unexpected"] = Array.Empty<byte>() }));
        Reject(() => Commit(profile, profile, Snapshot(old), Snapshot(next), () => { }, i =>
        {
            if (i == 1) throw new IOException("Testabbruch");
        }));
        foreach (var n in Names) Check(Path.Combine(profile, n), old[n]);
        var backup = Apply(profile, old, next);
        foreach (var n in Names) Check(Path.Combine(profile, n), next[n]);
        File.AppendAllText(Path.Combine(profile, Names[2]), "external");
        Reject(() => Restore(profile, backup));
        Check(Path.Combine(profile, Names[0]), next[Names[0]]);
        File.WriteAllBytes(Path.Combine(profile, Names[2]), next[Names[2]]);
        Restore(profile, backup);
        foreach (var n in Names) Check(Path.Combine(profile, n), old[n]);
        var corrupt = Apply(profile, old, next);
        File.AppendAllText(Path.Combine(corrupt, Names[1]), "changed");
        Reject(() => Restore(profile, corrupt));
        foreach (var n in Names) Check(Path.Combine(profile, n), next[n]);
    }
}
