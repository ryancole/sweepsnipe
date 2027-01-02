using System.Globalization;
using Azure;
using Azure.Core;
using Azure.Core.Pipeline;
using Azure.Identity;
using Azure.Storage.Blobs;
using Azure.Storage.Blobs.Models;

namespace MatchService;

public class CrashOptions
{
	/// <summary>As for replays: the storage account's address, which the service signs in to with its identity.</summary>
	public string AccountUrl { get; set; } = "";
	/// <summary>Instead of that, Azurite's, on a developer's machine.</summary>
	public string ConnectionString { get; set; } = "";
	/// <summary>Instead of either, a folder on this machine, for tests.</summary>
	public string Folder { get; set; } = "";

	/// <summary>Without storage, crash reports are refused.</summary>
	public bool IsEnabled => AccountUrl.Length > 0 || ConnectionString.Length > 0 || Folder.Length > 0;
}

/// <summary>A report that was stored.</summary>
/// <param name="SteamId">Whose it says it is.</param>
public record StoredCrash(string Name, DateTimeOffset At, long Bytes, long? SteamId);

/// <summary>Crash reports of players' games: see etc/design/crash-reports.md.</summary>
public interface ICrashStore
{
	/// <returns>Its name in the storage.</returns>
	Task<string> AddAsync(byte[] sent, CrashReport report, CancellationToken cancel);
}

public static class Crashes
{
	/// <summary>How long they're kept. The storage account deletes them (resources.bicep): change both together.</summary>
	public static readonly TimeSpan Kept = TimeSpan.FromDays(30);

	/// <summary>Names sort by time. Nothing in them comes from whoever sent it.</summary>
	public static string NewName(DateTimeOffset now) => $"{now.UtcDateTime.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture)}-{Guid.NewGuid().ToString("N")[..8]}.uecrash";
}

public class FolderCrashStore(string folder, TimeProvider time) : ICrashStore
{
	public async Task<string> AddAsync(byte[] sent, CrashReport report, CancellationToken cancel)
	{
		Directory.CreateDirectory(folder);
		var name = Crashes.NewName(time.GetUtcNow());
		// Renamed once it's whole, as a test may be waiting for it.
		await File.WriteAllBytesAsync(Path.Combine(folder, name + ".part"), sent, cancel);
		File.Move(Path.Combine(folder, name + ".part"), Path.Combine(folder, name));
		return name;
	}
}

public class BlobCrashStore(BlobContainerClient container, bool createContainer, TimeProvider time) : ICrashStore
{
	public const string ContainerName = "crashes";
	public const string SteamIdKey = "steamid";
	bool hasContainer = !createContainer;

	/// <param name="credential">What to sign in with, unless there's a connection string.</param>
	/// <param name="transport">For tests.</param>
	public static BlobCrashStore Open(CrashOptions options, TokenCredential? credential, TimeProvider time, HttpPipelineTransport? transport = null)
	{
		var client = new BlobClientOptions { Retry = { MaxRetries = 1, NetworkTimeout = TimeSpan.FromSeconds(20) } };
		if (transport is not null)
		{
			client.Transport = transport;
		}
		var account = options.ConnectionString.Length > 0
			? new BlobServiceClient(options.ConnectionString, client)
			: new BlobServiceClient(new Uri(options.AccountUrl), credential ?? throw new ArgumentNullException(nameof(credential)), client);
		return new BlobCrashStore(account.GetBlobContainerClient(ContainerName), options.ConnectionString.Length > 0, time);
	}

	public async Task<string> AddAsync(byte[] sent, CrashReport report, CancellationToken cancel)
	{
		var name = Crashes.NewName(time.GetUtcNow());
		var upload = new BlobUploadOptions { HttpHeaders = new BlobHttpHeaders { ContentType = "application/octet-stream" } };
		if (report.SteamId is { } player)
		{
			upload.Metadata = new Dictionary<string, string> { [SteamIdKey] = player.ToString(CultureInfo.InvariantCulture) };
		}
		try
		{
			if (!hasContainer)
			{
				await container.CreateIfNotExistsAsync(cancellationToken: cancel);
				hasContainer = true;
			}
			await container.GetBlobClient(name).UploadAsync(new BinaryData(sent), upload, cancel);
			return name;
		}
		catch (Exception error) when (!cancel.IsCancellationRequested && error is RequestFailedException or AggregateException or OperationCanceledException or AuthenticationFailedException)
		{
			throw new StoreUnavailableException(error);
		}
	}

	/// <summary>All there are, oldest first, or those of one player.</summary>
	public static async Task<IReadOnlyList<StoredCrash>> ListAsync(BlobContainerClient container, long? player, CancellationToken cancel)
	{
		var found = new List<StoredCrash>();
		try
		{
			await foreach (var file in container.GetBlobsAsync(new GetBlobsOptions { Traits = BlobTraits.Metadata }, cancel))
			{
				long? owner = file.Metadata.TryGetValue(SteamIdKey, out var text) && long.TryParse(text, CultureInfo.InvariantCulture, out var id) ? id : null;
				if (player is null || owner == player)
				{
					found.Add(new StoredCrash(file.Name, file.Properties.CreatedOn ?? default, file.Properties.ContentLength ?? 0, owner));
				}
			}
		}
		catch (RequestFailedException error) when (error.ErrorCode == BlobErrorCode.ContainerNotFound)
		{
			// Nothing was ever sent.
		}
		return found;
	}
}
