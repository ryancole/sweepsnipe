using System.Net;
using System.Net.Http.Json;
using Microsoft.AspNetCore.Hosting;
using Microsoft.AspNetCore.Mvc.Testing;
using Microsoft.AspNetCore.TestHost;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;

namespace MatchService.Tests;

public class ApiTests
{
	class FakeHost : IServerHost
	{
		public List<string?> Players { get; } = [];
		public Match Answer { get; set; } = new("AAAA-2222", MatchStatus.Starting);
		public Exception? Error { get; set; }

		public Task<Match> StartAsync(string code, MatchRequest request, string? player, CancellationToken cancel)
		{
			Players.Add(player);
			return Error is null ? Task.FromResult(Answer) : Task.FromException<Match>(Error);
		}

		public Task<bool> CancelAsync(string code, CancellationToken cancel) => Task.FromResult(code == Answer.Code && Answer.Status == MatchStatus.Starting);

		public Task<Match?> FindAsync(string code, CancellationToken cancel) => Task.FromResult(code == Answer.Code ? Answer : null);
	}

	/// <summary>A ticket is the hexadecimal of the player's name here; "ee" breaks Steam, "00" isn't valid.</summary>
	class FakeSteam() : SteamAuth(new SteamOptions(), new HttpClient())
	{
		public override Task<string?> VerifyAsync(string ticket, CancellationToken cancel) =>
			ticket == "ee" ? throw new HttpRequestException() : Task.FromResult(ticket == "00" ? null : ticket);
	}

	readonly FakeHost host = new();

	HttpClient Create(bool isPublic, params (string, string)[] settings) => new WebApplicationFactory<Program>().WithWebHostBuilder(web =>
	{
		if (isPublic)
		{
			settings = [("ServerHost", "Azure"), ("Azure:SubscriptionId", "s"), ("Azure:Location", "l"), ("Azure:Registry", "r"), ("Azure:Image", "i"),
				("Azure:ServerIdentity", "d"), ("Steam:ApiKey", "k"), ("Steam:AllowedHosts", "11, 22,ee,00"), .. settings];
		}
		foreach (var (key, value) in settings)
		{
			web.UseSetting(key, value);
		}
		web.ConfigureTestServices(services =>
		{
			services.AddSingleton<IServerHost>(host);
			services.AddSingleton<SteamAuth>(new FakeSteam());
			foreach (var sweeper in services.Where(service => service.ImplementationType == typeof(AzureSweeper)).ToList())
			{
				services.Remove(sweeper);
			}
		});
	}).CreateClient();

	static async Task<HttpStatusCode> Post(HttpClient client, string? ticket, string? from = null, object? body = null)
	{
		var request = new HttpRequestMessage(HttpMethod.Post, "/matches") { Content = JsonContent.Create(body ?? new { map = "Drydock", bots = 1, botDifficulty = "Hard" }) };
		if (ticket is not null)
		{
			request.Headers.Add("Authorization", $"Steam {ticket}");
		}
		if (from is not null)
		{
			request.Headers.Add("X-Forwarded-For", from);
		}
		return (await client.SendAsync(request)).StatusCode;
	}

	[Fact]
	public async Task DockerAnswersTheGameAsBefore()
	{
		host.Answer = new Match("AAAA-2222", MatchStatus.Ready, "127.0.0.1:5000");
		var client = Create(false);
		Assert.Equal(HttpStatusCode.Created, await Post(client, null));
		Assert.Null(Assert.Single(host.Players));
		Assert.Equal("""{"code":"AAAA-2222","status":"ready","address":"127.0.0.1:5000"}""", await client.GetStringAsync("/matches/AAAA-2222"));
		Assert.Equal(HttpStatusCode.NotFound, (await client.GetAsync("/matches/BBBB-2222")).StatusCode);
	}

	[Fact]
	public async Task AMatchThatsStartingHasNoAddress()
	{
		var client = Create(true);
		Assert.Equal(HttpStatusCode.Accepted, await Post(client, "11"));
		Assert.Equal("11", Assert.Single(host.Players));
		Assert.Equal("""{"code":"AAAA-2222","status":"starting"}""", await client.GetStringAsync("/matches/AAAA-2222"));
	}

	[Fact]
	public async Task CancelsAMatchThatsStarting()
	{
		var client = Create(true);
		Assert.Equal(HttpStatusCode.NoContent, (await client.DeleteAsync("/matches/AAAA-2222")).StatusCode);
		Assert.Equal(HttpStatusCode.NotFound, (await client.DeleteAsync("/matches/BBBB-2222")).StatusCode);
		Assert.Equal(HttpStatusCode.NotFound, (await client.DeleteAsync("/matches/nonsense")).StatusCode);
	}

	[Theory]
	[InlineData(null, HttpStatusCode.Unauthorized)]
	[InlineData("00", HttpStatusCode.Unauthorized)]
	[InlineData("33", HttpStatusCode.Forbidden)]
	[InlineData("ee", HttpStatusCode.BadGateway)]
	public async Task WithAListOnlyThosePlayersHost(string? ticket, HttpStatusCode status)
	{
		Assert.Equal(status, await Post(Create(true), ticket));
		Assert.Empty(host.Players);
	}

	[Theory]
	[InlineData(null, HttpStatusCode.Unauthorized)]
	[InlineData("00", HttpStatusCode.Unauthorized)]
	[InlineData("33", HttpStatusCode.Accepted)]
	public async Task WithoutAListAnyoneWithAValidTicketHosts(string? ticket, HttpStatusCode status) =>
		Assert.Equal(status, await Post(Create(true, ("Steam:AllowedHosts", "")), ticket));

	[Theory]
	[InlineData("Drydock?Bots=9", 0)]
	[InlineData("Drydock\n", 0)]
	[InlineData("Drydock", 9)]
	public async Task RefusesBadRequests(string map, int bots)
	{
		Assert.Equal(HttpStatusCode.BadRequest, await Post(Create(true), "11", body: new { map, bots }));
		Assert.Empty(host.Players);
	}

	[Fact]
	public async Task RefusedStartsDontCountAgainstThePlayer()
	{
		var client = Create(true, ("Limits:StartsPerPlayerPerHour", "1"));
		host.Error = new AlreadyHostingException();
		Assert.Equal(HttpStatusCode.Conflict, await Post(client, "11"));
		host.Error = new NoRoomException();
		Assert.Equal(HttpStatusCode.ServiceUnavailable, await Post(client, "11"));
		host.Error = null;
		Assert.Equal(HttpStatusCode.Accepted, await Post(client, "11"));
		Assert.Equal(HttpStatusCode.TooManyRequests, await Post(client, "11"));
		Assert.Equal(HttpStatusCode.Accepted, await Post(client, "22"));
	}

	[Fact]
	public async Task LimitsAddressesByWhatAzureSaysNotTheCaller()
	{
		var client = Create(true, ("Limits:HostingPerAddressPerMinute", "2"));
		Assert.Equal(HttpStatusCode.Unauthorized, await Post(client, null, "1.1.1.1, 9.9.9.9"));
		Assert.Equal(HttpStatusCode.Unauthorized, await Post(client, null, "2.2.2.2, 9.9.9.9"));
		Assert.Equal(HttpStatusCode.TooManyRequests, await Post(client, null, "3.3.3.3, 9.9.9.9"));
		Assert.Equal(HttpStatusCode.Unauthorized, await Post(client, null, "3.3.3.3, 8.8.8.8"));
	}

	[Fact]
	public async Task LimitsLookups()
	{
		var client = Create(true, ("Limits:LookupsPerAddressPerMinute", "1"));
		Assert.Equal(HttpStatusCode.NotFound, (await client.GetAsync("/matches/BBBB-2222")).StatusCode);
		Assert.Equal(HttpStatusCode.TooManyRequests, (await client.GetAsync("/matches/BBBB-2222")).StatusCode);
		Assert.Equal(HttpStatusCode.OK, (await client.GetAsync("/health")).StatusCode);
	}

	[Theory]
	[InlineData("Steam:ApiKey", "")]
	[InlineData("Azure:Image", "")]
	[InlineData("ServerHost", "azure?")]
	public void DoesntStartWithoutItsProtection(string setting, string value) =>
		Assert.ThrowsAny<Exception>(() => Create(true, (setting, value)));
}
