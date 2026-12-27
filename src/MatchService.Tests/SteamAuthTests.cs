using System.Net;

namespace MatchService.Tests;

public class SteamAuthTests
{
	static (SteamAuth, Handler) Create(string answer, HttpStatusCode status = HttpStatusCode.OK)
	{
		var handler = new Handler((_, _) => Handler.Json(answer, status));
		return (new SteamAuth(new SteamOptions { ApiKey = "secret" }, new HttpClient(handler)), handler);
	}

	[Fact]
	public async Task ReturnsWhoSteamSays()
	{
		var (auth, handler) = Create("""{"response":{"params":{"result":"OK","steamid":"76561198000000001","ownersteamid":"1","vacbanned":false}}}""");
		Assert.Equal("76561198000000001", await auth.VerifyAsync("14AB", default));
		var request = Assert.Single(handler.Requests);
		Assert.Equal("https://partner.steam-api.com/ISteamUserAuth/AuthenticateUserTicket/v1/?appid=480&ticket=14AB&identity=sweepsnipe-match-service",
			request.RequestUri!.ToString());
		Assert.Equal("secret", Assert.Single(request.Headers.GetValues("x-webapi-key")));
	}

	[Fact]
	public async Task RefusesTicketsSteamRefuses()
	{
		var (auth, _) = Create("""{"response":{"error":{"errorcode":101,"errordesc":"Invalid ticket"}}}""");
		Assert.Null(await auth.VerifyAsync("14AB", default));
	}

	[Theory]
	[InlineData("")]
	[InlineData("abc")]
	[InlineData("14AB&appid=1")]
	[InlineData("14AB\n")]
	public async Task DoesntAskSteamAboutWhatIsntATicket(string ticket)
	{
		var (auth, handler) = Create("{}");
		Assert.Null(await auth.VerifyAsync(ticket, default));
		Assert.Empty(handler.Requests);
	}

	[Theory]
	[InlineData("{}", HttpStatusCode.OK)]
	[InlineData("", HttpStatusCode.Forbidden)]
	public async Task ThrowsIfSteamDoesntSay(string answer, HttpStatusCode status)
	{
		var (auth, _) = Create(answer, status);
		await Assert.ThrowsAnyAsync<Exception>(() => auth.VerifyAsync("14AB", default));
	}

	[Fact]
	public void APublicServiceNeedsAKeyAndAListWithTheTestApp()
	{
		Assert.Throws<InvalidOperationException>(() => new SteamOptions { AllowedHosts = "1" }.Validate());
		Assert.Throws<InvalidOperationException>(() => new SteamOptions { ApiKey = "k" }.Validate());
		new SteamOptions { ApiKey = "k", AllowedHosts = "1" }.Validate();
		new SteamOptions { ApiKey = "k", AppId = 12345 }.Validate();
	}

	[Fact]
	public void StartsComeBackAfterAnHour()
	{
		var clock = new Clock();
		var limiter = new StartLimiter(2, clock);
		Assert.True(limiter.TryTake("1"));
		clock.Advance(1800);
		Assert.True(limiter.TryTake("1"));
		Assert.False(limiter.TryTake("1"));
		Assert.True(limiter.TryTake("2"));
		limiter.GiveBack("1");
		Assert.True(limiter.TryTake("1"));
		clock.Advance(1800);
		Assert.True(limiter.TryTake("1"));
		Assert.False(limiter.TryTake("1"));
	}
}
