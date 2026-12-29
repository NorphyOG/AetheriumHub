using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace EasyPatch;

public static class PluginHeader
{
    private static readonly UTF8Encoding StrictUtf8 = new(false, true);
    private static readonly HashSet<string> Extensions = new(StringComparer.OrdinalIgnoreCase) { ".esm", ".esp", ".esl" };

    public static string[] Masters(string path)
    {
        using var file = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read, 4096, FileOptions.SequentialScan);
        Span<byte> header = stackalloc byte[24];
        try
        {
            file.ReadExactly(header);
            uint size = BinaryPrimitives.ReadUInt32LittleEndian(header[4..]);
            uint flags = BinaryPrimitives.ReadUInt32LittleEndian(header[8..]);
            if (!header[..4].SequenceEqual("TES4"u8) || size is < 18 or > 16 * 1024 * 1024 ||
                size > file.Length - header.Length || (flags & 0x40000) != 0)
                throw new InvalidDataException("Ungültiger oder nicht unterstützter TES4-Kopf.");
            var data = new byte[(int)size];
            file.ReadExactly(data);
            return Parse(data);
        }
        catch (EndOfStreamException ex)
        {
            throw new InvalidDataException("TES4-Kopf abgeschnitten.", ex);
        }
    }

    private static string[] Parse(ReadOnlySpan<byte> data)
    {
        var result = new List<string>();
        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        bool first = true;
        uint? extended = null;
        while (!data.IsEmpty)
        {
            if (data.Length < 6)
                throw new InvalidDataException("Unvollständiger TES4-Untereintrag.");
            var tag = data[..4];
            uint size = extended ?? BinaryPrimitives.ReadUInt16LittleEndian(data[4..]);
            data = data[6..];
            if (size > data.Length)
                throw new InvalidDataException("Untereintrag überschreitet TES4-Grenze.");
            var payload = data[..(int)size];
            data = data[(int)size..];
            if (first != tag.SequenceEqual("HEDR"u8) || (first && size != 12))
                throw new InvalidDataException("Fehlender, doppelter oder ungültiger HEDR-Eintrag.");
            first = false;
            if (tag.SequenceEqual("XXXX"u8))
            {
                if (extended.HasValue || size != 4)
                    throw new InvalidDataException("Ungültige XXXX-Längenangabe.");
                extended = BinaryPrimitives.ReadUInt32LittleEndian(payload);
                continue;
            }
            extended = null;
            if (!tag.SequenceEqual("MAST"u8)) continue;
            var name = DecodeMaster(payload);
            if (result.Count >= 255 || !seen.Add(name))
                throw new InvalidDataException("Doppelter Master oder zu viele Master.");
            result.Add(name);
        }
        if (extended.HasValue)
            throw new InvalidDataException("Verwaiste XXXX-Längenangabe.");
        return result.ToArray();
    }

    private static string DecodeMaster(ReadOnlySpan<byte> bytes)
    {
        if (bytes.Length is < 6 or > 1021 || bytes[^1] != 0)
            throw new InvalidDataException("Ungültige MAST-Zeichenfolge.");
        string name;
        try { name = StrictUtf8.GetString(bytes[..^1]); }
        catch (DecoderFallbackException)
        {
            name = CodePagesEncodingProvider.Instance.GetEncoding(1252)!.GetString(bytes[..^1]);
        }
        var device = name.Split('.')[0].TrimEnd().ToUpperInvariant();
        if (name.Length > 255 || name.Trim() != name || name.Any(char.IsControl) ||
            name.IndexOfAny("<>:\"/\\|?*".ToCharArray()) >= 0 || !Extensions.Contains(Path.GetExtension(name)) ||
            string.IsNullOrWhiteSpace(Path.GetFileNameWithoutExtension(name).Trim('.')) ||
            device is "CON" or "PRN" or "AUX" or "NUL" or "CONIN$" or "CONOUT$" ||
            (device.Length == 4 && (device.StartsWith("COM", StringComparison.Ordinal) ||
             device.StartsWith("LPT", StringComparison.Ordinal)) && "0123456789¹²³".Contains(device[3])))
            throw new InvalidDataException("Unsicherer Master-Dateiname.");
        return name;
    }

    public static void SelfTest(string temp)
    {
        var dir = Directory.CreateDirectory(Path.Combine(temp, "headers-" + Guid.NewGuid().ToString("N")));
        var path = Path.Combine(dir.FullName, "Fixture.esp");
        static byte[] Sub(string tag, byte[] payload, ushort? size = null)
        {
            using var stream = new MemoryStream();
            using var writer = new BinaryWriter(stream);
            writer.Write(Encoding.ASCII.GetBytes(tag));
            writer.Write(size ?? checked((ushort)payload.Length));
            writer.Write(payload);
            return stream.ToArray();
        }
        static byte[] Master(string name) => Sub("MAST", Encoding.UTF8.GetBytes(name + "\0"));
        static byte[] Record(params byte[][] segments)
        {
            var body = segments.SelectMany(s => s).ToArray();
            var header = new byte[24];
            "TES4"u8.CopyTo(header);
            BinaryPrimitives.WriteInt32LittleEndian(header.AsSpan(4), body.Length);
            return header.Concat(body).ToArray();
        }
        void Reject(byte[] data)
        {
            File.WriteAllBytes(path, data);
            try { Masters(path); }
            catch (InvalidDataException) { return; }
            throw new InvalidOperationException("Defekter TES4-Kopf wurde akzeptiert.");
        }
        var hedr = Sub("HEDR", new byte[12]);
        var xxxx = Sub("XXXX", new byte[] { 0, 0, 1, 0 });
        var sample = Record(hedr, Master("Skyrim.esm"), Sub("DATA", new byte[8]), xxxx,
            Sub("ONAM", new byte[65536], 0), Master("Devious Curses.esp"), Master("Frost.esl"));
        File.WriteAllBytes(path, sample);
        if (!Masters(path).SequenceEqual(new[] { "Skyrim.esm", "Devious Curses.esp", "Frost.esl" }))
            throw new InvalidOperationException("Fehler in der Master-Reihenfolge.");
        Reject(sample[..20]);
        Reject(sample[..^1]);
        Reject(Record(hedr, xxxx));
        Reject(Record(hedr, xxxx, Sub("ONAM", new byte[2])));
        Reject(Record(hedr, Sub("MAST", "Foo.esp"u8.ToArray())));
        Reject(Record(hedr, Master("X.esm"), Master("x.ESM")));
        Reject(Record(hedr, hedr));
        Reject(Record(hedr, new byte[5]));
        foreach (var name in new[] { "../X.esp", @"..\X.esp", "C:X.esp", "X\0Y.esp", "NUL.esm", "bad.dll", ".esp" })
            Reject(Record(hedr, Master(name)));
    }
}
