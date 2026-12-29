using System.Text.Json.Nodes;
using Microsoft.Extensions.Logging.Abstractions;

namespace MatchService.Tests;

public class AzureServerHostTests
{
	const string A = "AAAA-2222", B = "BBBB-3333", C = "CCCC-4444";
	readonly FakeAzure azure = new();
	readonly Clock clock = new();
	readonly AzureOptions options = new()
	{
		SubscriptionId = "sub", Location = "westus2", Registry = "reg.azurecr.io", Image = "sweepsnipe-server:abc", ServerIdentity = "/id/server", MaxServers = 2, ServiceUrl = "https://service",
	};
	AzureServerHost host;

	public AzureServerHostTests() => host = Create();

	AzureServerHost Create() => new(options, new Credential(), new HttpClient(azure.Handler), new PassSigner("secret"), clock, NullLogger<AzureServerHost>.Instance);
	Task<Match> Start(string code, string? player) => host.StartAsync(code, new MatchRequest("Drydock", 1, BotDifficulty.Hard), player, default);
	/// <summary>Past the cache.</summary>
	Task<Match?> Find(string code)
	{
		clock.Advance(3);
		return host.FindAsync(code, default);
	}

	[Fact]
	public async Task CreatesAServerThatCanEndAndCantOutliveItsLimit()
	{
		Assert.Equal(new Match(A, MatchStatus.Starting), await Start(A, "76561"));
		var group = azure.Groups[FakeAzure.Name(A)];
		Assert.Equal("Never", (string?)group["properties"]!["restartPolicy"]);
		Assert.Equal("UDP", (string?)group["properties"]!["ipAddress"]!["ports"]![0]!["protocol"]);
		Assert.Equal("reg.azurecr.io/sweepsnipe-server:abc", (string?)azure.Container(A)["image"]);
		Assert.Equal("76561", (string?)group["tags"]!["sweepsnipe-player"]);
		var variables = azure.Container(A)["environmentVariables"]!.AsArray();
		var key = Assert.Single(variables, v => v!["secureValue"] is not null)!;
		Assert.Equal("SWEEPSNIPE_PASS_KEY", (string?)key["name"]);
		Assert.Equal(new PassSigner("secret").KeyFor(A), (string?)key["secureValue"]);
		var env = variables.Where(v => v != key).ToDictionary(v => (string)v!["name"]!, v => (string)v!["value"]!);
		Assert.Equal(new Dictionary<string, string>
		{
			["MAP"] = "/Game/Maps/Drydock", ["BOTS"] = "1", ["BOT_DIFFICULTY"] = "Hard", ["PORT"] = "7777",
			["EMPTY_EXIT_SECONDS"] = "120", ["MAX_LIFE_SECONDS"] = "14400", ["SWEEPSNIPE_MATCH_CODE"] = A, ["SWEEPSNIPE_SERVICE_URL"] = "https://service",
		}, env);
	}

	[Fact]
	public async Task TellsAMatchmadeServerItsPlayers()
	{
		await host.StartAsync(A, new MatchRequest("Drydock") { MatchedPlayers = "1,2" }, null, default);
		var variable = Assert.Single(azure.Container(A)["environmentVariables"]!.AsArray(), v => (string?)v!["name"] == "SWEEPSNIPE_MATCHED_PLAYERS");
		Assert.Equal("1,2", (string?)variable!["value"]);
	}

	[Fact]
	public async Task GoesFromStartingToReadyToGone()
	{
		await Start(A, null);
		Assert.Equal(MatchStatus.Starting, (await Find(A))!.Status);
		azure.BecomeReady(A);
		Assert.Equal(new Match(A, MatchStatus.Ready, "20.1.2.3:7777"), await Find(A));
		// Azure drops old output, and the service can restart.
		azure.Logs[FakeAzure.Name(A)] = "later output";
		host = Create();
		Assert.Equal(MatchStatus.Ready, (await Find(A))!.Status);
		azure.Become(A, "Terminated");
		Assert.Null(await Find(A));
	}

	[Theory]
	[InlineData("Terminated", 0)]
	[InlineData("Running", 1)]
	public async Task EndingBeforeItsReadyIsAFailure(string state, int restarts)
	{
		await Start(A, null);
		azure.Become(A, state, restarts);
		Assert.Equal(MatchStatus.Failed, (await Find(A))!.Status);
	}

	[Fact]
	public async Task IsReadyEvenIfItCantBeTagged()
	{
		await Start(A, null);
		azure.BecomeReady(A);
		azure.RefusesTags = true;
		Assert.Equal(MatchStatus.Ready, (await Find(A))!.Status);
	}

	[Fact]
	public async Task UnknownCodesDontReachAzureOneByOne()
	{
		await Start(A, null);
		clock.Advance(3);
		await host.FindAsync(B, default);
		var before = azure.Handler.Requests.Count;
		for (var i = 0; i < 50; ++i)
		{
			Assert.Null(await host.FindAsync(i % 2 == 0 ? B : C, default));
		}
		Assert.Equal(before, azure.Handler.Requests.Count);
	}

	[Fact]
	public async Task KnowsNewServersAzureDoesntListYet()
	{
		azure.Unlisted.Add(FakeAzure.Name(A));
		await Start(A, "1");
		Assert.Equal(MatchStatus.Starting, (await Find(A))!.Status);
		await Assert.ThrowsAsync<AlreadyHostingException>(() => Start(B, "1"));
		await Start(B, "2");
		await Assert.ThrowsAsync<NoRoomException>(() => Start(C, "3"));
	}

	[Fact]
	public async Task LimitsServersAlsoWhenAskedAtOnce()
	{
		var starts = Enumerable.Range(0, 8).Select(i => Task.Run(() => Start(JoinCode.Create(), $"{i}"))).ToList();
		await Task.WhenAny(Task.WhenAll(starts));
		await Task.WhenAll(starts.Select(start => start.ContinueWith(_ => { })));
		Assert.Equal(2, azure.Groups.Count);
		Assert.All(starts.Where(start => start.IsFaulted), start => Assert.IsType<NoRoomException>(start.Exception!.InnerException));
	}

	[Fact]
	public async Task ServersThatEndedMakeRoomAtOnce()
	{
		await Start(A, "1");
		azure.Become(A, "Terminated");
		await Start(B, "1");
		Assert.Equal([FakeAzure.Name(B)], azure.Groups.Keys);
	}

	[Theory]
	[InlineData(false)]
	[InlineData(true)]
	public async Task CancellingMakesRoomAtOnce(bool deletesSlowly)
	{
		azure.DeletesSlowly = deletesSlowly;
		await Start(A, "1");
		Assert.True(await host.CancelAsync(A, default));
		Assert.Equal(deletesSlowly, azure.Groups.ContainsKey(FakeAzure.Name(A)));
		await Start(B, "1");
		Assert.Null(await Find(A));
		Assert.Equal(MatchStatus.Starting, (await Find(B))!.Status);
	}

	[Theory]
	[InlineData("EMPTY", true)]
	[InlineData("EMPTY OCCUPIED EMPTY", true)]
	[InlineData("EMPTY OCCUPIED", false)]
	[InlineData("OCCUPIED", false)]
	[InlineData("", false)] // It hasn't said, so it may not be.
	public async Task AHostCanReplaceAMatchThatsEmpty(string said, bool replaces)
	{
		options.MaxServers = 1;
		await Start(A, "1");
		azure.BecomeReady(A);
		await Find(A);
		azure.Logs[FakeAzure.Name(A)] += string.Concat(said.Split(' ').Select(word => $"SWEEPSNIPE {word}\n"));
		await Assert.ThrowsAsync<NoRoomException>(() => Start(C, "2")); // Not someone else's.
		if (replaces)
		{
			await Start(B, "1");
			Assert.Equal([FakeAzure.Name(B)], azure.Groups.Keys);
		}
		else
		{
			await Assert.ThrowsAsync<AlreadyHostingException>(() => Start(B, "1"));
			Assert.Single(azure.Groups);
		}
	}

	[Fact]
	public async Task OnlyCancelsWhatsStarting()
	{
		await Start(A, "1");
		azure.BecomeReady(A);
		Assert.Equal(MatchStatus.Ready, (await Find(A))!.Status);
		Assert.False(await host.CancelAsync(A, default));
		Assert.False(await host.CancelAsync(B, default));
		Assert.Single(azure.Groups);
	}

	[Fact]
	public async Task GivingUpWhileAskingDeletesTheServer()
	{
		using var cancel = new CancellationTokenSource();
		azure.Created = cancel.Cancel;
		await Assert.ThrowsAnyAsync<OperationCanceledException>(() => host.StartAsync(A, new MatchRequest("Drydock"), "1", cancel.Token));
		Assert.Empty(azure.Groups);
		azure.Created = null;
		await Start(B, "1");
	}

	[Fact]
	public async Task ARefusedCreateDoesntCount()
	{
		azure.RefusesCreate = true;
		await Assert.ThrowsAsync<InvalidOperationException>(() => Start(A, "1"));
		azure.RefusesCreate = false;
		await Start(B, "1");
	}

	[Fact]
	public async Task SweepKeepsAMatchThatsRunning()
	{
		await Start(A, null);
		azure.BecomeReady(A);
		await host.DeleteEndedAsync(default); // Nobody has asked whether it's ready.
		azure.Logs.Clear();
		clock.Advance(3600);
		await host.DeleteEndedAsync(default);
		Assert.Single(azure.Groups);
		clock.Advance(4 * 3600);
		await host.DeleteEndedAsync(default);
		Assert.Empty(azure.Groups);
	}

	[Fact]
	public async Task SweepDeletesServersThatNeverGotReady()
	{
		await Start(A, null);
		azure.Become(A, "Waiting");
		clock.Advance(299);
		await host.DeleteEndedAsync(default);
		Assert.Single(azure.Groups);
		clock.Advance(1);
		await host.DeleteEndedAsync(default);
		Assert.Empty(azure.Groups);
	}

	[Fact]
	public async Task SweepLeavesOtherContainersAlone()
	{
		azure.Groups["sweepsnipe-ci"] = new JsonObject { ["name"] = "sweepsnipe-ci", ["properties"] = new JsonObject { ["provisioningState"] = "Failed" } };
		azure.Groups["other"] = new JsonObject
		{
			["name"] = "other", ["tags"] = new JsonObject { ["sweepsnipe-code"] = A, ["sweepsnipe-created"] = "1577836800" },
		};
		clock.Advance(1e6);
		await host.DeleteEndedAsync(default);
		Assert.Equal(2, azure.Groups.Count);
	}
}
