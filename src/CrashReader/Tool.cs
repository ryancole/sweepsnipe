using Azure.Identity;
using Azure.Storage.Blobs;
using MatchService;

namespace CrashReader;

/// <summary>
/// For scripts/package.ps1, scripts/server/build.ps1 and scripts/read-crash.ps1:
///   CrashReader keep &lt;symbols folder&gt; &lt;program&gt; &lt;.pdb&gt; &lt;commit&gt; &lt;configuration&gt;
///   CrashReader keep-server &lt;symbols folder&gt; &lt;.sym&gt; &lt;commit&gt; &lt;configuration&gt;, which prints the build's ID
///   CrashReader list
///   CrashReader read &lt;symbols folder&gt; &lt;folder for what it unpacks&gt; &lt;report's name, "latest", or a file&gt;
/// Where the reports are, it's told in the environment: CRASH_STORAGE, a connection string, or with CRASH_AZURE=1 the address of a
/// storage account, which it signs in to as whoever is signed in to az.
/// </summary>
static class Tool
{
	static async Task<int> Main(string[] args)
	{
		try
		{
			switch (args)
			{
				case ["keep", var root, var program, var pdb, var commit, var configuration]:
					Console.WriteLine(new SymbolStore(root).Keep(program, pdb, commit, configuration));
					return 0;
				case ["keep-server", var root, var symbols, var commit, var configuration]:
					Console.WriteLine(new SymbolStore(root).KeepServer(symbols, commit, configuration));
					return 0;
				case ["list"]:
					var all = await BlobCrashStore.ListAsync(Open(), null, default);
					foreach (var crash in all)
					{
						Console.WriteLine($"{crash.Name}  {crash.At.ToLocalTime():yyyy-MM-dd HH:mm}  {crash.Bytes / 1000,5} KB  {crash.SteamId}");
					}
					Console.WriteLine($"{all.Count} crash reports");
					return 0;
				case ["read", var root, var unpackInto, var name]:
					Console.Write(CrashText.Describe(CrashReport.Read(await GetAsync(name)), new SymbolStore(root), unpackInto));
					return 0;
				default:
					throw new ArgumentException("Use scripts/read-crash.ps1.");
			}
		}
		catch (Exception error)
		{
			Console.Error.WriteLine($"{error.GetType().Name}: {error.Message}");
			return 1;
		}
	}

	static async Task<byte[]> GetAsync(string name)
	{
		if (File.Exists(name))
		{
			return await File.ReadAllBytesAsync(name);
		}
		var container = Open();
		if (name == "latest")
		{
			name = (await BlobCrashStore.ListAsync(container, null, default)).LastOrDefault()?.Name ?? throw new FileNotFoundException("There are no crash reports.");
		}
		var file = container.GetBlobClient(name);
		if (!await file.ExistsAsync())
		{
			throw new FileNotFoundException($"There's no crash report {name}.");
		}
		Console.WriteLine($"Report    {file.Name}");
		return (await file.DownloadContentAsync()).Value.Content.ToArray();
	}

	static BlobContainerClient Open()
	{
		var storage = Environment.GetEnvironmentVariable("CRASH_STORAGE") is { Length: > 0 } value ? value : throw new InvalidOperationException("CRASH_STORAGE isn't set.");
		var account = Environment.GetEnvironmentVariable("CRASH_AZURE") == "1" ? new BlobServiceClient(new Uri(storage), new AzureCliCredential()) : new BlobServiceClient(storage);
		return account.GetBlobContainerClient(BlobCrashStore.ContainerName);
	}
}
