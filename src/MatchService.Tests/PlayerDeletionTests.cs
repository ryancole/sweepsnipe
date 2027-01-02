using Azure;
using Azure.Core;
using Azure.Core.Pipeline;
using Azure.Storage.Blobs;
using MatchService;
using Microsoft.Data.SqlClient;
using PlayerDeletion;

namespace MatchService.Tests;

/// <summary>Skipped unless there's both a SQL Server and Azurite: see SqlFact, and AzuriteFact in ReplayTests.</summary>
class DeletionFactAttribute : FactAttribute
{
	public static readonly string? Storage = Environment.GetEnvironmentVariable("SWEEPSNIPE_TEST_STORAGE");

	public DeletionFactAttribute() => Skip = string.IsNullOrEmpty(SqlFactAttribute.Server) || string.IsNullOrEmpty(Storage)
		? "Needs SWEEPSNIPE_TEST_SQL and SWEEPSNIPE_TEST_STORAGE" : null;
}

public class PlayerDeletionTests(Database database) : IClassFixture<Database>
{
	static long next = 76561198000005000;
	/// <summary>Each test has players of its own, as they share the database.</summary>
	readonly long ann = Interlocked.Increment(ref next), bob = Interlocked.Increment(ref next), cid = Interlocked.Increment(ref next);
	readonly Clock clock = new();

	SqlResultStore Store => new(new StatsOptions { ConnectionString = database.ConnectionString }, clock);
	static BlobContainerClient Files(BlobClientOptions? options = null) => new(DeletionFactAttribute.Storage, BlobReplayStore.ContainerName, options);
	static BlobContainerClient Crashes => new(DeletionFactAttribute.Storage, BlobCrashStore.ContainerName);
	PlayerData Player(long account, BlobContainerClient? files = null) => new(() => new SqlConnection(database.ConnectionString), files ?? Files(), Crashes, account, clock);

	/// <summary>Two matches of Ann and Bob, and one of Bob and Cid, with replays and clips.</summary>
	async Task<(Guid First, Guid Second, Guid Others)> PlayAsync()
	{
		await Files().CreateIfNotExistsAsync();
		var store = Store;
		async Task<Guid> Match(long winner, long loser, bool kept, bool known = true)
		{
			var match = Sample.Parsed(null, $"{winner}", $"{loser}");
			await store.AddAsync(match, default);
			clock.Advance(3600);
			await PutAsync(match.Id, false);
			if (known)
			{
				await store.AddReplayAsync(match.Id, 1, 3, default);
			}
			if (kept)
			{
				await PutAsync(match.Id, true);
			}
			return match.Id;
		}
		var first = await Match(ann, bob, true);
		var second = await Match(bob, ann, false, false); // Its server never said that it had sent the file.
		var others = await Match(bob, cid, true);
		foreach (var (account, match) in new[] { (ann, first), (bob, first), (bob, others), (cid, others) })
		{
			await store.AddClipAsync(account, new ClipRequest(Guid.NewGuid(), match, 1000, 9000, "eyes:0", "NoScope"), default);
		}
		return (first, second, others);
	}

	static async Task PutAsync(Guid match, bool isKept) => await Files().GetBlobClient(BlobReplayStore.NameOf(match, isKept)).UploadAsync(new BinaryData("abc"), true);
	static async Task<string> FilesOfAsync(Guid match)
	{
		var there = "";
		foreach (var isKept in new[] { false, true })
		{
			there += (await Files().GetBlobClient(BlobReplayStore.NameOf(match, isKept)).ExistsAsync()).Value ? isKept ? "kept " : "recent " : "";
		}
		return there.Trim();
	}

	/// <summary>In every column of every table that could hold an account.</summary>
	async Task<int> CountRowsNamingAsync(long account) => (int)(await Database.RunAsync(database.ConnectionString, $"""
		DECLARE @sql nvarchar(max) = (SELECT STRING_AGG(CONVERT(nvarchar(max), CONCAT('SELECT COUNT(*) AS n FROM ', QUOTENAME(s.name), '.', QUOTENAME(t.name), ' WHERE CONVERT(nvarchar(max), ', QUOTENAME(c.name), ') LIKE ''%{account}%''')), ' UNION ALL ')
			FROM sys.columns c JOIN sys.tables t ON t.object_id = c.object_id JOIN sys.schemas s ON s.schema_id = t.schema_id);
		SET @sql = 'SELECT SUM(n) FROM (' + @sql + ') x';
		EXEC(@sql);
		"""))!;

	[DeletionFact]
	public async Task DeletesEverythingOfThemAndNothingOfOthersStats()
	{
		var (first, second, others) = await PlayAsync();
		var store = Store;
		var (bobsStats, cidsStats) = (await store.GetStatsAsync(bob, default), await store.GetStatsAsync(cid, default));
		var (bobsMatches, cidsMatches) = (await store.GetHistoryAsync(bob, default), await store.GetHistoryAsync(cid, default));
		var cidsClips = await store.GetClipsAsync(cid, default);
		Assert.True(await CountRowsNamingAsync(ann) > 0); // The search works.

		var reports = BlobCrashStore.Open(new CrashOptions { ConnectionString = DeletionFactAttribute.Storage! }, null, clock);
		await reports.AddAsync([1], new CrashReport([], ann), default);
		await reports.AddAsync([1], new CrashReport([], bob), default);

		var player = Player(ann);
		var found = await player.FindAsync(default);
		Assert.Single(found.Crashes);
		Assert.Equal((2, 1, 1, 1), (found.Matches, found.Replays, found.OwnClips, found.OthersClips));
		Assert.Equal((await store.GetStatsAsync(ann, default)).Rating, (long)found.Rating!);
		Assert.Equal(new HashSet<string> { $"kept/{first}", $"recent/{first}", $"recent/{second}" }, found.Files.ToHashSet());
		Assert.Equal("recent kept", await FilesOfAsync(first)); // Looking changes nothing.

		await player.DeleteAsync(default);

		Assert.Equal(0, await CountRowsNamingAsync(ann));
		Assert.True((await player.FindAsync(default)).IsEmpty);
		Assert.Single((await Player(bob).FindAsync(default)).Crashes);
		Assert.Equal(("", ""), (await FilesOfAsync(first), await FilesOfAsync(second)));
		Assert.Equal(PlayerStats.None, await store.GetStatsAsync(ann, default));
		Assert.Empty(await store.GetHistoryAsync(ann, default));
		Assert.Empty(await store.GetClipsAsync(ann, default));
		Assert.DoesNotContain(await store.GetRankingAsync(default), ranked => ranked.AccountId == ann);

		// The others have what they had, but for the replays of their matches with her, and that it was her.
		Assert.Equal((bobsStats, cidsStats), (await store.GetStatsAsync(bob, default), await store.GetStatsAsync(cid, default)));
		Assert.Equal(bobsMatches.Select(match => match.Id == others ? match : match with { Opponent = null, ReplayVersion = null, KeptReplay = false }), await store.GetHistoryAsync(bob, default));
		Assert.Equal(cidsMatches, await store.GetHistoryAsync(cid, default));
		Assert.Equal(cidsClips, await store.GetClipsAsync(cid, default));
		Assert.Equal(others, Assert.Single(await store.GetClipsAsync(bob, default)).Match);
		Assert.Equal("recent kept", await FilesOfAsync(others));

		await player.DeleteAsync(default); // Nothing to do, and no harm.
		Assert.Equal(bobsStats, await store.GetStatsAsync(bob, default));
	}

	/// <summary>Refuses to delete one file.</summary>
	class Stubborn(string name) : HttpPipelineSynchronousPolicy
	{
		public override void OnSendingRequest(HttpMessage message)
		{
			if (message.Request.Method == RequestMethod.Delete && message.Request.Uri.ToString().Contains(Uri.EscapeDataString(name).Replace("%2F", "/")))
			{
				throw new RequestFailedException(403, "Not this one");
			}
		}
	}

	[DeletionFact]
	public async Task GoesOnAfterFailingHalfway()
	{
		var (first, second, _) = await PlayAsync();
		var options = new BlobClientOptions { Retry = { MaxRetries = 0 } };
		options.AddPolicy(new Stubborn(BlobReplayStore.NameOf(second, false)), HttpPipelinePosition.PerCall);
		await Assert.ThrowsAnyAsync<Exception>(() => Player(ann, Files(options)).DeleteAsync(default));
		Assert.Equal("recent", await FilesOfAsync(second));

		// Which files are left is still known, though nobody is offered any.
		var left = await Player(ann).FindAsync(default);
		Assert.Equal((2, 0, 0, 0), (left.Matches, left.Replays, left.OwnClips, left.OthersClips));
		Assert.Contains($"recent/{second}", left.Files);
		Assert.All((await Store.GetHistoryAsync(bob, default)).Where(match => match.Id == first || match.Id == second), match => Assert.Null(match.ReplayVersion));

		await Player(ann).DeleteAsync(default);
		Assert.Equal(("", "", 0), (await FilesOfAsync(first), await FilesOfAsync(second), await CountRowsNamingAsync(ann)));
	}

	[DeletionFact]
	public async Task WaitsForTheLastReplay()
	{
		await Files().CreateIfNotExistsAsync();
		await Store.AddAsync(Sample.Parsed(null, $"{ann}", $"{bob}"), default);
		var ended = clock.Now.UtcDateTime;
		var player = Player(ann);
		Assert.Equal(ended.AddMinutes(25), player.WaitUntil(await player.FindAsync(default)));
		clock.Advance(25 * 60 + 1);
		Assert.Null(player.WaitUntil(await player.FindAsync(default)));
		Assert.True((await Player(cid).FindAsync(default)).IsEmpty);
	}
}
