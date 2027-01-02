using System.Buffers.Binary;
using System.IO.Compression;
using System.Text;
using System.Text.RegularExpressions;

namespace MatchService;

public record CrashFile(string Name, byte[] Data);

/// <summary>
/// What Unreal's crash client sends: see etc/design/crash-reports.md, and CompressAndSendData in the engine's CrashUpload.cpp, which
/// writes it. Anyone can send anything, so nothing in one is to be trusted.
/// </summary>
/// <param name="SteamId">Whose game it was, by its own account. Null if it doesn't say, as without Steam.</param>
public partial record CrashReport(IReadOnlyList<CrashFile> Files, long? SteamId)
{
	/// <summary>As sent. A real one has about a tenth of this.</summary>
	public const int MaxBytes = 8_000_000;
	/// <summary>A small body can hold a great deal of nothing.</summary>
	public const int MaxUnpackedBytes = 32_000_000;
	const int MaxFiles = 16;
	const int MaxNameLength = 260;

	public const string ContextName = "CrashContext.runtime-xml";
	public const string DumpName = "UEMinidump.dmp";

	/// <summary>The game adds it, for deleting a player's reports: Online/CrashReports.</summary>
	[GeneratedRegex(@"<SteamId>(7656\d{13})</SteamId>", RegexOptions.CultureInvariant)]
	private static partial Regex SteamIdTag();

	[GeneratedRegex(@"\A[A-Za-z0-9_\-][A-Za-z0-9_\-. ]{0,99}\z", RegexOptions.CultureInvariant)]
	private static partial Regex FileName();

	public byte[]? Find(string name) => Files.FirstOrDefault(file => file.Name == name)?.Data;

	/// <summary>The engine writes UTF-16 as soon as there's a letter that isn't ASCII, as in someone's folder.</summary>
	public static string Decode(byte[] text)
	{
		using var reader = new StreamReader(new MemoryStream(text), Encoding.UTF8, detectEncodingFromByteOrderMarks: true);
		return reader.ReadToEnd();
	}

	/// <exception cref="InvalidDataException">It isn't one.</exception>
	public static CrashReport Read(byte[] sent)
	{
		var bytes = Unpack(sent);
		var at = 0;
		ReadOnlySpan<byte> Take(int count)
		{
			if (count < 0 || count > bytes.Length - at)
			{
				throw new InvalidDataException("It ends too early.");
			}
			at += count;
			return bytes.AsSpan(at - count, count);
		}
		int Number() => BinaryPrimitives.ReadInt32LittleEndian(Take(4));
		string Text()
		{
			var length = Number();
			if (length is not (> 0 and <= MaxNameLength))
			{
				throw new InvalidDataException($"A name can't have {length} letters.");
			}
			return Encoding.ASCII.GetString(Take(length)).TrimEnd('\0');
		}

		if (!Take(3).SequenceEqual("CR1"u8))
		{
			throw new InvalidDataException("It isn't from Unreal's crash client.");
		}
		Text(); // The folder it was in on the player's machine, and that with an extension.
		Text();
		if (Number() != bytes.Length)
		{
			throw new InvalidDataException("It isn't as long as it says.");
		}
		var count = Number();
		if (count is not (> 0 and <= MaxFiles))
		{
			throw new InvalidDataException($"It can't have {count} files.");
		}
		var files = new List<CrashFile>();
		for (var index = 0; index < count; ++index)
		{
			if (Number() != index)
			{
				throw new InvalidDataException("Its files aren't in order.");
			}
			var name = Text();
			if (!FileName().IsMatch(name) || files.Any(file => file.Name.Equals(name, StringComparison.OrdinalIgnoreCase)))
			{
				throw new InvalidDataException("A file has a strange name.");
			}
			files.Add(new CrashFile(name, Take(Number()).ToArray()));
		}
		if (at != bytes.Length)
		{
			throw new InvalidDataException("There's more after its files.");
		}
		if (files.Find(file => file.Name == ContextName) is not { } context)
		{
			throw new InvalidDataException($"It has no {ContextName}.");
		}
		var owner = SteamIdTag().Match(Decode(context.Data));
		return new CrashReport(files, owner.Success ? long.Parse(owner.Groups[1].Value) : null);
	}

	static byte[] Unpack(byte[] sent)
	{
		using var unpacked = new MemoryStream();
		using var stream = new ZLibStream(new MemoryStream(sent), CompressionMode.Decompress);
		var buffer = new byte[81920];
		for (int read; (read = stream.Read(buffer)) > 0;)
		{
			if (unpacked.Length + read > MaxUnpackedBytes)
			{
				throw new InvalidDataException("It's too large.");
			}
			unpacked.Write(buffer, 0, read);
		}
		return unpacked.ToArray();
	}
}
