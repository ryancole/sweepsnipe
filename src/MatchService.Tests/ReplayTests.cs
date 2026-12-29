using System.Globalization;
using System.Net;
using System.Net.Http.Headers;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json.Nodes;
using Azure.Core.Pipeline;
using Microsoft.AspNetCore.Hosting;
using Microsoft.AspNetCore.Mvc.Testing;
using Microsoft.AspNetCore.TestHost;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging.Abstractions;

namespace MatchService.Tests;

class FakeReplays : IReplayStore
{
	public Dictionary<Guid, long> Files { get; } = [];
	public bool IsDown { get; set; }

	Task<T> Answer<T>(T answer) => IsDown ? Task.FromException<T>(new StoreUnavailableException(new Exception())) : Task.FromResult(answer);
	public Task<Uri> GetUploadLinkAsync(Guid match, CancellationToken cancel) => Answer(new Uri($"https://storage/{match}?sig=a%2Bb"));
	public Task<Uri> GetDownloadLinkAsync(Guid match, CancellationToken cancel) => Answer(new Uri($"https://storage/{match}?read"));
	public Task<long?> GetSizeAsync(Guid match, CancellationToken cancel) => Answer<long?>(Files.TryGetValue(match, out var bytes) ? bytes : null);
	public Task DeleteAsync(Guid match, CancellationToken cancel) => Answer(Files.Remove(match));
}

public class ReplayRequestTests
{
	[Theory]
	[InlineData("")]
	[InlineData("null")]
	[InlineData("{}")]
	[InlineData("""{"match":"0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c11"}""")]
	[InlineData("""{"match":"0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c11","version":0}""")]
	[InlineData("""{"match":"00000000-0000-0000-0000-000000000000","version":1}""")]
	[InlineData("""{"match":"../x","version":1}""")]
	public void RefusesNonsense(string json) => Assert.Null(ReplayRequest.Parse(Encoding.UTF8.GetBytes(json)));

	[Fact]
	public void ReadsWhatServersSend() // The game's tests send the same (ResultTests.cpp).
		=> Assert.Equal(new ReplayRequest(new Guid("0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c11"), 1), ReplayRequest.Parse("""{"match":"0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c11","version":1}"""u8));
}

public class CachedHistoryTests
{
	const long Ann = 76561198000000001, Bob = 76561198000000002, Cat = 76561198000000003;
	readonly FakeStore store = new();
	readonly CachedResultStore cached;

	public CachedHistoryTests() => cached = new(store, new Clock());

	[Fact]
	public async Task AsksAgainOnlyAfterAMatchOrItsReplay()
	{
		var match = Sample.Parsed();
		await cached.AddAsync(match, default);
		foreach (var account in new[] { Ann, Ann, Bob, Bob, Cat, Cat })
		{
			await cached.GetHistoryAsync(account, default);
		}
		Assert.Equal(3, store.Reads);
		await cached.AddReplayAsync(match.Id, 1, 1000, default);
		Assert.Equal(1, Assert.Single(await cached.GetHistoryAsync(Ann, default)).ReplayVersion);
		Assert.Equal(1, Assert.Single(await cached.GetHistoryAsync(Bob, default)).ReplayVersion);
		await cached.GetHistoryAsync(Cat, default);
		Assert.Equal(5, store.Reads);
		await cached.AddAsync(Sample.Parsed(), default);
		Assert.Equal(2, (await cached.GetHistoryAsync(Ann, default)).Count);
	}

	[Fact]
	public async Task DoesntRememberWhatAReplayOvertook()
	{
		var match = Sample.Parsed();
		await cached.AddAsync(match, default);
		store.WhileReading = () => cached.AddReplayAsync(match.Id, 1, 1000, default);
		Assert.Null(Assert.Single(await cached.GetHistoryAsync(Ann, default)).ReplayVersion);
		store.WhileReading = null;
		Assert.NotNull(Assert.Single(await cached.GetHistoryAsync(Ann, default)).ReplayVersion);
	}
}

public class ReplayApiTests
{
	const string Code = "AAAA-2222", Cat = "76561198000000003";
	readonly FakeStore store = new();
	readonly FakeReplays files = new();
	readonly MatchResult match = Sample.Parsed();

	public ReplayApiTests() => store.Added.Add(match);

	class FakeSteam() : SteamAuth(new SteamOptions(), new HttpClient())
	{
		public override Task<string?> VerifyAsync(string ticket, CancellationToken cancel) => Task.FromResult(ticket == "00" ? null : ticket);
	}

	class FakeNames() : SteamNames(new SteamOptions(), new HttpClient(), TimeProvider.System, NullLogger<SteamNames>.Instance)
	{
		public override Task<IReadOnlyDictionary<long, string>> GetAsync(IReadOnlyCollection<long> accounts, CancellationToken cancel) =>
			Task.FromResult<IReadOnlyDictionary<long, string>>(accounts.Where(account => $"{account}" == Sample.Bob).ToDictionary(account => account, _ => "Bob"));
	}

	HttpClient Create(bool hasStore = true, bool hasFiles = true) => new WebApplicationFactory<Program>().WithWebHostBuilder(web =>
	{
		web.UseSetting("Steam:ApiKey", "k");
		web.ConfigureTestServices(services =>
		{
			services.AddSingleton<SteamAuth>(new FakeSteam());
			services.AddSingleton<SteamNames>(new FakeNames());
			if (hasStore)
			{
				services.AddSingleton<IResultStore>(store);
			}
			if (hasFiles)
			{
				services.AddSingleton<IReplayStore>(files);
			}
		});
	}).CreateClient();

	async Task<(HttpStatusCode, string)> Post(string what, HttpClient? client = null, string? body = null, string? signedFor = Code, Guid? id = null, string code = Code)
	{
		body ??= $$"""{"match":"{{id ?? match.Id}}","version":3}""";
		var request = new HttpRequestMessage(HttpMethod.Post, $"/matches/{code}/{what}") { Content = new StringContent(body, Encoding.UTF8, "application/json") };
		if (signedFor is not null)
		{
			request.Headers.Add("X-SweepSnipe-Signature", Convert.ToHexString(HMACSHA1.HashData(Encoding.ASCII.GetBytes(new PassSigner("k").KeyFor(signedFor)), Encoding.UTF8.GetBytes(body))));
		}
		var response = await (client ?? Create()).SendAsync(request);
		return (response.StatusCode, await response.Content.ReadAsStringAsync());
	}

	static async Task<(HttpStatusCode, string)> Get(HttpClient client, string path, string? ticket = Sample.Ann)
	{
		var request = new HttpRequestMessage(HttpMethod.Get, path);
		if (ticket is not null)
		{
			request.Headers.Authorization = new AuthenticationHeaderValue("Steam", ticket);
		}
		var response = await client.SendAsync(request);
		return (response.StatusCode, await response.Content.ReadAsStringAsync());
	}

	[Fact]
	public async Task TakesAMatchsReplayOnce()
	{
		var (status, answer) = await Post("replays");
		Assert.Equal((HttpStatusCode.OK, $"https://storage/{match.Id}?sig=a%2Bb"), (status, (string?)JsonNode.Parse(answer)!["url"]));
		Assert.Equal(HttpStatusCode.Conflict, (await Post("replays/done")).Item1); // Not there yet.
		files.Files[match.Id] = 500_000;
		Assert.Equal(HttpStatusCode.NoContent, (await Post("replays/done")).Item1);
		Assert.Equal(3, store.Replays[match.Id]);
		Assert.Equal(HttpStatusCode.NoContent, (await Post("replays/done")).Item1);
		Assert.Equal(HttpStatusCode.Gone, (await Post("replays")).Item1);
	}

	[Theory]
	[InlineData("replays")]
	[InlineData("replays/done")]
	public async Task RefusesEverythingElse(string what)
	{
		files.Files[match.Id] = 500_000;
		Assert.Equal(HttpStatusCode.Unauthorized, (await Post(what, signedFor: null)).Item1);
		Assert.Equal(HttpStatusCode.Unauthorized, (await Post(what, signedFor: "BBBB-3333")).Item1);
		Assert.Equal(HttpStatusCode.BadRequest, (await Post(what, body: "{}")).Item1);
		Assert.Equal(HttpStatusCode.Conflict, (await Post(what, id: Guid.NewGuid())).Item1);
		Assert.Equal(HttpStatusCode.NotFound, (await Post(what, code: "nonsense")).Item1);
		Assert.Equal(HttpStatusCode.NotFound, (await Post(what, Create(hasStore: false))).Item1);
		Assert.Equal(HttpStatusCode.NotFound, (await Post(what, Create(hasFiles: false))).Item1);
		files.IsDown = true;
		Assert.Equal(HttpStatusCode.ServiceUnavailable, (await Post(what)).Item1);
		(files.IsDown, store.IsDown) = (false, true);
		Assert.Equal(HttpStatusCode.ServiceUnavailable, (await Post(what)).Item1);
		store.IsDown = false;
		store.EndedAt = DateTime.UtcNow.AddMinutes(-16);
		Assert.Equal(HttpStatusCode.Gone, (await Post(what)).Item1);
		Assert.Empty(store.Replays);
	}

	[Theory]
	[InlineData(0)]
	[InlineData(50_000_001)]
	public async Task DeletesWhatCantBeAReplay(long bytes)
	{
		files.Files[match.Id] = bytes;
		Assert.Equal(HttpStatusCode.RequestEntityTooLarge, (await Post("replays/done")).Item1);
		Assert.Empty(files.Files);
		Assert.Empty(store.Replays);
	}

	[Fact]
	public async Task GivesPlayersTheirPastMatches()
	{
		store.EndedAt = DateTime.UtcNow.Date;
		store.Replays[match.Id] = 3;
		// The game's tests read the same (MatchServiceTests.cpp).
		string Answer(string rest) => $$"""{"matches":[{"id":"{{match.Id}}","endedAt":"{{store.EndedAt.ToString("yyyy-MM-dd", CultureInfo.InvariantCulture)}}T00:00:00+00:00","mode":"Duel","map":"Drydock","seconds":312,"endedBy":"score",{{rest}}}]}""";
		Assert.Equal((HttpStatusCode.OK, Answer("\"won\":true,\"kills\":5,\"opponentKills\":3,\"opponent\":\"Bob\",\"ratingChange\":20,\"replay\":3")), await Get(Create(), "/history"));
		Assert.Equal((HttpStatusCode.OK, Answer("\"won\":false,\"kills\":3,\"opponentKills\":5,\"ratingChange\":-20")), await Get(Create(hasFiles: false), "/history", Sample.Bob));
		Assert.Equal((HttpStatusCode.OK, """{"matches":[]}"""), await Get(Create(), "/history", Cat));
		Assert.Equal(HttpStatusCode.Unauthorized, (await Get(Create(), "/history", null)).Item1);
		Assert.Equal(HttpStatusCode.NotFound, (await Get(Create(hasStore: false), "/history")).Item1);
		store.EndedAt = DateTime.UtcNow.AddDays(-31);
		Assert.DoesNotContain("replay", (await Get(Create(), "/history")).Item2);
	}

	[Fact]
	public async Task GivesAReplayOnlyToThoseWhoPlayed()
	{
		var path = $"/replays/{match.Id}";
		Assert.Equal(HttpStatusCode.NotFound, (await Get(Create(), path)).Item1); // Has none yet.
		store.Replays[match.Id] = 3;
		foreach (var player in new[] { Sample.Ann, Sample.Bob })
		{
			Assert.Equal((HttpStatusCode.OK, $$"""{"url":"https://storage/{{match.Id}}?read"}"""), await Get(Create(), path, player));
		}
		Assert.Equal(HttpStatusCode.NotFound, (await Get(Create(), path, Cat)).Item1);
		Assert.Equal(HttpStatusCode.Unauthorized, (await Get(Create(), path, "00")).Item1);
		Assert.Equal(HttpStatusCode.NotFound, (await Get(Create(), "/replays/nonsense")).Item1);
		Assert.Equal(HttpStatusCode.NotFound, (await Get(Create(hasFiles: false), path)).Item1);
		store.EndedAt = DateTime.UtcNow.AddDays(-31);
		Assert.Equal(HttpStatusCode.NotFound, (await Get(Create(), path)).Item1);
	}
}

public class BlobReplayStoreTests
{
	/// <summary>As on Azure, where the service has no key of the account's: it asks for one to sign links with.</summary>
	[Fact]
	public async Task SignsLinksWithAKeyOfTheServicesOwn()
	{
		var clock = new Clock();
		var azure = new Handler((request, body) =>
		{
			Assert.Equal("https://sweepsnipest.blob.core.windows.net/?restype=service&comp=userdelegationkey", request.RequestUri!.AbsoluteUri);
			Assert.Equal("Bearer token", request.Headers.Authorization!.ToString());
			return new HttpResponseMessage(HttpStatusCode.OK)
			{
				Content = new StringContent($"""
					<?xml version="1.0" encoding="utf-8"?><UserDelegationKey><SignedOid>{Guid.NewGuid()}</SignedOid><SignedTid>{Guid.NewGuid()}</SignedTid><SignedStart>2026-12-27T11:55:00Z</SignedStart>
					<SignedExpiry>{clock.Now.AddDays(1):yyyy-MM-ddTHH:mm:ssZ}</SignedExpiry><SignedService>b</SignedService><SignedVersion>2026-02-06</SignedVersion><Value>{Convert.ToBase64String(new byte[32])}</Value></UserDelegationKey>
					""", Encoding.UTF8, "application/xml"),
			};
		});
		var store = new BlobReplayStore(new ReplayOptions { AccountUrl = "https://sweepsnipest.blob.core.windows.net" }, new Credential(), clock, new HttpClientTransport(azure));
		var match = Guid.NewGuid();
		foreach (var (link, may) in new[] { (await store.GetUploadLinkAsync(match, default), "cw"), (await store.GetDownloadLinkAsync(match, default), "r") })
		{
			Assert.StartsWith($"https://sweepsnipest.blob.core.windows.net/replays/recent/{match}?", link.AbsoluteUri);
			var query = Microsoft.AspNetCore.WebUtilities.QueryHelpers.ParseQuery(link.Query);
			Assert.Equal((may, "b", "https", "2026-12-27T12:10:00Z"), ((string?)query["sp"], (string?)query["sr"], (string?)query["spr"], (string?)query["se"]));
		}
		Assert.Single(azure.Requests); // The same key does.
		clock.Advance(24 * 60 * 60);
		await store.GetUploadLinkAsync(match, default);
		Assert.Equal(2, azure.Requests.Count);
	}

	[Fact]
	public async Task SaysWhenTheStorageCantBeUsed()
	{
		var broken = new Handler((_, _) => new HttpResponseMessage(HttpStatusCode.Forbidden));
		var store = new BlobReplayStore(new ReplayOptions { AccountUrl = "https://sweepsnipest.blob.core.windows.net" }, new Credential(), new Clock(), new HttpClientTransport(broken));
		await Assert.ThrowsAsync<StoreUnavailableException>(() => store.GetUploadLinkAsync(Guid.NewGuid(), default));
		await Assert.ThrowsAsync<StoreUnavailableException>(() => store.GetSizeAsync(Guid.NewGuid(), default));
	}

	/// <summary>Skipped unless SWEEPSNIPE_TEST_STORAGE is a connection string to Azurite.</summary>
	class AzuriteFactAttribute : FactAttribute
	{
		public static readonly string? Account = Environment.GetEnvironmentVariable("SWEEPSNIPE_TEST_STORAGE");

		public AzuriteFactAttribute() => Skip = string.IsNullOrEmpty(Account) ? "Needs SWEEPSNIPE_TEST_STORAGE" : null;
	}

	[AzuriteFact]
	public async Task LinksAllowOneFileAndNoMore()
	{
		var store = new BlobReplayStore(new ReplayOptions { ConnectionString = AzuriteFactAttribute.Account! }, null, TimeProvider.System);
		using var http = new HttpClient();
		async Task<HttpStatusCode> Put(Uri link)
		{
			var request = new HttpRequestMessage(HttpMethod.Put, link) { Content = new ByteArrayContent([1, 2, 3]) };
			request.Headers.Add("x-ms-blob-type", "BlockBlob");
			return (await http.SendAsync(request)).StatusCode;
		}
		var (match, other) = (Guid.NewGuid(), Guid.NewGuid());
		var (write, read) = (await store.GetUploadLinkAsync(match, default), await store.GetDownloadLinkAsync(match, default));
		Assert.Null(await store.GetSizeAsync(match, default));
		Assert.Equal(HttpStatusCode.Created, await Put(write));
		Assert.Equal(HttpStatusCode.Created, await Put(write)); // Again, as when the answer got lost.
		Assert.Equal(3, await store.GetSizeAsync(match, default));
		Assert.Equal([1, 2, 3], await http.GetByteArrayAsync(read));

		Assert.Equal(HttpStatusCode.Forbidden, await Put(read));
		Assert.Equal(HttpStatusCode.Forbidden, (await http.GetAsync(write)).StatusCode);
		Assert.Equal(HttpStatusCode.Forbidden, (await http.DeleteAsync(write)).StatusCode);
		Assert.Equal(HttpStatusCode.Forbidden, await Put(new Uri(write.AbsoluteUri.Replace($"{match}", $"{other}"))));
		Assert.NotEqual(HttpStatusCode.OK, (await http.GetAsync(read.GetLeftPart(UriPartial.Path))).StatusCode);

		await store.DeleteAsync(match, default);
		await store.DeleteAsync(match, default);
		Assert.Null(await store.GetSizeAsync(match, default));
	}
}

public class SqlReplayTests(Database database) : IClassFixture<Database>
{
	readonly Clock clock = new();

	[SqlFact]
	public async Task RemembersMatchesAndTheirReplays()
	{
		var store = new SqlResultStore(new StatsOptions { ConnectionString = database.ConnectionString }, clock);
		const string Ann = "76561198000000001", Bob = "76561198000000002";
		var (older, newer) = (Sample.Parsed(null, Ann, Bob), Sample.Parsed(null, Bob, Ann) with { Rated = false, EndedBy = EndedBy.Leaving });
		await store.AddAsync(older, default);
		clock.Advance(3600);
		await store.AddAsync(newer, default);
		Assert.Null(await store.FindMatchAsync(Guid.NewGuid(), default));
		Assert.Equal((clock.Now.AddHours(-1), false), await store.FindMatchAsync(older.Id, default));
		await store.AddReplayAsync(older.Id, 3, 1234, default);
		await store.AddReplayAsync(older.Id, 4, 1234, default); // Too late.
		Assert.True((await store.FindMatchAsync(older.Id, default))!.Value.HasReplay);
		await Assert.ThrowsAsync<StoreUnavailableException>(() => store.AddReplayAsync(Guid.NewGuid(), 3, 1234, default));

		var now = clock.Now.UtcDateTime;
		Assert.Equal([
			new PastMatch(newer.Id, now, "Duel", "Drydock", 312, EndedBy.Leaving, false, 3, 5, long.Parse(Bob), null, null),
			new PastMatch(older.Id, now.AddHours(-1), "Duel", "Drydock", 312, EndedBy.Score, true, 5, 3, long.Parse(Bob), 20, 3),
		], await store.GetHistoryAsync(long.Parse(Ann), default));
		Assert.Empty(await store.GetHistoryAsync(76561198000000009, default));

		for (var more = 0; more < History.MaxMatches; ++more)
		{
			clock.Advance(60);
			await store.AddAsync(Sample.Parsed(null, Ann, Bob), default);
		}
		var last = await store.GetHistoryAsync(long.Parse(Ann), default);
		Assert.Equal(History.MaxMatches, last.Count);
		Assert.Equal(clock.Now.UtcDateTime, last[0].EndedAt);
		Assert.DoesNotContain(last, match => match.Id == newer.Id);
	}
}
