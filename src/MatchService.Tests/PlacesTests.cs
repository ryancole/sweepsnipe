using System.Net;
using System.Security.Cryptography;
using System.Text;
using Microsoft.AspNetCore.Builder;
using Microsoft.AspNetCore.Hosting;
using Microsoft.AspNetCore.Mvc.Testing;
using Microsoft.AspNetCore.TestHost;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging.Abstractions;

namespace MatchService.Tests;

class FakePlaces : IPlaceFinder
{
	public Dictionary<string, Place> Known { get; } = new() { ["1.1.1.1"] = new(40, -75), ["2.2.2.2"] = new(52, 13) };

	public Place? Find(IPAddress address) => Known.TryGetValue(address.ToString(), out var place) ? place : null;
}

public class PlacesTests
{
	[Fact]
	public void AreasAreAboutAsWideEverywhere()
	{
		Assert.Equal(PlayRegions.Of(new(40.7, -74)), PlayRegions.Of(new(42.4, -75.2)));
		Assert.NotEqual(PlayRegions.Of(new(40.7, -74)), PlayRegions.Of(new(34, -118.2)));
		Assert.NotEqual(PlayRegions.Of(new(2, 1)), PlayRegions.Of(new(2, 7)));
		Assert.Equal(PlayRegions.Of(new(89, 10)), PlayRegions.Of(new(89, 50))); // 10 degrees at the pole are nothing.
		Assert.Equal(PlayRegions.Of(new(10, 180)), PlayRegions.Of(new(10, -180)));
		foreach (var edge in new Place[] { new(90, 180), new(-90, -180), new(0, 179.999) })
		{
			Assert.InRange(PlayRegions.Of(edge), 0, 3571);
		}
	}

	[Fact]
	public void AveragesRunOnASphere()
	{
		var average = PlayRegions.Average(default, 0, new(40, -75));
		Assert.Equal((40, -75), (Math.Round(average.Latitude, 6), Math.Round(average.Longitude, 6)));
		average = PlayRegions.Average(average, 1, new(42, -75));
		Assert.Equal(41, average.Latitude, 3);
		average = PlayRegions.Average(average, 3, new(45, -75));
		Assert.Equal(42, average.Latitude, 2); // Three count three times as much as one.
		// Fiji is on both sides of 180 degrees. Plain numbers would average to the other side of the Earth.
		Assert.Equal(180, Math.Abs(PlayRegions.Average(new(-17, 179), 1, new(-17, -179)).Longitude), 3);
	}

	[Fact]
	public void DotsHideWhereHardlyAnyonePlays()
	{
		static PlayRegion Region(long players) => new() { Id = (int)players, Latitude = 40.123, Longitude = -75.678, Players = players };
		var dots = GlobeDot.From([Region(1000), Region(GlobeDot.MinPlayers), Region(GlobeDot.MinPlayers - 1)]);
		Assert.Equal(2, dots.Count);
		Assert.Equal(new GlobeDot(40.1, -75.7, 1), dots[0]);
		Assert.InRange(dots[1].Weight, 0.1, 0.4);
		Assert.Empty(GlobeDot.From([]));
	}

	[Fact]
	public void PlacesAreForgottenInTime()
	{
		var clock = new Clock();
		var places = new PlayerPlaces(new FakePlaces(), clock);
		var result = Sample.Parsed();
		places.Note("AAAA-2222", long.Parse(Sample.Ann), IPAddress.Parse("1.1.1.1"));
		places.Note("AAAA-2222", long.Parse(Sample.Bob), IPAddress.Parse("10.0.0.1"));
		Assert.Equal([new Place(40, -75)], places.Of("AAAA-2222", result));
		Assert.Equal([new Place(40, -75)], places.Of("AAAA-2222", result)); // The rematch.
		Assert.Empty(places.Of("BBBB-2222", result));
		clock.Now += TimeSpan.FromHours(6);
		places.Note("BBBB-2222", long.Parse(Sample.Bob), IPAddress.Parse("2.2.2.2"));
		Assert.Empty(places.Of("AAAA-2222", result));
	}

	[Fact]
	public void NothingIsKnownWithoutTheFile()
	{
		using var finder = new PlaceFinder(new PlaceOptions { Database = "missing.mmdb" }, NullLogger<PlaceFinder>.Instance);
		Assert.Null(finder.Find(IPAddress.Parse("8.8.8.8")));
	}

	/// <summary>Skipped unless scripts/server/get-places.ps1 has downloaded it.</summary>
	class FileFactAttribute : FactAttribute
	{
		public static readonly string Path = System.IO.Path.GetFullPath(System.IO.Path.Combine(AppContext.BaseDirectory, "../../../../MatchService/Data/places.mmdb"));

		public FileFactAttribute() => Skip = File.Exists(Path) ? null : "Needs scripts/server/get-places.ps1";
	}

	[FileFact]
	public void ReadsTheRealFile()
	{
		using var finder = new PlaceFinder(new PlaceOptions { Database = FileFactAttribute.Path }, NullLogger<PlaceFinder>.Instance);
		// The University of Cambridge, which has long had these addresses.
		var place = finder.Find(IPAddress.Parse("131.111.8.46"));
		Assert.Equal(place, finder.Find(IPAddress.Parse("::ffff:131.111.8.46")));
		Assert.NotNull(place);
		Assert.InRange(place.Value.Latitude, 50, 56);
		Assert.InRange(place.Value.Longitude, -4, 2);
		Assert.Equal(Math.Round(place.Value.Latitude), place.Value.Latitude);
		Assert.NotNull(finder.Find(IPAddress.Parse("2001:4860:4860::8888")));
		Assert.Null(finder.Find(IPAddress.Parse("192.168.1.20")));
		Assert.Null(finder.Find(IPAddress.IPv6Loopback));
	}
}

public class PlacesApiTests
{
	const string Code = "AAAA-2222";
	readonly FakeStore store = new();

	class OneMatch : IServerHost
	{
		public Task<Match> StartAsync(string code, MatchRequest request, string? player, CancellationToken cancel) => throw new NotSupportedException();
		public Task<bool> CancelAsync(string code, CancellationToken cancel) => throw new NotSupportedException();
		public Task<Match?> FindAsync(string code, CancellationToken cancel) => Task.FromResult(code == Code ? new Match(Code, MatchStatus.Ready, "1.2.3.4:7777") : null);
	}

	class FakeSteam() : SteamAuth(new SteamOptions(), new HttpClient())
	{
		public override Task<string?> VerifyAsync(string ticket, CancellationToken cancel) => Task.FromResult<string?>(ticket);
	}

	/// <summary>The test server has no addresses: takes them from a header.</summary>
	class Addresses : IStartupFilter
	{
		public Action<IApplicationBuilder> Configure(Action<IApplicationBuilder> next) => app =>
		{
			app.Use((context, then) =>
			{
				context.Connection.RemoteIpAddress = IPAddress.TryParse(context.Request.Headers["From-Address"], out var address) ? address : null;
				return then(context);
			});
			next(app);
		};
	}

	HttpClient Create() => new WebApplicationFactory<Program>().WithWebHostBuilder(web =>
	{
		web.UseSetting("Steam:ApiKey", "k");
		web.ConfigureTestServices(services =>
		{
			services.AddSingleton<IStartupFilter, Addresses>();
			services.AddSingleton<SteamAuth>(new FakeSteam());
			services.AddSingleton<IServerHost>(new OneMatch());
			services.AddSingleton<IPlaceFinder>(new FakePlaces());
			services.AddSingleton<IResultStore>(store);
		});
	}).CreateClient();

	[Fact]
	public async Task CountsWherePlayersJoinedFrom()
	{
		var client = Create();
		foreach (var (player, address) in new[] { (Sample.Ann, "1.1.1.1"), (Sample.Bob, "2.2.2.2") })
		{
			var join = new HttpRequestMessage(HttpMethod.Post, $"/matches/{Code}/pass");
			join.Headers.Add("Authorization", $"Steam {player}");
			join.Headers.Add("From-Address", address);
			Assert.Equal(HttpStatusCode.OK, (await client.SendAsync(join)).StatusCode);
		}
		Assert.Empty(store.Places); // Not before the match is over.

		var body = Sample.Result().ToJsonString();
		var result = new HttpRequestMessage(HttpMethod.Post, $"/matches/{Code}/results") { Content = new StringContent(body, Encoding.UTF8, "application/json") };
		result.Headers.Add("X-SweepSnipe-Signature", Convert.ToHexString(HMACSHA1.HashData(Encoding.ASCII.GetBytes(new PassSigner("k").KeyFor(Code)), Encoding.UTF8.GetBytes(body))));
		result.Headers.Add("From-Address", "3.3.3.3");
		Assert.Equal(HttpStatusCode.NoContent, (await client.SendAsync(result)).StatusCode);
		Assert.Equal([new Place(40, -75), new Place(52, 13)], store.Places);
	}

	[Fact]
	public async Task GivesPlayersTheDots()
	{
		store.Regions = [new PlayRegion { Id = 1, Latitude = 40.12, Longitude = -75.21, Players = 20 }, new PlayRegion { Id = 2, Players = 1 }];
		var client = Create();
		Assert.Equal(HttpStatusCode.Unauthorized, (await client.GetAsync("/regions")).StatusCode);
		var request = new HttpRequestMessage(HttpMethod.Get, "/regions");
		request.Headers.Add("Authorization", $"Steam {Sample.Ann}");
		var response = await client.SendAsync(request);
		Assert.Equal("""{"dots":[{"latitude":40.1,"longitude":-75.2,"weight":1}]}""", await response.Content.ReadAsStringAsync());
	}
}

public class SqlPlacesTests(Database database) : IClassFixture<Database>
{
	SqlResultStore Create() => new(new StatsOptions { ConnectionString = database.ConnectionString }, new Clock());

	[SqlFact]
	public async Task KeepsARunningAverageOfEachArea()
	{
		var store = Create();
		var first = Sample.Parsed();
		await store.AddAsync(first, default, [new(41, -74), new(52, 13)]);
		await store.AddAsync(Sample.Parsed(), default, [new(43, -74), new(43, -74)]);
		await store.AddAsync(first, default, [new(41, -74), new(52, 13)]); // Sent again: it's stored already.
		await store.AddAsync(Sample.Parsed(), default); // Nobody knows where from.
		var regions = await store.GetRegionsAsync(default);
		Assert.Equal([3, 1], regions.Select(region => region.Players));
		Assert.Equal(42.333, regions[0].Latitude, 2);
		Assert.Equal(-74, regions[0].Longitude, 6);
		Assert.Equal((52, 13), (Math.Round(regions[1].Latitude, 6), Math.Round(regions[1].Longitude, 6)));

		// Many at once, in either order, lose none.
		await Task.WhenAll(Enumerable.Range(0, 16).Select(n => store.AddAsync(Sample.Parsed(null, $"{76561198100000000 + 2 * n}", $"{76561198100000001 + 2 * n}"), default,
			n % 2 == 0 ? [new(-33, 151), new(35, 139)] : [new(35, 139), new(-33, 151)])));
		Assert.Equal([16, 16], (await store.GetRegionsAsync(default)).Take(2).Select(region => region.Players));
	}
}
