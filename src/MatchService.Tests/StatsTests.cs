using System.Net;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json.Nodes;
using Microsoft.AspNetCore.Hosting;
using Microsoft.AspNetCore.Mvc.Testing;
using Microsoft.AspNetCore.TestHost;
using Microsoft.Data.SqlClient;
using Microsoft.Extensions.DependencyInjection;

namespace MatchService.Tests;

static class Sample
{
	public const string Ann = "76561198000000001", Bob = "76561198000000002";

	/// <summary>Ann beats Bob, or a bot.</summary>
	public static JsonObject Result(Guid? id = null, string winner = Ann, string? loser = Bob)
	{
		var second = new JsonObject
		{
			["slot"] = 1, ["won"] = false, ["kills"] = 3, ["deaths"] = 5, ["rifleKills"] = 1, ["headshotKills"] = 0, ["grenadeKills"] = 1, ["rocketKills"] = 1,
			["meleeKills"] = 0, ["shotsFired"] = 30, ["shotsHit"] = 6,
		};
		second[loser is null ? "botDifficulty" : "account"] = loser ?? "hard";
		return new JsonObject
		{
			["id"] = (id ?? Guid.NewGuid()).ToString(), ["mode"] = "Duel", ["map"] = "Drydock", ["seconds"] = 312, ["killsToWin"] = 5, ["endedBy"] = "score",
			["players"] = new JsonArray(new JsonObject
			{
				["slot"] = 0, ["account"] = winner, ["won"] = true, ["kills"] = 5, ["deaths"] = 3, ["rifleKills"] = 4, ["headshotKills"] = 3, ["grenadeKills"] = 0,
				["rocketKills"] = 0, ["meleeKills"] = 1, ["shotsFired"] = 21, ["shotsHit"] = 9,
			}, second),
		};
	}

	public static MatchResult Parsed(Guid? id = null, string winner = Ann, string? loser = Bob) =>
		MatchResult.Parse(Encoding.UTF8.GetBytes(Result(id, winner, loser).ToJsonString()), out _)!;

	public static readonly Totals AnnsWin = new(1, 1, 312, 5, 3, 4, 3, 0, 0, 1, 21, 9);
	public static readonly Totals BobsLoss = new(1, 0, 312, 3, 5, 1, 0, 1, 1, 0, 30, 6);
}

class FakeStore : IResultStore
{
	public List<MatchResult> Added { get; } = [];
	public int Reads { get; private set; }
	public bool IsDown { get; set; }
	public Func<Task>? WhileReading { get; set; }

	public Task AddAsync(MatchResult result, CancellationToken cancel)
	{
		Added.Add(result);
		return IsDown ? Task.FromException(new StoreUnavailableException(new Exception())) : Task.CompletedTask;
	}

	public async Task<PlayerStats> GetStatsAsync(long account, CancellationToken cancel)
	{
		++Reads;
		if (IsDown)
		{
			throw new StoreUnavailableException(new Exception());
		}
		var stats = new PlayerStats(Totals.None with { Matches = Added.Count(result => result.Players.Any(player => player.AccountId == account)) }, Totals.None);
		await (WhileReading?.Invoke() ?? Task.CompletedTask);
		return stats;
	}
}

public class MatchResultTests
{
	static MatchResult? Parse(JsonNode result) => MatchResult.Parse(Encoding.UTF8.GetBytes(result.ToJsonString()), out _);

	[Fact]
	public void ReadsWhatServersSend()
	{
		var result = Sample.Parsed(loser: null);
		Assert.Equal(("Duel", "Drydock", 312, 5, EndedBy.Score, true), (result.Mode, result.Map, result.Seconds, result.KillsToWin, result.EndedBy, result.HasBots));
		Assert.Equal(new PlayerResult(0, true, 5, 3, 4, 3, 0, 0, 1, 21, 9, Sample.Ann), result.Players[0]);
		Assert.Equal((null, BotDifficulty.Hard), (result.Players[1].AccountId, result.Players[1].BotDifficulty));
		Assert.False(Sample.Parsed().HasBots);
	}

	/// <summary>The game's tests make the same result and sign it with the same key (ResultTests.cpp).</summary>
	[Fact]
	public void ReadsAndChecksWhatTheGameMakes()
	{
		var json = """
			{"id":"0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c11","mode":"Duel","map":"Drydock","seconds":312,"killsToWin":2,"endedBy":"score","players":[{"slot":0,"account":"76561198000000001","won":true,"kills":2,"deaths":1,"rifleKills":1,"headshotKills":1,"grenadeKills":0,"rocketKills":0,"meleeKills":1,"shotsFired":3,"shotsHit":1},{"slot":1,"botDifficulty":"hard","won":false,"kills":1,"deaths":2,"rifleKills":0,"headshotKills":0,"grenadeKills":0,"rocketKills":1,"meleeKills":0,"shotsFired":0,"shotsHit":0}]}
			"""u8;
		Assert.Equal((2, BotDifficulty.Hard), (MatchResult.Parse(json, out _)!.Players[0].Kills, MatchResult.Parse(json, out _)!.Players[1].BotDifficulty));
		Assert.True(new PassSigner("secret").IsSigned("AAAA-2222", json, "4765EFABC69BB414A81E920CA68A603975C0F66D"));
	}

	[Fact]
	public void WhoeverIsLeftWinsWithAnyScore()
	{
		var result = Sample.Result();
		result["endedBy"] = "leaving";
		result["killsToWin"] = 25;
		Assert.NotNull(Parse(result));
	}

	[Theory]
	[InlineData("id", "00000000-0000-0000-0000-000000000000")]
	[InlineData("id", "x")]
	[InlineData("mode", "")]
	[InlineData("map", "Drydock?Bots=9")]
	[InlineData("map", null)]
	[InlineData("seconds", -1)]
	[InlineData("seconds", "312")]
	[InlineData("killsToWin", 0)]
	[InlineData("killsToWin", 256)]
	[InlineData("killsToWin", 6)]
	[InlineData("endedBy", "boredom")]
	[InlineData("endedBy", 0)]
	[InlineData("players", null)]
	public void RefusesAMatchThatCantBe(string field, object? value)
	{
		var result = Sample.Result();
		result[field] = JsonValue.Create(value);
		Assert.Null(Parse(result));
		result.Remove(field);
		Assert.Null(Parse(result));
	}

	[Theory]
	[InlineData("slot", 1)]
	[InlineData("slot", 2)]
	[InlineData("won", false)]
	[InlineData("account", Sample.Bob)]
	[InlineData("account", "1")]
	[InlineData("account", "")]
	[InlineData("account", null)]
	[InlineData("botDifficulty", "hard")]
	[InlineData("kills", 6)]
	[InlineData("deaths", -1)]
	[InlineData("deaths", 40000)]
	[InlineData("headshotKills", 5)]
	[InlineData("shotsHit", 22)]
	[InlineData("shotsHit", -1)]
	[InlineData("shotsFired", 3000000)]
	public void RefusesPlayersThatCantBe(string field, object? value)
	{
		var result = Sample.Result();
		result["players"]![0]![field] = JsonValue.Create(value);
		Assert.Null(Parse(result));
	}

	[Fact]
	public void RefusesTheWrongPlayers()
	{
		var alone = Sample.Result();
		alone["players"]!.AsArray().RemoveAt(1);
		Assert.Null(Parse(alone));
		var missing = Sample.Result();
		missing["players"]![1] = null;
		Assert.Null(Parse(missing));
		var bots = Sample.Result(loser: null);
		bots["players"]![0]!.AsObject().Remove("account");
		bots["players"]![0]!["botDifficulty"] = "easy";
		Assert.Null(Parse(bots));
		var incomplete = Sample.Result();
		incomplete["players"]![1]!.AsObject().Remove("shotsHit");
		Assert.Null(Parse(incomplete));
		Assert.All(["", "null", "[]", "1"], json => Assert.Null(MatchResult.Parse(Encoding.UTF8.GetBytes(json), out _)));
	}
}

public class CachedResultStoreTests
{
	const long Ann = 76561198000000001, Bob = 76561198000000002, Cat = 76561198000000003;
	readonly FakeStore store = new();
	readonly Clock clock = new();
	readonly CachedResultStore cached;

	public CachedResultStoreTests() => cached = new(store, clock);

	async Task<long> Matches(long account) => (await cached.GetStatsAsync(account, default)).People.Matches;

	[Fact]
	public async Task AsksAgainOnlyAfterAResult()
	{
		Assert.Equal((0, 0, 0, 0), (await Matches(Ann), await Matches(Ann), await Matches(Cat), await Matches(Cat)));
		Assert.Equal(2, store.Reads);
		await cached.AddAsync(Sample.Parsed(), default);
		Assert.Equal((1, 1, 0), (await Matches(Ann), await Matches(Bob), await Matches(Cat)));
		Assert.Equal(4, store.Reads);
		clock.Advance(25 * 60 * 60);
		await Matches(Cat);
		Assert.Equal(5, store.Reads);
	}

	[Fact]
	public async Task DoesntRememberWhatAResultOvertook()
	{
		store.WhileReading = () => cached.AddAsync(Sample.Parsed(), default);
		Assert.Equal(0, await Matches(Ann));
		store.WhileReading = null;
		Assert.Equal(1, await Matches(Ann));
	}

	[Fact]
	public async Task DoesntRememberFailures()
	{
		await Matches(Ann);
		store.IsDown = true;
		await Assert.ThrowsAsync<StoreUnavailableException>(() => cached.AddAsync(Sample.Parsed(), default));
		await Assert.ThrowsAsync<StoreUnavailableException>(() => Matches(Ann));
		store.IsDown = false;
		Assert.Equal(1, await Matches(Ann));
	}
}

public class StatsApiTests
{
	const string Code = "AAAA-2222";
	readonly FakeStore store = new();

	class FakeSteam() : SteamAuth(new SteamOptions(), new HttpClient())
	{
		public override Task<string?> VerifyAsync(string ticket, CancellationToken cancel) => Task.FromResult(ticket == "00" ? null : ticket);
	}

	HttpClient Create(bool hasStore = true, params (string, string)[] settings) => new WebApplicationFactory<Program>().WithWebHostBuilder(web =>
	{
		foreach (var (key, value) in ((string, string)[])[("Steam:ApiKey", "k"), .. settings])
		{
			web.UseSetting(key, value);
		}
		web.ConfigureTestServices(services =>
		{
			services.AddSingleton<SteamAuth>(new FakeSteam());
			if (hasStore)
			{
				services.AddSingleton<IResultStore>(store);
			}
		});
	}).CreateClient();

	static async Task<HttpStatusCode> Send(HttpClient client, string body, string code = Code, string? signedFor = Code)
	{
		var request = new HttpRequestMessage(HttpMethod.Post, $"/matches/{code}/results") { Content = new StringContent(body, Encoding.UTF8, "application/json") };
		if (signedFor is not null)
		{
			var key = Encoding.ASCII.GetBytes(new PassSigner("k").KeyFor(signedFor));
			request.Headers.Add("X-SweepSnipe-Signature", Convert.ToHexString(HMACSHA1.HashData(key, Encoding.UTF8.GetBytes(body))));
		}
		return (await client.SendAsync(request)).StatusCode;
	}

	static async Task<(HttpStatusCode, string)> Ask(HttpClient client, string? ticket)
	{
		var request = new HttpRequestMessage(HttpMethod.Get, "/stats");
		if (ticket is not null)
		{
			request.Headers.Add("Authorization", $"Steam {ticket}");
		}
		var response = await client.SendAsync(request);
		return (response.StatusCode, await response.Content.ReadAsStringAsync());
	}

	[Fact]
	public async Task StoresWhatAMatchsServerSends()
	{
		var id = Guid.NewGuid();
		Assert.Equal(HttpStatusCode.NoContent, await Send(Create(), Sample.Result(id).ToJsonString()));
		Assert.Equal(id, Assert.Single(store.Added).Id);
	}

	[Theory]
	[InlineData(Code, null, HttpStatusCode.Unauthorized)]
	[InlineData(Code, "BBBB-3333", HttpStatusCode.Unauthorized)]
	[InlineData("nonsense", Code, HttpStatusCode.NotFound)]
	public async Task RefusesResultsFromAnyoneElse(string code, string? signedFor, HttpStatusCode status)
	{
		Assert.Equal(status, await Send(Create(), Sample.Result().ToJsonString(), code, signedFor));
		Assert.Empty(store.Added);
	}

	[Fact]
	public async Task RefusesNonsense()
	{
		Assert.Equal(HttpStatusCode.BadRequest, await Send(Create(), "{}"));
		Assert.Empty(store.Added);
	}

	[Fact]
	public async Task SaysToTryAgainWhileTheDatabaseIsDown()
	{
		store.IsDown = true;
		Assert.Equal(HttpStatusCode.ServiceUnavailable, await Send(Create(), Sample.Result().ToJsonString()));
		Assert.Equal(HttpStatusCode.ServiceUnavailable, (await Ask(Create(), Sample.Ann)).Item1);
	}

	[Fact]
	public async Task GivesPlayersTheirOwnStats()
	{
		var none = """{"matches":0,"wins":0,"seconds":0,"kills":0,"deaths":0,"rifleKills":0,"headshotKills":0,"grenadeKills":0,"rocketKills":0,"meleeKills":0,"shotsFired":0,"shotsHit":0}""";
		Assert.Equal((HttpStatusCode.OK, $$"""{"people":{{none}},"bots":{{none}}}"""), await Ask(Create(), Sample.Ann));
		Assert.Equal(HttpStatusCode.Unauthorized, (await Ask(Create(), null)).Item1);
		Assert.Equal(HttpStatusCode.Unauthorized, (await Ask(Create(), "00")).Item1);
	}

	[Fact]
	public async Task RecordsNothingWithoutADatabase()
	{
		Assert.Equal(HttpStatusCode.NoContent, await Send(Create(false), Sample.Result().ToJsonString()));
		Assert.Equal(HttpStatusCode.NotFound, (await Ask(Create(false), Sample.Ann)).Item1);
	}

	[Fact]
	public async Task LimitsBoth()
	{
		var client = Create(true, ("Limits:ResultsPerAddressPerMinute", "1"), ("Limits:StatsPerAddressPerMinute", "1"));
		Assert.Equal(HttpStatusCode.NoContent, await Send(client, Sample.Result().ToJsonString()));
		Assert.Equal(HttpStatusCode.TooManyRequests, await Send(client, Sample.Result().ToJsonString()));
		Assert.Equal(HttpStatusCode.OK, (await Ask(client, Sample.Ann)).Item1);
		Assert.Equal(HttpStatusCode.TooManyRequests, (await Ask(client, Sample.Ann)).Item1);
	}

	[Fact]
	public void DoesntRecordWithoutASteamKey() =>
		Assert.ThrowsAny<Exception>(() => Create(true, ("Steam:ApiKey", ""), ("Stats:ConnectionString", "Server=nowhere")));
}

/// <summary>Skipped unless SWEEPSNIPE_TEST_SQL is a connection string to a SQL Server where we may create a database.</summary>
class SqlFactAttribute : FactAttribute
{
	public static readonly string? Server = Environment.GetEnvironmentVariable("SWEEPSNIPE_TEST_SQL");

	public SqlFactAttribute() => Skip = string.IsNullOrEmpty(Server) ? "Needs SWEEPSNIPE_TEST_SQL" : null;
}

/// <summary>A database of its own, gone afterwards.</summary>
public sealed class Database : IAsyncLifetime
{
	readonly string name = $"SweepSnipeTest_{Guid.NewGuid():N}";
	public string ConnectionString => new SqlConnectionStringBuilder(SqlFactAttribute.Server) { InitialCatalog = name }.ConnectionString;

	public async Task InitializeAsync()
	{
		if (string.IsNullOrEmpty(SqlFactAttribute.Server))
		{
			return;
		}
		await RunAsync(SqlFactAttribute.Server, $"CREATE DATABASE [{name}]");
		var folder = new DirectoryInfo(AppContext.BaseDirectory);
		while (!Directory.Exists(Path.Combine(folder.FullName, "scripts", "server", "sql")))
		{
			folder = folder.Parent ?? throw new DirectoryNotFoundException("scripts/server/sql");
		}
		// Twice, as deploying does.
		var scripts = Directory.GetFiles(Path.Combine(folder.FullName, "scripts", "server", "sql"), "*.sql").Order().ToList();
		foreach (var script in scripts.Concat(scripts))
		{
			await RunAsync(ConnectionString, await File.ReadAllTextAsync(script));
		}
	}

	public async Task DisposeAsync()
	{
		if (!string.IsNullOrEmpty(SqlFactAttribute.Server))
		{
			await RunAsync(SqlFactAttribute.Server, $"ALTER DATABASE [{name}] SET SINGLE_USER WITH ROLLBACK IMMEDIATE; DROP DATABASE [{name}]");
		}
	}

	public static async Task<object?> RunAsync(string server, string sql)
	{
		await using var connection = new SqlConnection(new SqlConnectionStringBuilder(server) { Pooling = false }.ConnectionString);
		await connection.OpenAsync();
		await using var command = new SqlCommand(sql, connection);
		return await command.ExecuteScalarAsync();
	}
}

public class SqlResultStoreTests(Database database) : IClassFixture<Database>
{
	static long next = 76561198000001000;
	/// <summary>Each test has players of its own, as they share the database.</summary>
	readonly long ann = Interlocked.Increment(ref next), bob = Interlocked.Increment(ref next);
	readonly Clock clock = new();

	SqlResultStore Create() => new(new StatsOptions { ConnectionString = database.ConnectionString }, clock);
	MatchResult Result(Guid? id = null, bool bot = false) => Sample.Parsed(id, $"{ann}", bot ? null : $"{bob}");

	[SqlFact]
	public async Task AddsUpEachPlayersMatches()
	{
		var store = Create();
		await store.AddAsync(Result(), default);
		await store.AddAsync(Result(), default);
		await store.AddAsync(Result(bot: true), default);
		var twice = new Totals(2, 2, 624, 10, 6, 8, 6, 0, 0, 2, 42, 18);
		Assert.Equal(new PlayerStats(twice, Sample.AnnsWin), await store.GetStatsAsync(ann, default));
		Assert.Equal(2, (await store.GetStatsAsync(bob, default)).People.Matches);
		Assert.Equal(new PlayerStats(Totals.None, Totals.None), await store.GetStatsAsync(ann + 1_000_000, default));
	}

	[SqlFact]
	public async Task CountsAResultOnceEvenIfSentAtTheSameTime()
	{
		var store = Create();
		var result = Result(Guid.NewGuid());
		await Task.WhenAll(Enumerable.Range(0, 8).Select(_ => store.AddAsync(result, default)));
		await store.AddAsync(result, default);
		Assert.Equal(new PlayerStats(Sample.AnnsWin, Totals.None), await store.GetStatsAsync(ann, default));
		Assert.Equal(new PlayerStats(Sample.BobsLoss, Totals.None), await store.GetStatsAsync(bob, default));
	}

	[SqlFact]
	public async Task StoresAMatchWholeOrNotAtAll()
	{
		var store = Create();
		var result = Result(Guid.NewGuid());
		// Two players in one slot: the second is refused.
		var bad = result with { Players = [result.Players[0], result.Players[1] with { Slot = 0 }] };
		await Assert.ThrowsAsync<StoreUnavailableException>(() => store.AddAsync(bad, default));
		await store.AddAsync(result, default);
		Assert.Equal(1, (await store.GetStatsAsync(ann, default)).People.Matches);
	}

	[SqlFact]
	public async Task StoresTheMatchItself()
	{
		var id = Guid.NewGuid();
		await Create().AddAsync(Result(id, true), default);
		Assert.Equal("Duel Drydock 312 5 Score 1 2026-12-27 12:00:00 Hard", await Database.RunAsync(database.ConnectionString, $"""
			SELECT CONCAT_WS(' ', m.Mode, m.Map, m.Seconds, m.KillsToWin, m.EndedBy, m.HasBots, CONVERT(varchar(19), m.EndedAt, 120), p.BotDifficulty)
			FROM dbo.Matches m JOIN dbo.MatchPlayers p ON p.MatchId = m.Id AND p.Slot = 1 WHERE m.Id = '{id}'
			"""));
	}

	[SqlFact]
	public async Task LeavesNoConnectionOpen()
	{
		var store = new SqlResultStore(new StatsOptions { ConnectionString = new SqlConnectionStringBuilder(database.ConnectionString) { ApplicationName = "Leaves none" }.ConnectionString }, clock);
		await store.AddAsync(Result(), default);
		await store.GetStatsAsync(ann, default);
		const string Count = "SELECT COUNT(*) FROM sys.dm_exec_sessions WHERE program_name = 'Leaves none'";
		for (var tries = 0; tries < 20 && !Equals(await Database.RunAsync(database.ConnectionString, Count), 0); ++tries)
		{
			await Task.Delay(50);
		}
		Assert.Equal(0, await Database.RunAsync(database.ConnectionString, Count));
	}

	[SqlFact]
	public async Task SaysWhenItCantBeReached()
	{
		var missing = new SqlConnectionStringBuilder(database.ConnectionString) { InitialCatalog = "SweepSnipeTest_Missing", ConnectRetryCount = 0 }.ConnectionString;
		await Assert.ThrowsAsync<StoreUnavailableException>(() => new SqlResultStore(new StatsOptions { ConnectionString = missing }, clock).GetStatsAsync(ann, default));
	}
}
