using System.Net;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json.Nodes;
using Microsoft.AspNetCore.Hosting;
using Microsoft.AspNetCore.Mvc.Testing;
using Microsoft.AspNetCore.TestHost;
using Microsoft.Data.SqlClient;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging.Abstractions;

namespace MatchService.Tests;

static class Sample
{
	public const string Ann = "76561198000000001", Bob = "76561198000000002";

	/// <summary>Ann beats Bob.</summary>
	public static JsonObject Result(Guid? id = null, string winner = Ann, string loser = Bob)
	{
		var second = new JsonObject
		{
			["slot"] = 1, ["account"] = loser, ["won"] = false, ["kills"] = 3, ["deaths"] = 5, ["rifleKills"] = 1, ["headshotKills"] = 0, ["grenadeKills"] = 1, ["rocketKills"] = 1,
			["meleeKills"] = 0, ["shotsFired"] = 30, ["shotsHit"] = 6,
		};
		return new JsonObject
		{
			["id"] = (id ?? Guid.NewGuid()).ToString(), ["mode"] = "Duel", ["map"] = "Drydock", ["seconds"] = 312, ["killsToWin"] = 5, ["endedBy"] = "score", ["rated"] = true,
			["players"] = new JsonArray(new JsonObject
			{
				["slot"] = 0, ["account"] = winner, ["won"] = true, ["kills"] = 5, ["deaths"] = 3, ["rifleKills"] = 4, ["headshotKills"] = 3, ["grenadeKills"] = 0,
				["rocketKills"] = 0, ["meleeKills"] = 1, ["shotsFired"] = 21, ["shotsHit"] = 9,
			}, second),
		};
	}

	public static MatchResult Parsed(Guid? id = null, string winner = Ann, string loser = Bob) =>
		MatchResult.Parse(Encoding.UTF8.GetBytes(Result(id, winner, loser).ToJsonString()), out _)!;

	/// <summary>Ann and Cat beat Bob, 5 to 3: Cat killed Ann once, and came for Dan, who left.</summary>
	public static MatchResult Teams(Guid id, string ann = Ann, string bob = Bob, string cat = "76561198000000003", string dan = "76561198000000004")
	{
		var json = Result(id, ann, bob);
		json["rated"] = false;
		json["mode"] = "Teams";
		var players = json["players"]!.AsArray();
		(players[0]!["team"], players[1]!["team"]) = (0, 1);
		foreach (var (slot, account, kills, friendlyKills, won) in ((int, string, int, int, bool)[])[(2, dan, 0, 0, false), (3, cat, 1, 1, true)])
		{
			var player = players[0]!.DeepClone();
			foreach (var count in (string[])["rifleKills", "headshotKills", "shotsFired", "shotsHit"])
			{
				player[count] = 0;
			}
			(player["slot"], player["account"], player["won"]) = (slot, account, won);
			(player["kills"], player["meleeKills"], player["friendlyKills"]) = (kills, kills, friendlyKills);
			players.Add(player);
		}
		return MatchResult.Parse(Encoding.UTF8.GetBytes(json.ToJsonString()), out var problem) ?? throw new Exception(problem);
	}

	public static readonly PlayerStats AnnsWin = new(1, 1, 312, 5, 3, 4, 3, 0, 0, 1, 21, 9, 1220);
	public static readonly PlayerStats BobsLoss = new(1, 0, 312, 3, 5, 1, 0, 1, 1, 0, 30, 6, 1180);
}

class FakeStore : IResultStore
{
	public List<MatchResult> Added { get; } = [];
	public int Reads { get; private set; }
	public bool IsDown { get; set; }
	public Func<Task>? WhileReading { get; set; }

	/// <summary>Of all results.</summary>
	public List<Place> Places { get; } = [];
	public List<PlayRegion> Regions { get; set; } = [];

	public Task<IReadOnlyList<PlayRegion>> GetRegionsAsync(CancellationToken cancel)
	{
		++Reads;
		return IsDown ? Task.FromException<IReadOnlyList<PlayRegion>>(new StoreUnavailableException(new Exception())) : Task.FromResult<IReadOnlyList<PlayRegion>>(Regions);
	}

	public Task AddAsync(MatchResult result, CancellationToken cancel, IReadOnlyList<Place>? places = null)
	{
		Added.Add(result);
		Places.AddRange(places ?? []);
		return IsDown ? Task.FromException(new StoreUnavailableException(new Exception())) : Task.CompletedTask;
	}

	public async Task<PlayerStats> GetStatsAsync(long account, CancellationToken cancel)
	{
		++Reads;
		if (IsDown)
		{
			throw new StoreUnavailableException(new Exception());
		}
		var stats = PlayerStats.None with { Matches = Added.Count(result => result.Players.Any(player => player.AccountId == account)) };
		await (WhileReading?.Invoke() ?? Task.CompletedTask);
		return stats;
	}

	public List<RankedPlayer> Ranking { get; set; } = [];

	public async Task<IReadOnlyList<RankedPlayer>> GetRankingAsync(CancellationToken cancel)
	{
		++Reads;
		if (IsDown)
		{
			throw new StoreUnavailableException(new Exception());
		}
		var ranking = Ranking;
		await (WhileReading?.Invoke() ?? Task.CompletedTask);
		return ranking;
	}

	public DateTime EndedAt { get; set; } = DateTime.UtcNow;
	/// <summary>Their versions, by match.</summary>
	public Dictionary<Guid, int> Replays { get; } = [];

	public async Task<IReadOnlyList<PastMatch>> GetHistoryAsync(long account, CancellationToken cancel)
	{
		++Reads;
		if (IsDown)
		{
			throw new StoreUnavailableException(new Exception());
		}
		var matches = Added.Where(result => result.Players.Any(player => player.AccountId == account)).Select(result =>
		{
			var own = result.Players.Single(player => player.AccountId == account);
			var opponent = result.Players.First(player => player.Side != own.Side);
			return new PastMatch(result.Id, EndedAt, result.Mode, result.Map, result.Seconds, result.EndedBy, own.Won, own.Kills, opponent.Kills, opponent.AccountId, own.Won ? 20 : -20,
				Replays.TryGetValue(result.Id, out var version) ? version : null, Clips.Any(clip => clip.Clip.Match == result.Id), own.Slot);
		}).ToList();
		await (WhileReading?.Invoke() ?? Task.CompletedTask);
		return matches;
	}

	public Task<(DateTimeOffset EndedAt, bool HasReplay)?> FindMatchAsync(Guid match, CancellationToken cancel) => IsDown
		? Task.FromException<(DateTimeOffset, bool)?>(new StoreUnavailableException(new Exception()))
		: Task.FromResult<(DateTimeOffset, bool)?>(Added.Any(result => result.Id == match) ? (new DateTimeOffset(EndedAt), Replays.ContainsKey(match)) : null);

	public Task AddReplayAsync(Guid match, int version, int bytes, CancellationToken cancel)
	{
		Replays[match] = version;
		return Task.CompletedTask;
	}

	public List<(long Account, Clip Clip)> Clips { get; } = [];

	public Task<IReadOnlyList<Clip>> GetClipsAsync(long account, CancellationToken cancel)
	{
		++Reads;
		return IsDown ? Task.FromException<IReadOnlyList<Clip>>(new StoreUnavailableException(new Exception()))
			: Task.FromResult<IReadOnlyList<Clip>>([.. Clips.Where(clip => clip.Account == account).Select(clip => clip.Clip)]);
	}

	public Task AddClipAsync(long account, ClipRequest clip, CancellationToken cancel)
	{
		Clips.Add((account, new Clip(clip.Id, clip.Match, clip.Start, clip.End, clip.Camera, clip.Label, "Drydock", 3, new DateTimeOffset(2026, 12, 29, 0, 0, 0, TimeSpan.Zero))));
		return Task.CompletedTask;
	}

	public Task<Guid?> DeleteClipAsync(long account, Guid clip, CancellationToken cancel)
	{
		var found = Clips.FindIndex(known => known.Account == account && known.Clip.Id == clip);
		if (found < 0)
		{
			return Task.FromResult<Guid?>(null);
		}
		var match = Clips[found].Clip.Match;
		Clips.RemoveAt(found);
		return Task.FromResult<Guid?>(Clips.Any(known => known.Clip.Match == match) ? null : match);
	}
}

public class MatchResultTests
{
	static MatchResult? Parse(JsonNode result) => MatchResult.Parse(Encoding.UTF8.GetBytes(result.ToJsonString()), out _);

	[Fact]
	public void ReadsWhatServersSend()
	{
		var result = Sample.Parsed();
		Assert.Equal(("Duel", "Drydock", 312, 5, EndedBy.Score), (result.Mode, result.Map, result.Seconds, result.KillsToWin, result.EndedBy));
		Assert.Equal(new PlayerResult(0, Sample.Ann, true, 5, 3, 4, 3, 0, 0, 1, 21, 9), result.Players[0]);
		Assert.Equal(76561198000000002, result.Players[1].AccountId);
	}

	/// <summary>The game's tests make the same result and sign it with the same key (ResultTests.cpp).</summary>
	[Fact]
	public void ReadsAndChecksWhatTheGameMakes()
	{
		var json = """
			{"id":"0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c11","mode":"Duel","map":"Drydock","seconds":312,"killsToWin":2,"endedBy":"score","rated":true,"players":[{"slot":0,"team":0,"account":"76561198000000001","won":true,"kills":2,"friendlyKills":0,"deaths":1,"rifleKills":1,"headshotKills":1,"grenadeKills":0,"rocketKills":0,"meleeKills":1,"shotsFired":3,"shotsHit":1},{"slot":1,"team":1,"account":"76561198000000002","won":false,"kills":1,"friendlyKills":0,"deaths":2,"rifleKills":0,"headshotKills":0,"grenadeKills":0,"rocketKills":1,"meleeKills":0,"shotsFired":0,"shotsHit":0}]}
			"""u8;
		Assert.Equal(2, MatchResult.Parse(json, out _)!.Players[0].Kills);
		Assert.True(new PassSigner("secret").IsSigned("AAAA-2222", json, "AA1C3D719E8118567D2E582DC358E65582082700"));
	}

	/// <summary>As from servers from before there was matchmaking.</summary>
	[Fact]
	public void IsntRatedUnlessTheServerSaysSo()
	{
		var result = Sample.Result();
		Assert.True(Parse(result)!.Rated);
		result.Remove("rated");
		Assert.False(Parse(result)!.Rated);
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
	[InlineData("slot", 64)]
	[InlineData("team", 1)]
	[InlineData("team", 2)]
	[InlineData("friendlyKills", 1)]
	[InlineData("friendlyKills", -1)]
	[InlineData("won", false)]
	[InlineData("account", Sample.Bob)]
	[InlineData("account", "1")]
	[InlineData("account", "")]
	[InlineData("account", null)]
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
	public void ReadsTeams()
	{
		var result = Sample.Teams(Guid.NewGuid());
		Assert.Equal([(0, 0, true), (1, 1, false), (2, 0, false), (3, 0, true)], result.Players.Select(player => (player.Slot, player.Side, player.Won)));
	}

	[Fact]
	public void AsManyAsCanPlayFitInARequest()
	{
		var result = Sample.Result();
		result["rated"] = false;
		var players = result["players"]!.AsArray();
		(players[0]!["team"], players[1]!["team"]) = (0, 1);
		for (var slot = 2; slot < PlayerResult.MaxSlots; ++slot)
		{
			var player = players[1]!.DeepClone();
			(player["slot"], player["account"], player["friendlyKills"]) = (slot, $"{76561198000000000 + slot}", 0);
			players.Add(player);
		}
		// The most kills for the winners, as everyone else on the losing team has some.
		(players[0]!["kills"], players[0]!["meleeKills"], result["killsToWin"]) = (900, 896, 255);
		Assert.NotNull(Parse(result));
		Assert.InRange(result.ToJsonString().Length, 0, MatchResult.MaxBytes);
	}

	[Fact]
	public void OnlyDuelsAreRated()
	{
		var result = Sample.Teams(Guid.NewGuid());
		var json = Sample.Result();
		var third = json["players"]![1]!.DeepClone();
		(third["slot"], third["team"], third["account"]) = (2, 0, "76561198000000003");
		json["players"]!.AsArray().Add(third);
		Assert.Null(Parse(json));
		json["rated"] = false;
		Assert.NotNull(Parse(json));
		Assert.False(result.Rated);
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
		var bot = Sample.Result();
		bot["players"]![1]!.AsObject().Remove("account");
		Assert.Null(Parse(bot));
		var incomplete = Sample.Result();
		incomplete["players"]![1]!.AsObject().Remove("shotsHit");
		Assert.Null(Parse(incomplete));
		Assert.All(["", "null", "[]", "1"], json => Assert.Null(MatchResult.Parse(Encoding.UTF8.GetBytes(json), out _)));
	}
}

public class RatingTests
{
	[Theory]
	[InlineData(1200, 1200, 0, 20)]
	[InlineData(1200, 1200, 29, 20)]
	[InlineData(1200, 1200, 30, 10)]
	[InlineData(1200, 1600, 30, 18)]
	[InlineData(1600, 1200, 30, 2)]
	[InlineData(3000, 1200, 30, 0)]
	public void AWinIsWorthMoreAgainstSomeoneBetter(long rating, long opponent, long ratedMatches, int change)
	{
		Assert.Equal(change, Rating.Change(rating, opponent, ratedMatches, true));
		Assert.Equal(-change, Rating.Change(opponent, rating, ratedMatches, false)); // The other's loss.
	}

	[Fact]
	public void MatchesWithTheSameOpponentCountLessAndLess()
	{
		Assert.Equal([1, 1, 1, 0.5, 0.5, 0.5, 0, 0], Enumerable.Range(0, 8).Select(Rating.Share));
		Assert.Equal((10, -10), (Rating.Change(1200, 1200, 0, true, 0.5), Rating.Change(1200, 1200, 0, false, 0.5)));
	}
}

public class LeaderboardTests
{
	static readonly Dictionary<long, string> Names = new() { [1] = "Ann", [2] = "Bob" };

	[Fact]
	public void PlayersWithTheSameRatingShareAPlace()
	{
		var board = Leaderboard.For([new(1, 1300), new(2, 1250), new(3, 1250), new(4, 1200)], 3, Names);
		Assert.Equal((4, 2, 1250), (board.Players, board.Place, board.Rating));
		Assert.Equal([new(1, "Ann", 1300, false), new(2, "Bob", 1250, false), new(2, null, 1250, true), new(4, null, 1200, false)], board.Top);
	}

	[Fact]
	public void FindsAPlaceBelowTheTop()
	{
		List<RankedPlayer> ranking = [.. Enumerable.Range(1, 50).Select(n => new RankedPlayer(n, 2000 - n / 2))]; // From the second on, in pairs.
		var board = Leaderboard.For(ranking, 41, Names);
		Assert.Equal((50, 40, 1980), (board.Players, board.Place, board.Rating));
		Assert.Equal(Leaderboard.TopPlayers, board.Top.Count);
		Assert.DoesNotContain(board.Top, entry => entry.You);
	}

	[Fact]
	public void WhoeverHasntPlayedHasNoPlace()
	{
		var board = Leaderboard.For([new(1, 1300)], 9, Names);
		Assert.Equal((1, null, null), (board.Players, board.Place, board.Rating));
		Assert.Empty(Leaderboard.For([], 9, Names).Top);
	}
}

public class SteamNamesTests
{
	readonly Clock clock = new();
	string answer = """{"response":{"players":[{"steamid":"76561198000000001","personaname":"Ann"}]}}""";
	HttpStatusCode status = HttpStatusCode.OK;
	readonly Handler handler;
	readonly SteamNames names;

	public SteamNamesTests()
	{
		handler = new Handler((_, _) => Handler.Json(answer, status));
		names = new SteamNames(new SteamOptions { ApiKey = "secret" }, new HttpClient(handler), clock, NullLogger<SteamNames>.Instance);
	}

	async Task<string> Ask() => string.Join(", ", (await names.GetAsync([76561198000000001, 76561198000000002], default)).Select(pair => $"{pair.Key} {pair.Value}"));

	[Fact]
	public async Task GivesTheNamesSteamKnows()
	{
		Assert.Equal("76561198000000001 Ann", await Ask());
		var request = Assert.Single(handler.Requests);
		Assert.Equal("https://api.steampowered.com/ISteamUser/GetPlayerSummaries/v2/?steamids=76561198000000001,76561198000000002", request.RequestUri!.ToString());
		Assert.Equal("secret", Assert.Single(request.Headers.GetValues("x-webapi-key")));
	}

	[Fact]
	public async Task RemembersThemForAnHour()
	{
		await names.GetAsync([76561198000000001], default);
		await names.GetAsync([76561198000000001], default);
		Assert.Single(handler.Requests);
		clock.Advance(3600);
		answer = answer.Replace("Ann", "Anna");
		Assert.Equal("76561198000000001 Anna", await Ask());
	}

	[Theory]
	[InlineData("", HttpStatusCode.Forbidden)]
	[InlineData("{}", HttpStatusCode.OK)]
	[InlineData("nonsense", HttpStatusCode.OK)]
	public async Task DoesWithoutSteam(string noAnswer, HttpStatusCode noStatus)
	{
		var (goodAnswer, goodStatus) = (answer, status);
		(answer, status) = (noAnswer, noStatus);
		Assert.Equal("", await Ask());
		(answer, status) = (goodAnswer, goodStatus);
		Assert.Equal("76561198000000001 Ann", await Ask());
		clock.Advance(3600);
		(answer, status) = (noAnswer, noStatus);
		Assert.Equal("76561198000000001 Ann", await Ask()); // An old name is better than none.
	}
}

public class CachedResultStoreTests
{
	const long Ann = 76561198000000001, Bob = 76561198000000002, Cat = 76561198000000003;
	readonly FakeStore store = new();
	readonly Clock clock = new();
	readonly CachedResultStore cached;

	public CachedResultStoreTests() => cached = new(store, clock);

	async Task<long> Matches(long account) => (await cached.GetStatsAsync(account, default)).Matches;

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
	public async Task ReadsTheRankingAgainOnlyAfterARatedResult()
	{
		await cached.GetRankingAsync(default);
		await cached.GetRankingAsync(default);
		await cached.AddAsync(Sample.Parsed() with { Rated = false }, default);
		await cached.GetRankingAsync(default);
		Assert.Equal(1, store.Reads);
		store.Ranking = [new(Ann, 1220)];
		await cached.AddAsync(Sample.Parsed(), default);
		Assert.Single(await cached.GetRankingAsync(default));
		clock.Advance(25 * 60 * 60);
		await cached.GetRankingAsync(default);
		Assert.Equal(3, store.Reads);
	}

	[Fact]
	public async Task DoesntRememberARankingAResultOvertook()
	{
		store.WhileReading = () => cached.AddAsync(Sample.Parsed(), default);
		await cached.GetRankingAsync(default);
		store.WhileReading = null;
		await cached.GetRankingAsync(default);
		Assert.Equal(2, store.Reads);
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

	class FakeNames() : SteamNames(new SteamOptions(), new HttpClient(), TimeProvider.System, NullLogger<SteamNames>.Instance)
	{
		public override Task<IReadOnlyDictionary<long, string>> GetAsync(IReadOnlyCollection<long> accounts, CancellationToken cancel) =>
			Task.FromResult<IReadOnlyDictionary<long, string>>(accounts.Where(account => $"{account}" == Sample.Ann).ToDictionary(account => account, _ => "Ann"));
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
			services.AddSingleton<SteamNames>(new FakeNames());
			if (hasStore)
			{
				services.AddSingleton<IResultStore>(store);
			}
		});
	}).CreateClient();

	static async Task<HttpStatusCode> Send(HttpClient client, string body, string code = Code, string? signedFor = Code) => (await Post(client, "results", body, code, signedFor)).StatusCode;

	static async Task<HttpResponseMessage> Post(HttpClient client, string what, string body, string code = Code, string? signedFor = Code)
	{
		var request = new HttpRequestMessage(HttpMethod.Post, $"/matches/{code}/{what}") { Content = new StringContent(body, Encoding.UTF8, "application/json") };
		if (signedFor is not null)
		{
			var key = Encoding.ASCII.GetBytes(new PassSigner("k").KeyFor(signedFor));
			request.Headers.Add("X-SweepSnipe-Signature", Convert.ToHexString(HMACSHA1.HashData(key, Encoding.UTF8.GetBytes(body))));
		}
		return await client.SendAsync(request);
	}

	static async Task<(HttpStatusCode, string)> Ask(HttpClient client, string? ticket, string path = "/stats")
	{
		var request = new HttpRequestMessage(HttpMethod.Get, path);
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
		var none = """{"matches":0,"wins":0,"seconds":0,"kills":0,"deaths":0,"rifleKills":0,"headshotKills":0,"grenadeKills":0,"rocketKills":0,"meleeKills":0,"shotsFired":0,"shotsHit":0,"rating":1200}""";
		Assert.Equal((HttpStatusCode.OK, none), await Ask(Create(), Sample.Ann));
		Assert.Equal(HttpStatusCode.Unauthorized, (await Ask(Create(), null)).Item1);
		Assert.Equal(HttpStatusCode.Unauthorized, (await Ask(Create(), "00")).Item1);
	}

	[Fact]
	public async Task GivesPlayersTheLeaderboard()
	{
		const string Path = "/leaderboard";
		store.Ranking = [new(long.Parse(Sample.Ann), 1220), new(long.Parse(Sample.Bob), 1180)];
		// The game's tests read the same (MatchServiceTests.cpp).
		var forBob = """{"players":2,"place":2,"rating":1180,"top":[{"place":1,"name":"Ann","rating":1220,"you":false},{"place":2,"rating":1180,"you":true}]}""";
		Assert.Equal((HttpStatusCode.OK, forBob), await Ask(Create(), Sample.Bob, Path));
		Assert.StartsWith("""{"players":2,"top":[""", (await Ask(Create(), "76561198000000003", Path)).Item2);
		Assert.Equal(HttpStatusCode.Unauthorized, (await Ask(Create(), null, Path)).Item1);
		Assert.Equal(HttpStatusCode.Unauthorized, (await Ask(Create(), "00", Path)).Item1);
		Assert.Equal(HttpStatusCode.NotFound, (await Ask(Create(false), Sample.Ann, Path)).Item1);
		store.IsDown = true;
		Assert.Equal(HttpStatusCode.ServiceUnavailable, (await Ask(Create(), Sample.Ann, Path)).Item1);
	}

	[Fact]
	public async Task GivesServersPlayersRatings()
	{
		const string Ann = $$"""{"account":"{{Sample.Ann}}"}""";
		var answer = await Post(Create(), "ratings", Ann);
		Assert.Equal((HttpStatusCode.OK, """{"rating":1200}"""), (answer.StatusCode, await answer.Content.ReadAsStringAsync()));
		Assert.Equal(HttpStatusCode.Unauthorized, (await Post(Create(), "ratings", Ann, Code, null)).StatusCode);
		Assert.Equal(HttpStatusCode.Unauthorized, (await Post(Create(), "ratings", Ann, Code, "BBBB-3333")).StatusCode);
		Assert.Equal(HttpStatusCode.NotFound, (await Post(Create(), "ratings", Ann, "nonsense")).StatusCode);
		Assert.Equal(HttpStatusCode.NotFound, (await Post(Create(false), "ratings", Ann)).StatusCode);
		foreach (var nonsense in (string[])["", "null", "{}", "[]", """{"account":"1"}""", """{"account":1}"""])
		{
			Assert.Equal(HttpStatusCode.BadRequest, (await Post(Create(), "ratings", nonsense)).StatusCode);
		}
		store.IsDown = true;
		Assert.Equal(HttpStatusCode.ServiceUnavailable, (await Post(Create(), "ratings", Ann)).StatusCode);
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

public class StatsDbTests
{
	[Fact]
	public void EveryChangeHasAMigration()
	{
		using var db = new StatsDbFactory().CreateDbContext([]);
		Assert.False(db.Database.HasPendingModelChanges(), "Run: dotnet ef migrations add <Name> --project src/MatchService");
	}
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
		// Twice, as a deployment without changes to it does.
		for (var times = 0; times < 2; ++times)
		{
			await MigrateAsync();
		}
	}

	/// <param name="migration">The last to apply, or null for all.</param>
	public async Task MigrateAsync(string? migration = null)
	{
		await using var db = new StatsDb(new DbContextOptionsBuilder<StatsDb>().UseSqlServer(new SqlConnectionStringBuilder(ConnectionString) { Pooling = false }.ConnectionString).Options);
		await db.Database.MigrateAsync(migration);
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
	MatchResult Result(Guid? id = null) => Sample.Parsed(id, $"{ann}", $"{bob}");

	[SqlFact]
	public async Task AddsUpEachPlayersMatches()
	{
		var store = Create();
		await store.AddAsync(Result(), default);
		await store.AddAsync(Result(), default);
		Assert.Equal(new PlayerStats(2, 2, 624, 10, 6, 8, 6, 0, 0, 2, 42, 18, 1238), await store.GetStatsAsync(ann, default));
		Assert.Equal(2, (await store.GetStatsAsync(bob, default)).Matches);
		Assert.Equal(PlayerStats.None, await store.GetStatsAsync(ann + 1_000_000, default));
	}

	[SqlFact]
	public async Task RatesFromTheMatchesBefore()
	{
		var store = Create();
		async Task<(long, long)> Ratings() => ((await store.GetStatsAsync(ann, default)).Rating, (await store.GetStatsAsync(bob, default)).Rating);
		await store.AddAsync(Result(), default);
		Assert.Equal((1220, 1180), await Ratings());
		await store.AddAsync(Sample.Parsed(null, $"{bob}", $"{ann}"), default);
		Assert.Equal((1198, 1202), await Ratings()); // The weaker one won.
	}

	[SqlFact]
	public async Task RanksEveryoneRatedFromTheBest()
	{
		var store = Create();
		await store.AddAsync(Result(), default);
		var unrated = Sample.Parsed(null, $"{ann + 2_000_000}", $"{bob + 2_000_000}") with { Rated = false };
		await store.AddAsync(unrated, default);
		var ranking = await store.GetRankingAsync(default);
		Assert.Equal([new(ann, 1220), new(bob, 1180)], ranking.Where(player => player.AccountId == ann || player.AccountId == bob));
		Assert.Equal(ranking.OrderByDescending(player => player.Rating).Select(player => player.Rating), ranking.Select(player => player.Rating));
		Assert.DoesNotContain(ranking, player => player.AccountId == ann + 2_000_000);
	}

	[SqlFact]
	public async Task RatingsOutliveTheMatches()
	{
		var store = Create();
		await store.AddAsync(Result(), default);
		await Database.RunAsync(database.ConnectionString, $"DELETE FROM dbo.MatchPlayers WHERE AccountId IN ({ann}, {bob})");
		Assert.Equal(PlayerStats.None with { Rating = 1220 }, await store.GetStatsAsync(ann, default));
		await store.AddAsync(Result(), default);
		Assert.Equal(1238, (await store.GetStatsAsync(ann, default)).Rating); // It goes on from there.
		Assert.Equal(2, await Database.RunAsync(database.ConnectionString, $"SELECT RatedMatches FROM dbo.Players WHERE AccountId = {ann}"));
	}

	[SqlFact]
	public async Task LosesNoChangeWhenResultsComeAtTheSameTime()
	{
		var store = Create();
		await Task.WhenAll(Enumerable.Range(0, 8).Select(_ => store.AddAsync(Result(), default)));
		foreach (var account in new[] { ann, bob })
		{
			// No more than count between the same two, though none had finished when they all began.
			Assert.Equal($"{Rating.MaxRepeats} 0", await Database.RunAsync(database.ConnectionString, $"""
				SELECT CONCAT(p.RatedMatches, ' ', p.Rating - 1200 - (SELECT SUM(RatingChange) FROM dbo.MatchPlayers WHERE AccountId = p.AccountId)) FROM dbo.Players p WHERE p.AccountId = {account}
				"""));
		}
	}

	[SqlFact]
	public async Task RatesOnlySoManyMatchesWithTheSameOpponentADay()
	{
		var store = Create();
		async Task<long> RatingOf(long account) => (await store.GetStatsAsync(account, default)).Rating;
		async Task<string> Counted() => $"{await Database.RunAsync(database.ConnectionString, $"SELECT RatedMatches FROM dbo.Players WHERE AccountId = {ann}")}";
		var changes = new List<long>();
		async Task PlayAsync(string winner, string loser)
		{
			var before = await RatingOf(ann);
			await store.AddAsync(Sample.Parsed(null, winner, loser), default);
			changes.Add(await RatingOf(ann) - before);
		}
		for (var match = 0; match < 7; ++match)
		{
			clock.Advance(3600);
			await PlayAsync($"{ann}", $"{bob}");
		}
		Assert.Equal([20, 18, 16, 7, 7, 6, 0], changes);
		Assert.Equal(("6", 7), (await Counted(), (await store.GetStatsAsync(ann, default)).Matches)); // The last is in the other stats.
		await PlayAsync($"{bob}", $"{ann}"); // Nor does it matter who wins.
		Assert.Equal(0, changes[^1]);

		// Other opponents count as ever.
		await PlayAsync($"{ann}", $"{ann + 3_000_000}");
		Assert.True(changes[^1] > 7, $"{changes[^1]}");

		// A day after the first one, there's room for one more, by half. Later all count again.
		clock.Advance(18 * 3600);
		await PlayAsync($"{bob}", $"{ann}");
		await PlayAsync($"{bob}", $"{ann}");
		Assert.True(changes[^2] < 0 && changes[^1] == 0, string.Join(' ', changes));
		clock.Advance(24 * 3600);
		await PlayAsync($"{bob}", $"{ann}");
		Assert.True(changes[^1] < changes[^3], string.Join(' ', changes));
	}

	[SqlFact]
	public async Task UnratedMatchesDontUseUpRatedOnes()
	{
		var store = Create();
		for (var match = 0; match < Rating.MaxRepeats; ++match)
		{
			await store.AddAsync(Result() with { Rated = false }, default);
		}
		await store.AddAsync(Result(), default);
		Assert.Equal(1220, (await store.GetStatsAsync(ann, default)).Rating);
	}

	[SqlFact]
	public async Task DifferentPlayersResultsCanComeAtTheSameTime()
	{
		var store = Create();
		await Task.WhenAll(Enumerable.Range(1, 24).Select(n => store.AddAsync(Sample.Parsed(null, $"{ann + 4_000_000 + n}", $"{bob + 5_000_000 + n}"), default)));
		Assert.Equal(1220, (await store.GetStatsAsync(ann + 4_000_001, default)).Rating);
	}

	[SqlFact]
	public async Task TakesOverRatingsFromBeforeTheyHadATable()
	{
		var old = new Database();
		await old.MigrateAsync("20261228064846_Ratings");
		try
		{
			await Database.RunAsync(old.ConnectionString, $"""
				DECLARE @n int = 0;
				WHILE @n < 3
				BEGIN
					DECLARE @id uniqueidentifier = NEWID();
					INSERT dbo.Matches (Id, EndedAt, Mode, Map, Seconds, KillsToWin, EndedBy) VALUES (@id, SYSUTCDATETIME(), 'Duel', 'Drydock', 60, 5, 'Score');
					INSERT dbo.MatchPlayers (MatchId, Slot, AccountId, Won, Kills, Deaths, RifleKills, HeadshotKills, GrenadeKills, RocketKills, MeleeKills, ShotsFired, ShotsHit, RatingChange)
					VALUES (@id, 0, {ann}, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, CHOOSE(@n + 1, 20, 18, NULL)),
						(@id, 1, IIF(@n = 2, {bob}, NULL), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, CHOOSE(@n + 1, -20, -18, NULL));
					SET @n += 1;
				END
				""");
			await old.MigrateAsync();
			// Neither those who only played unrated matches nor those whose data was deleted.
			Assert.Equal($"{ann} 1238 2", await Database.RunAsync(old.ConnectionString, "SELECT STRING_AGG(CONCAT_WS(' ', AccountId, Rating, RatedMatches), ', ') FROM dbo.Players"));
		}
		finally
		{
			await old.DisposeAsync();
		}
	}

	[SqlFact]
	public async Task OnlyMatchmadeMatchesAreRated()
	{
		var store = Create();
		await store.AddAsync(Result() with { Rated = false }, default);
		Assert.Equal(Sample.AnnsWin with { Rating = 1200 }, await store.GetStatsAsync(ann, default));
		// And don't count toward a new player's first matches.
		await store.AddAsync(Result(), default);
		Assert.Equal(1220, (await store.GetStatsAsync(ann, default)).Rating);
	}

	[SqlFact]
	public async Task CountsAResultOnceEvenIfSentAtTheSameTime()
	{
		var store = Create();
		var result = Result(Guid.NewGuid());
		await Task.WhenAll(Enumerable.Range(0, 8).Select(_ => store.AddAsync(result, default)));
		await store.AddAsync(result, default);
		Assert.Equal(Sample.AnnsWin, await store.GetStatsAsync(ann, default));
		Assert.Equal(Sample.BobsLoss, await store.GetStatsAsync(bob, default));
	}

	[SqlFact]
	public async Task StoresAMatchWholeOrNotAtAll()
	{
		var store = Create();
		var result = Result(Guid.NewGuid());
		await Database.RunAsync(database.ConnectionString, "ALTER TABLE dbo.MatchPlayers ADD CONSTRAINT CK_Test CHECK (ShotsHit <> 12345)");
		var bad = result with { Players = [result.Players[0], result.Players[1] with { ShotsHit = 12345 }] };
		await Assert.ThrowsAsync<StoreUnavailableException>(() => store.AddAsync(bad, default));
		Assert.Equal(0, await Database.RunAsync(database.ConnectionString, $"SELECT COUNT(*) FROM dbo.Matches WHERE Id = '{result.Id}'"));
		await store.AddAsync(result, default);
		Assert.Equal((1, 1220), ((await store.GetStatsAsync(ann, default)).Matches, (await store.GetStatsAsync(ann, default)).Rating)); // Rated once too.
	}

	[SqlFact]
	public async Task StoresTheMatchItself()
	{
		var id = Guid.NewGuid();
		await Create().AddAsync(Result(id), default);
		Assert.Equal($"Duel Drydock 312 5 Score 2026-12-27 12:00:00 {bob}", await Database.RunAsync(database.ConnectionString, $"""
			SELECT CONCAT_WS(' ', m.Mode, m.Map, m.Seconds, m.KillsToWin, m.EndedBy, CONVERT(varchar(19), m.EndedAt, 120), p.AccountId)
			FROM dbo.Matches m JOIN dbo.MatchPlayers p ON p.MatchId = m.Id AND p.Slot = 1 WHERE m.Id = '{id}'
			"""));
	}

	[SqlFact]
	public async Task RemembersTeams()
	{
		var id = Guid.NewGuid();
		var (cat, dan) = (ann + 6_000_000, bob + 6_000_000);
		var store = Create();
		await store.AddAsync(Sample.Teams(id, $"{ann}", $"{bob}", $"{cat}", $"{dan}"), default);
		var own = Assert.Single(await store.GetHistoryAsync(ann, default));
		Assert.Equal((true, 5, 5, 3, 3, 1, null), (own.Won, own.Kills, own.TeamKills, own.OpponentKills, own.TeamSize, own.Opponents, own.Opponent));
		var theirs = Assert.Single(await store.GetHistoryAsync(bob, default));
		Assert.Equal((false, 3, 3, 5, 1, 3, null), (theirs.Won, theirs.Kills, theirs.TeamKills, theirs.OpponentKills, theirs.TeamSize, theirs.Opponents, theirs.Opponent));
		Assert.Equal((1, 0, 1200), ((await store.GetStatsAsync(dan, default)).Matches, (await store.GetStatsAsync(dan, default)).Wins, (await store.GetStatsAsync(dan, default)).Rating));
		await store.AddAsync(Result(), default);
		var duel = (await store.GetHistoryAsync(ann, default)).Single(match => match.Id != id);
		Assert.True(duel.IsDuel);
		Assert.Equal((bob, 5, 3), (duel.Opponent, duel.TeamKills, duel.OpponentKills));
	}

	[SqlFact]
	public async Task OldPlayersGetTheTeamOfTheirSlot()
	{
		var old = new Database();
		await old.MigrateAsync("20261230054431_PlayRegions");
		try
		{
			await Database.RunAsync(old.ConnectionString, """
				DECLARE @id uniqueidentifier = NEWID();
				INSERT dbo.Matches (Id, EndedAt, Mode, Map, Seconds, KillsToWin, EndedBy) VALUES (@id, SYSUTCDATETIME(), 'Duel', 'Drydock', 60, 5, 'Score');
				INSERT dbo.MatchPlayers (MatchId, Slot, Won, Kills, Deaths, RifleKills, HeadshotKills, GrenadeKills, RocketKills, MeleeKills, ShotsFired, ShotsHit)
				VALUES (@id, 0, 1, 5, 0, 0, 0, 0, 0, 5, 0, 0), (@id, 1, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0);
				""");
			await old.MigrateAsync();
			Assert.Equal("0 1", await Database.RunAsync(old.ConnectionString, "SELECT STRING_AGG(Team, ' ') WITHIN GROUP (ORDER BY Slot) FROM dbo.MatchPlayers"));
		}
		finally
		{
			await old.DisposeAsync();
		}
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
