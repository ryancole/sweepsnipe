using System.Text.Json;
using System.Text.Json.Serialization;
using Azure;
using Azure.Core;
using Azure.Core.Pipeline;
using Azure.Identity;
using Azure.Storage.Blobs;
using Azure.Storage.Blobs.Models;
using Azure.Storage.Sas;

namespace MatchService;

public class ReplayOptions
{
	/// <summary>The storage account's blob address, as https://sweepsnipest.blob.core.windows.net. The service signs in to it with its identity.</summary>
	public string AccountUrl { get; set; } = "";
	/// <summary>Instead of that, an account with a key: Azurite, on a developer's machine. The container is made if need be.</summary>
	public string ConnectionString { get; set; } = "";
	/// <summary>The account's address as players reach it, if that's another than the service's.</summary>
	public string PlayerUrl { get; set; } = "";

	/// <summary>Without storage there are no replays.</summary>
	public bool IsEnabled => AccountUrl.Length > 0 || ConnectionString.Length > 0;
}

/// <summary>The files of replays: see etc/design/replays.md. They never go through the service, which only hands out links to them.</summary>
public interface IReplayStore
{
	/// <summary>Allows writing this match's file, for a while.</summary>
	Task<Uri> GetUploadLinkAsync(Guid match, CancellationToken cancel);

	/// <summary>Allows reading it, for a while.</summary>
	/// <param name="isKept">Whether it's one of those kept for clips.</param>
	Task<Uri> GetDownloadLinkAsync(Guid match, bool isKept, CancellationToken cancel);

	/// <summary>Copies a match's file to where none is deleted after a while.</summary>
	/// <returns>False if there's no file.</returns>
	Task<bool> KeepAsync(Guid match, CancellationToken cancel);

	/// <summary>Deletes that copy.</summary>
	Task DeleteKeptAsync(Guid match, CancellationToken cancel);

	/// <returns>In bytes. Null if there's no file.</returns>
	Task<long?> GetSizeAsync(Guid match, CancellationToken cancel);

	Task DeleteAsync(Guid match, CancellationToken cancel);
}

public static class Replays
{
	/// <summary>How long they're kept. The storage account deletes them (resources.bicep), a little later.</summary>
	public static readonly TimeSpan Kept = TimeSpan.FromDays(30);

	/// <summary>How long after its result a match's replay may come. A server tries for less.</summary>
	public static readonly TimeSpan UploadWindow = TimeSpan.FromMinutes(15);

	/// <summary>A match of five minutes takes a fortieth of this.</summary>
	public const long MaxBytes = 50_000_000;
}

/// <summary>What a match's server says about its replay, before and after sending it to the storage.</summary>
/// <param name="Version">The game's Replay::Version, which says whether a game can play it.</param>
public record ReplayRequest(Guid Match, int Version)
{
	static readonly JsonSerializerOptions Json = new(JsonSerializerDefaults.Web)
	{
		NumberHandling = JsonNumberHandling.Strict,
		RespectRequiredConstructorParameters = true,
	};

	/// <returns>Null if it isn't one.</returns>
	public static ReplayRequest? Parse(ReadOnlySpan<byte> json)
	{
		try
		{
			return JsonSerializer.Deserialize<ReplayRequest>(json, Json) is { Version: > 0 } request && request.Match != Guid.Empty ? request : null;
		}
		catch (JsonException)
		{
			return null;
		}
	}
}

/// <summary>Azure Blob Storage, or Azurite, which stands in for it on a developer's machine.</summary>
public class BlobReplayStore : IReplayStore
{
	public const string ContainerName = "replays";
	/// <summary>Of the links it hands out.</summary>
	public static readonly TimeSpan LinkLife = TimeSpan.FromMinutes(10);
	/// <summary>Links are signed with a key the account gives out, for up to 7 days.</summary>
	static readonly TimeSpan KeyLife = TimeSpan.FromDays(1);
	/// <summary>Clocks differ.</summary>
	static readonly TimeSpan ClockSkew = TimeSpan.FromMinutes(5);

	readonly ReplayOptions options;
	readonly TimeProvider time;
	readonly BlobServiceClient account;
	readonly BlobContainerClient container;
	readonly SemaphoreSlim preparing = new(1, 1);
	bool hasContainer;
	UserDelegationKey? key;

	/// <param name="credential">What to sign in with, unless there's a connection string.</param>
	/// <param name="transport">For tests.</param>
	public BlobReplayStore(ReplayOptions options, TokenCredential? credential, TimeProvider time, HttpPipelineTransport? transport = null)
	{
		this.options = options;
		this.time = time;
		// Whoever asks has a deadline of their own, and tries again.
		var client = new BlobClientOptions { Retry = { MaxRetries = 1, NetworkTimeout = TimeSpan.FromSeconds(10) } };
		if (transport is not null)
		{
			client.Transport = transport;
		}
		account = options.ConnectionString.Length > 0
			? new BlobServiceClient(options.ConnectionString, client)
			: new BlobServiceClient(new Uri(options.AccountUrl), credential ?? throw new ArgumentNullException(nameof(credential)), client);
		container = account.GetBlobContainerClient(ContainerName);
	}

	/// <summary>The storage account deletes what's old in recent/ (resources.bicep).</summary>
	public static string NameOf(Guid match, bool isKept) => $"{(isKept ? "kept" : "recent")}/{match:D}";

	BlobClient Blob(Guid match, bool isKept = false) => container.GetBlobClient(NameOf(match, isKept));

	public Task<Uri> GetUploadLinkAsync(Guid match, CancellationToken cancel) => LinkAsync(Blob(match), BlobSasPermissions.Create | BlobSasPermissions.Write, cancel);

	public async Task<Uri> GetDownloadLinkAsync(Guid match, bool isKept, CancellationToken cancel)
	{
		var link = await LinkAsync(Blob(match, isKept), BlobSasPermissions.Read, cancel);
		if (options.PlayerUrl.Length == 0)
		{
			return link;
		}
		// The signature is for the path, whatever the host.
		var host = new Uri(options.PlayerUrl);
		return new UriBuilder(link) { Scheme = host.Scheme, Host = host.Host, Port = host.Port }.Uri;
	}

	public Task<long?> GetSizeAsync(Guid match, CancellationToken cancel) => UseAsync(async () =>
	{
		try
		{
			return (long?)(await Blob(match).GetPropertiesAsync(cancellationToken: cancel)).Value.ContentLength;
		}
		catch (RequestFailedException error) when (error.Status == 404)
		{
			return null;
		}
	}, cancel);

	public Task DeleteAsync(Guid match, CancellationToken cancel) => UseAsync(async () => await Blob(match).DeleteIfExistsAsync(cancellationToken: cancel), cancel);

	public Task<bool> KeepAsync(Guid match, CancellationToken cancel) => UseAsync(async () =>
	{
		// The storage reads the source itself, which takes a link, though it's in the same account.
		var source = await LinkAsync(Blob(match), BlobSasPermissions.Read, cancel);
		try
		{
			var copy = await Blob(match, true).StartCopyFromUriAsync(source, cancellationToken: cancel);
			await copy.WaitForCompletionAsync(cancel); // At once, within an account.
			return true;
		}
		catch (RequestFailedException error) when (error.Status == 404)
		{
			return false;
		}
	}, cancel);

	public Task DeleteKeptAsync(Guid match, CancellationToken cancel) => UseAsync(async () => await Blob(match, true).DeleteIfExistsAsync(cancellationToken: cancel), cancel);

	Task<Uri> LinkAsync(BlobClient blob, BlobSasPermissions may, CancellationToken cancel) => UseAsync(async () =>
	{
		var now = time.GetUtcNow();
		var link = new BlobSasBuilder(may, now + LinkLife)
		{
			BlobContainerName = blob.BlobContainerName,
			BlobName = blob.Name,
			Resource = "b",
			StartsOn = now - ClockSkew,
		};
		await preparing.WaitAsync(cancel);
		try
		{
			if (options.ConnectionString.Length > 0)
			{
				if (!hasContainer)
				{
					await container.CreateIfNotExistsAsync(cancellationToken: cancel);
					hasContainer = true;
				}
				return blob.GenerateSasUri(link);
			}
			if (key is null || key.SignedExpiresOn < now + 2 * LinkLife)
			{
				key = await account.GetUserDelegationKeyAsync(now - ClockSkew, now + KeyLife, cancel);
			}
			link.Protocol = SasProtocol.Https;
			return new BlobUriBuilder(blob.Uri) { Sas = link.ToSasQueryParameters(key, account.AccountName) }.ToUri();
		}
		finally
		{
			preparing.Release();
		}
	}, cancel);

	static async Task<T> UseAsync<T>(Func<Task<T>> use, CancellationToken cancel)
	{
		try
		{
			return await use();
		}
		catch (Exception error) when (!cancel.IsCancellationRequested && error is RequestFailedException or AggregateException or OperationCanceledException or AuthenticationFailedException)
		{
			throw new StoreUnavailableException(error);
		}
	}
}
