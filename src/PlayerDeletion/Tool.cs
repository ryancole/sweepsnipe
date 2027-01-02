using Azure.Core;
using Azure.Identity;
using Azure.Storage.Blobs;
using MatchService;
using Microsoft.Data.SqlClient;

namespace PlayerDeletion;

/// <summary>
/// PlayerDeletion show|delete &lt;Steam ID&gt;, for scripts/server/delete-player.ps1, which also asks and stops the match service.
/// Where, it's told in the environment: PLAYER_SQL, a connection string, and PLAYER_STORAGE, a connection string or the address of
/// a storage account. With PLAYER_AZURE=1 it signs in to both as whoever is signed in to az.
/// </summary>
static class Tool
{
	const int Failed = 1, Nothing = 3, TooSoon = 4;

	static async Task<int> Main(string[] args)
	{
		if (args is not ["show" or "delete", { Length: 17 } id] || !id.StartsWith("7656") || !long.TryParse(id, out var account))
		{
			Console.Error.WriteLine("Usage: PlayerDeletion show|delete <Steam ID, 17 digits>");
			return Failed;
		}
		try
		{
			var player = Open(account);
			var found = await player.FindAsync(default);
			if (found.IsEmpty)
			{
				Console.WriteLine($"There's nothing of {account}.");
				return Nothing;
			}
			if (args[0] == "show")
			{
				Show(account, found);
			}
			if (player.WaitUntil(found) is { } safe)
			{
				Console.WriteLine($"Their last match has only just ended, and its replay may still be on its way. Try again after {safe.ToLocalTime():t}.");
				return TooSoon;
			}
			if (args[0] == "delete")
			{
				await player.DeleteAsync(default);
				if (!(await player.FindAsync(default)).IsEmpty)
				{
					throw new InvalidOperationException("Something of theirs has come since. Run this again.");
				}
				Console.WriteLine($"Deleted everything of {account}.");
			}
			return 0;
		}
		catch (Exception error)
		{
			Console.Error.WriteLine($"{error.GetType().Name}: {error.Message}");
			return Failed;
		}
	}

	static PlayerData Open(long account)
	{
		static string Get(string name) => Environment.GetEnvironmentVariable(name) is { Length: > 0 } value ? value : throw new InvalidOperationException($"{name} isn't set.");
		var sql = new SqlConnectionStringBuilder(Get("PLAYER_SQL")) { Pooling = false }.ConnectionString;
		if (Environment.GetEnvironmentVariable("PLAYER_AZURE") != "1")
		{
			var local = new BlobServiceClient(Get("PLAYER_STORAGE"));
			return new PlayerData(() => new SqlConnection(sql), local.GetBlobContainerClient(BlobReplayStore.ContainerName), local.GetBlobContainerClient(BlobCrashStore.ContainerName),
				account, TimeProvider.System);
		}
		var signIn = new AzureCliCredential();
		var storage = new BlobServiceClient(new Uri(Get("PLAYER_STORAGE")), signIn);
		return new PlayerData(() => new SqlConnection(sql)
		{
			AccessTokenCallback = async (_, cancel) =>
			{
				var token = await signIn.GetTokenAsync(new TokenRequestContext(["https://database.windows.net/.default"]), cancel);
				return new SqlAuthenticationToken(token.Token, token.ExpiresOn);
			},
		}, storage.GetBlobContainerClient(BlobReplayStore.ContainerName), storage.GetBlobContainerClient(BlobCrashStore.ContainerName), account, TimeProvider.System);
	}

	static void Show(long account, PlayerSummary found)
	{
		Console.WriteLine($"""
			Steam ID {account}
			  Rating                    {(found.Rating is { } rating ? $"{rating}, with their place on the leaderboard: deleted" : "none")}
			  Matches                   {found.Matches}{(found.LastMatch is { } last ? $", the last on {last:yyyy-MM-dd HH:mm} UTC" : "")}: kept for their opponents, without this player's account
			  Replays of those          {found.Replays}: deleted, also for their opponents
			  Files of those            {found.Files.Count}: deleted
			  Their clips               {found.OwnClips}: deleted
			  Others' clips of those    {found.OthersClips}: deleted
			  Crash reports             {found.Crashes.Count}: deleted
			""");
	}
}
