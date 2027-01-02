using System.IO.Compression;
using System.Reflection.PortableExecutable;
using System.Text.Json;

namespace CrashReader;

/// <summary>Which build a program is: the linker gives each a new ID, which its symbols have too.</summary>
public readonly record struct BuildId(Guid Id, int Age)
{
	public override string ToString() => $"{Id:N}-{Age}";

	public static BuildId OfProgram(string path)
	{
		using var program = new PEReader(File.OpenRead(path));
		foreach (var entry in program.ReadDebugDirectory())
		{
			if (entry.Type == DebugDirectoryEntryType.CodeView)
			{
				var data = program.ReadCodeViewDebugDirectoryData(entry);
				return new BuildId(data.Guid, data.Age);
			}
		}
		throw new InvalidDataException($"{path} doesn't say which symbols it has.");
	}
}

public record KeptBuild(string Commit, string Configuration, string Module, string BuildId, DateTime Made);

/// <summary>
/// The symbols of each build players may have: Symbols\&lt;commit&gt;\&lt;build ID&gt;, with a .pdb, compressed, and build.json. By build ID as
/// well, as packaging a commit twice may make two programs, and a report only fits the symbols of its own.
/// </summary>
public class SymbolStore(string root)
{
	const string InfoName = "build.json";

	/// <returns>The folder they're in.</returns>
	public string Keep(string program, string symbols, string commit, string configuration)
	{
		var id = BuildId.OfProgram(program);
		if (Symbols.ReadId(symbols) is var theirs && theirs != id.Id)
		{
			throw new InvalidDataException($"{symbols} isn't of {program}: one is {theirs}, the other {id.Id}.");
		}
		var folder = Path.Combine(root, commit, id.ToString());
		var info = Path.Combine(folder, InfoName);
		if (File.Exists(info))
		{
			return folder;
		}
		Directory.CreateDirectory(folder);
		using (var from = File.OpenRead(symbols))
		using (var to = new GZipStream(File.Create(Path.Combine(folder, Path.GetFileName(symbols) + ".gz")), CompressionLevel.Fastest))
		{
			from.CopyTo(to);
		}
		// Last, so that it's only there if the symbols are.
		File.WriteAllText(info, JsonSerializer.Serialize(new KeptBuild(commit, configuration, Path.GetFileNameWithoutExtension(program), id.ToString(), DateTime.UtcNow)));
		return folder;
	}

	/// <summary>Newest first. Commits that don't change the program have the same one, and then there are several.</summary>
	public IReadOnlyList<(KeptBuild Build, string Folder)> Find(BuildId id) => !Directory.Exists(root) ? [] :
		[.. Directory.GetDirectories(root)
			.Select(commit => Path.Combine(commit, id.ToString()))
			.Where(folder => File.Exists(Path.Combine(folder, InfoName)))
			.Select(folder => (JsonSerializer.Deserialize<KeptBuild>(File.ReadAllText(Path.Combine(folder, InfoName)))!, folder))
			.OrderByDescending(kept => kept.Item1.Made)];

	/// <summary>Unpacks a build's symbols into a folder, unless they're there.</summary>
	public static string Unpack(string folder, BuildId id, string into)
	{
		var packed = Directory.GetFiles(folder, "*.pdb.gz").Single();
		var target = Path.Combine(into, id.ToString(), Path.GetFileNameWithoutExtension(packed));
		if (!File.Exists(target))
		{
			Directory.CreateDirectory(Path.GetDirectoryName(target)!);
			var part = target + ".part";
			using (var from = new GZipStream(File.OpenRead(packed), CompressionMode.Decompress))
			using (var to = File.Create(part))
			{
				from.CopyTo(to);
			}
			File.Move(part, target);
		}
		return target;
	}
}
