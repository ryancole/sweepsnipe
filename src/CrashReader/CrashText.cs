using System.Buffers.Binary;
using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;
using System.Xml;
using System.Xml.Linq;
using MatchService;

namespace CrashReader;

/// <param name="Module">A program or library, without its extension.</param>
/// <param name="Offset">From where it was loaded.</param>
public record StackFrame(string Module, ulong Offset);

/// <summary>Makes a report readable. Anyone can have sent it, so nothing in it reaches the screen or a path as it is.</summary>
public static partial class CrashText
{
	[GeneratedRegex(@"^\s*(\S+)\s+0x([0-9a-fA-F]{1,16}) \+ ([0-9a-fA-F]{1,16})\s*$", RegexOptions.CultureInvariant)]
	private static partial Regex Frame();

	/// <summary>What SymbolStore.KeepServer gave. It becomes part of a path.</summary>
	[GeneratedRegex(@"\A[0-9a-f]{32}\z", RegexOptions.CultureInvariant)]
	private static partial Regex ServerBuild();

	public static XDocument ReadContext(CrashReport report)
	{
		try
		{
			var settings = new XmlReaderSettings { DtdProcessing = DtdProcessing.Prohibit, XmlResolver = null, CheckCharacters = false };
			using var reader = XmlReader.Create(new StringReader(CrashReport.Decode(report.Find(CrashReport.ContextName)!)), settings);
			return XDocument.Load(reader);
		}
		catch (XmlException error)
		{
			throw new InvalidDataException($"Its {CrashReport.ContextName} can't be read: {error.Message}");
		}
	}

	public static string Get(XDocument context, string name) => context.Descendants(name).FirstOrDefault()?.Value.Trim() ?? "";

	/// <summary>Of the thread that crashed, innermost first.</summary>
	public static IReadOnlyList<StackFrame> ReadStack(XDocument context)
	{
		var frames = new List<StackFrame>();
		foreach (var line in Get(context, "PCallStack").Split('\n'))
		{
			if (Frame().Match(line) is { Success: true } match)
			{
				frames.Add(new StackFrame(match.Groups[1].Value, ulong.Parse(match.Groups[3].Value, NumberStyles.HexNumber, CultureInfo.InvariantCulture)));
			}
		}
		return frames;
	}

	/// <summary>Which builds of what were loaded, from the minidump: https://learn.microsoft.com/windows/win32/api/minidumpapiset</summary>
	public static IReadOnlyDictionary<string, BuildId> ReadModules(byte[] dump)
	{
		ReadOnlySpan<byte> At(long start, int count) => start >= 0 && count >= 0 && start + count <= dump.Length
			? dump.AsSpan((int)start, count) : throw new InvalidDataException("Its minidump is damaged.");
		uint Number(long start) => BinaryPrimitives.ReadUInt32LittleEndian(At(start, 4));

		const uint ModuleList = 4;
		const int ModuleSize = 108, MaxModules = 2000;
		if (!At(0, 4).SequenceEqual("MDMP"u8))
		{
			throw new InvalidDataException("Its minidump isn't one.");
		}
		var modules = new Dictionary<string, BuildId>(StringComparer.OrdinalIgnoreCase);
		var (streams, directory) = (Math.Min(Number(8), 1000), Number(12));
		for (var stream = 0; stream < streams; ++stream)
		{
			if (Number(directory + stream * 12L) != ModuleList)
			{
				continue;
			}
			long list = Number(directory + stream * 12L + 8);
			for (long index = 0, count = Math.Min(Number(list), MaxModules); index < count; ++index)
			{
				var module = list + 4 + index * ModuleSize;
				var (size, record) = (Number(module + 76), Number(module + 80));
				long name = Number(module + 20);
				if (size < 24 || !At(record, 4).SequenceEqual("RSDS"u8))
				{
					continue; // It doesn't say.
				}
				var path = Encoding.Unicode.GetString(At(name + 4, (int)Math.Min(Number(name), 2000)));
				modules[Path.GetFileNameWithoutExtension(path[(path.LastIndexOf('\\') + 1)..])] = new BuildId(new Guid(At(record + 4, 16)), (int)Number(record + 20));
			}
		}
		return modules;
	}

	/// <summary>Without what could do something to a terminal.</summary>
	public static string Clean(string text, int most = 2000)
	{
		var clean = new StringBuilder();
		foreach (var letter in text.Length > most ? text[..most] + "..." : text)
		{
			clean.Append(letter is '\n' || !char.IsControl(letter) && char.GetUnicodeCategory(letter) is not UnicodeCategory.Format ? letter : ' ');
		}
		return clean.ToString().Trim();
	}

	public static string Describe(CrashReport report, SymbolStore symbols, string unpackInto)
	{
		var context = ReadContext(report);
		var text = new StringBuilder();
		void Line(string name, string value)
		{
			if (value.Length > 0)
			{
				text.AppendLine($"{name,-10}{Clean(value).ReplaceLineEndings("\n          ")}");
			}
		}

		var modules = report.Find(CrashReport.DumpName) is { } dump
			? ReadModules(dump).ToDictionary(module => module.Key, module => module.Value.ToString(), StringComparer.OrdinalIgnoreCase) : new(StringComparer.OrdinalIgnoreCase);
		var stack = ReadStack(context);
		if (ServerBuild().IsMatch(Get(context, "ServerBuild")))
		{
			foreach (var frame in stack.Where(frame => frame.Module.StartsWith("SweepSnipeServer", StringComparison.Ordinal)))
			{
				modules[frame.Module] = Get(context, "ServerBuild");
			}
		}
		var open = new Dictionary<string, ISymbols>(StringComparer.OrdinalIgnoreCase);
		try
		{
			var builds = new List<string>();
			var missing = new List<string>();
			foreach (var name in stack.Select(frame => frame.Module).Distinct(StringComparer.OrdinalIgnoreCase).Where(modules.ContainsKey))
			{
				if (symbols.Find(modules[name]) is { Count: > 0 } kept)
				{
					open[name] = SymbolStore.Open(kept[0], unpackInto);
					builds.Add($"{string.Join(" or ", kept.Select(build => build.Build.Commit))} ({kept[0].Build.Configuration})");
				}
				else if (name.StartsWith("SweepSnipe", StringComparison.OrdinalIgnoreCase))
				{
					missing.Add($"{name} {modules[name]}");
				}
			}

			Line("Error", Get(context, "ErrorMessage"));
			Line("Kind", Get(context, "CrashType"));
			Line("Build", builds.Count > 0 ? string.Join(", ", builds) : "unknown");
			Line("After", Get(context, "SecondsSinceStart") is { Length: > 0 } seconds ? $"{seconds} s" : "");
			Line("Player", report.SteamId is { } player ? $"{player}, by their own account" : "unknown");
			Line("Machine", $"{Get(context, "Misc.CPUBrand")}; {Get(context, "Misc.PrimaryGPUBrand")}; {Get(context, "Misc.OSVersionMajor")} {Get(context, "Misc.OSVersionMinor")}");
			Line("Said", Get(context, "UserDescription"));
			text.AppendLine().AppendLine("Call stack, innermost first:");
			for (var index = 0; index < stack.Count; ++index)
			{
				var frame = stack[index];
				// All but the first are where a call returns to, which may be on the next line.
				var found = open.TryGetValue(frame.Module, out var source) ? source.Find(index > 0 && frame.Offset > 0 ? frame.Offset - 1 : frame.Offset) : [];
				foreach (var (function, file, line, isInlined) in found)
				{
					text.AppendLine($"  {function}{(isInlined ? " [inlined]" : "")}{(file is null ? "" : $"  {file}:{line}")}");
				}
				if (found.Count == 0)
				{
					text.AppendLine($"  {Clean(frame.Module, 100)} + 0x{frame.Offset:x}");
				}
			}
			if (stack.Count == 0)
			{
				text.AppendLine("  none in the report");
			}
			if (missing.Count > 0)
			{
				text.AppendLine().AppendLine($"There are no symbols for {Clean(string.Join(", ", missing))}. They're on the machine that built it, in Symbols.");
			}
			return text.ToString();
		}
		finally
		{
			foreach (var source in open.Values)
			{
				source.Dispose();
			}
		}
	}
}
