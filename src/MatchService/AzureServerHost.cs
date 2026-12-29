using System.Collections.Concurrent;
using System.Globalization;
using System.Net;
using System.Net.Http.Headers;
using System.Text;
using System.Text.Json.Nodes;
using Azure.Core;

namespace MatchService;

public class AzureOptions
{
	public string SubscriptionId { get; set; } = "";
	public string ResourceGroup { get; set; } = "sweepsnipe-rg";
	public string Location { get; set; } = "";
	/// <summary>The registry's host name.</summary>
	public string Registry { get; set; } = "";
	/// <summary>The server image, as repository:tag in the registry.</summary>
	public string Image { get; set; } = "";
	/// <summary>Resource id of the identity servers pull their image with.</summary>
	public string ServerIdentity { get; set; } = "";
	/// <summary>Client id of the service's own identity. Empty on a developer's machine, which uses "az login".</summary>
	public string ServiceIdentityClientId { get; set; } = "";

	public double Cpu { get; set; } = 1;
	public double MemoryGb { get; set; } = 2;

	public int MaxServers { get; set; } = 4;
	public int MaxServersPerPlayer { get; set; } = 1;
	/// <summary>A server that isn't ready after this long, pulling its image included, has failed.</summary>
	public int StartTimeoutSeconds { get; set; } = 300;
	/// <summary>A server without players ends after this long.</summary>
	public int EmptyExitSeconds { get; set; } = 120;
	/// <summary>This service, as servers reach it to report results. Empty: they don't.</summary>
	public string ServiceUrl { get; set; } = "";
	/// <summary>A server ends after this long, whoever is playing.</summary>
	public int MaxLifeSeconds { get; set; } = 4 * 60 * 60;

	public void Validate()
	{
		foreach (var (name, value) in new[] { ("SubscriptionId", SubscriptionId), ("ResourceGroup", ResourceGroup), ("Location", Location),
			("Registry", Registry), ("Image", Image), ("ServerIdentity", ServerIdentity) })
		{
			if (string.IsNullOrWhiteSpace(value))
			{
				throw new InvalidOperationException($"Azure:{name} isn't set.");
			}
		}
		if (MaxLifeSeconds <= 0 || EmptyExitSeconds <= 0 || StartTimeoutSeconds <= 0)
		{
			throw new InvalidOperationException("Azure: servers need a limit on every time, or they could run, and cost, forever.");
		}
	}
}

/// <summary>
/// Runs each server as an Azure container instance with an address of its own, through Azure's REST API. Tags on the
/// container groups record whose match it is and whether it's ready. Only one copy of the service may run: counting
/// servers and starting one is safe from overlapping only within it.
/// </summary>
public sealed class AzureServerHost(AzureOptions options, TokenCredential credential, HttpClient http, PassSigner passes, TimeProvider time,
	ILogger<AzureServerHost> log)
	: IServerHost, IDisposable
{
	const string ApiVersion = "api-version=2025-09-01";
	const string CodeTag = "sweepsnipe-code";
	const string PlayerTag = "sweepsnipe-player";
	/// <summary>In Unix seconds: Azure rewrites dates.</summary>
	const string CreatedTag = "sweepsnipe-created";
	const string ReadyTag = "sweepsnipe-ready";
	const int GamePort = 7777;
	/// <summary>What a server prints once it takes players (ASweepSnipeGameMode::StartPlay).</summary>
	const string ReadyLine = "SWEEPSNIPE READY";
	/// <summary>What it prints once nobody has been in it for a few seconds, and when someone is again (ExitWhenEmpty).</summary>
	const string EmptyLine = "SWEEPSNIPE EMPTY";
	const string OccupiedLine = "SWEEPSNIPE OCCUPIED";

	static readonly TokenRequestContext Scope = new(["https://management.azure.com/.default"]);
	/// <summary>How long answers from Azure are used again, so that many players asking don't become many calls.</summary>
	static readonly TimeSpan CacheTime = TimeSpan.FromSeconds(2);
	/// <summary>How long Azure may take to list a server that was just created, or stop listing one that was deleted.</summary>
	static readonly TimeSpan ListDelay = TimeSpan.FromMinutes(1);
	/// <summary>What the server gets to end itself before the sweep does it.</summary>
	static readonly TimeSpan LifeGrace = TimeSpan.FromMinutes(2);

	record Server(string Code, string? Player, DateTimeOffset Created, bool Ready, JsonObject Group);
	record Cached<T>(DateTimeOffset At, Task<T> Value);

	readonly string groupsUrl = $"https://management.azure.com/subscriptions/{options.SubscriptionId}/resourceGroups/{options.ResourceGroup}"
		+ "/providers/Microsoft.ContainerInstance/containerGroups";
	readonly SemaphoreSlim starting = new(1);
	/// <summary>Servers started a moment ago, which Azure may not list yet.</summary>
	readonly ConcurrentDictionary<string, (string? Player, DateTimeOffset At)> recent = new();
	/// <summary>Servers deleted a moment ago, which Azure may still list.</summary>
	readonly ConcurrentDictionary<string, DateTimeOffset> deleted = new();
	/// <summary>Only for servers Azure lists, so there are never many.</summary>
	readonly ConcurrentDictionary<string, Cached<Match?>> found = new();
	Cached<List<Server>>? listed;

	public void Dispose() => starting.Dispose();

	static string NameOf(string code) => $"sweepsnipe-{code.ToLowerInvariant()}-ci";
	string UrlOf(string code, string path = "") => $"{groupsUrl}/{NameOf(code)}{path}?{ApiVersion}";

	public async Task<Match> StartAsync(string code, MatchRequest request, string? player, CancellationToken cancel)
	{
		await starting.WaitAsync(cancel);
		try
		{
			if (Refusal(await ListAsync(cancel), player) is not null
				// Servers that have ended count until they're deleted.
				&& Refusal(await SweepAsync(cancel), player) is not null
				// So does one its host has left, until it ends itself.
				&& Refusal(await DeleteEmptyAsync(player, cancel), player) is { } refusal)
			{
				throw refusal;
			}
			// Not cancelled halfway: it would leave a server nobody knows the code of.
			await CreateAsync(code, request, player);
			recent[code] = (player, time.GetUtcNow());
			if (cancel.IsCancellationRequested)
			{
				await DeleteAsync(code, "the player gave up", CancellationToken.None);
				cancel.ThrowIfCancellationRequested();
			}
		}
		finally
		{
			starting.Release();
		}
		log.LogInformation("Match {Code} on {Map} is starting for {Player}", code, request.Map, player);
		return new Match(code, MatchStatus.Starting);
	}

	public async Task<bool> CancelAsync(string code, CancellationToken cancel)
	{
		// Before any start that comes after it, so the player can have another server at once.
		await starting.WaitAsync(cancel);
		try
		{
			// Whether it's tagged as ready, not whether it is: until then nobody has been told its address.
			if (await GetAsync(code, cancel) is not { Ready: false })
			{
				return false;
			}
			await DeleteAsync(code, "the player gave up", CancellationToken.None);
			return true;
		}
		finally
		{
			starting.Release();
		}
	}

	/// <summary>Why another server can't start next to these, if so.</summary>
	Exception? Refusal(List<Server> servers, string? player)
	{
		foreach (var (code, start) in recent)
		{
			if (time.GetUtcNow() - start.At >= ListDelay)
			{
				recent.TryRemove(code, out _);
			}
		}
		var players = servers.Select(server => server.Player)
			.Concat(recent.Where(start => servers.All(server => server.Code != start.Key)).Select(start => start.Value.Player))
			.ToList();
		if (player is not null && players.Count(other => other == player) >= options.MaxServersPerPlayer)
		{
			return new AlreadyHostingException();
		}
		return players.Count >= options.MaxServers ? new NoRoomException() : null;
	}

	public async Task<Match?> FindAsync(string code, CancellationToken cancel)
	{
		var list = listed;
		if (list is null || time.GetUtcNow() - list.At >= CacheTime)
		{
			// Shared with others asking, so not cancelled with this one.
			listed = list = new(time.GetUtcNow(), ListAsync(CancellationToken.None));
		}
		if ((await list.Value.WaitAsync(cancel)).All(server => server.Code != code))
		{
			return recent.TryGetValue(code, out var start) && time.GetUtcNow() - start.At < ListDelay ? new Match(code, MatchStatus.Starting) : null;
		}
		if (!found.TryGetValue(code, out var match) || time.GetUtcNow() - match.At >= CacheTime)
		{
			found[code] = match = new(time.GetUtcNow(), LookUpAsync(code));
		}
		return await match.Value.WaitAsync(cancel);
	}

	async Task<Match?> LookUpAsync(string code)
	{
		if (await GetAsync(code, CancellationToken.None) is not { } server)
		{
			return null;
		}
		var ended = HasEnded(server);
		var ready = server.Ready || !ended && await CheckReadyAsync(server, CancellationToken.None);
		if (ended)
		{
			return ready ? null : new Match(code, MatchStatus.Failed);
		}
		if (ready && (string?)server.Group["properties"]?["ipAddress"]?["ip"] is { Length: > 0 } ip)
		{
			return new Match(code, MatchStatus.Ready, $"{ip}:{GamePort}");
		}
		return new Match(code, !ready && IsStartOverdue(server) ? MatchStatus.Failed : MatchStatus.Starting);
	}

	/// <summary>Delete servers that have ended, never got ready or are too old.</summary>
	public async Task DeleteEndedAsync(CancellationToken cancel) => await SweepAsync(cancel);

	/// <summary>Returns the servers it left.</summary>
	async Task<List<Server>> SweepAsync(CancellationToken cancel)
	{
		var left = new List<Server>();
		foreach (var listedServer in await ListAsync(cancel))
		{
			try
			{
				// The list doesn't say what state containers are in.
				if (await GetAsync(listedServer.Code, cancel) is { } server && !await DeleteIfEndedAsync(server, cancel))
				{
					left.Add(server);
				}
			}
			catch (Exception error) when (!cancel.IsCancellationRequested)
			{
				log.LogError(error, "Couldn't check on match {Code}", listedServer.Code);
				left.Add(listedServer);
			}
		}
		return left;
	}

	/// <summary>Deletes this player's servers that nobody is in, and returns all others.</summary>
	async Task<List<Server>> DeleteEmptyAsync(string? player, CancellationToken cancel)
	{
		var left = await ListAsync(cancel);
		foreach (var server in left.Where(server => player is not null && server.Player == player && server.Ready).ToList())
		{
			var output = await ReadOutputAsync(server.Code, cancel) ?? "";
			if (output.LastIndexOf(EmptyLine, StringComparison.Ordinal) > output.LastIndexOf(OccupiedLine, StringComparison.Ordinal))
			{
				await DeleteAsync(server.Code, "its host is starting another, and it's empty", cancel);
				left.Remove(server);
			}
		}
		return left;
	}

	async Task<bool> DeleteIfEndedAsync(Server server, CancellationToken cancel)
	{
		string why;
		if (HasEnded(server))
		{
			why = "it has ended";
		}
		else if (time.GetUtcNow() - server.Created >= TimeSpan.FromSeconds(options.MaxLifeSeconds) + LifeGrace)
		{
			why = "it's too old";
		}
		// Also marks it ready, in case nobody has asked.
		else if (!server.Ready && !await CheckReadyAsync(server, cancel) && IsStartOverdue(server))
		{
			why = "it never got ready";
		}
		else
		{
			return false;
		}
		await DeleteAsync(server.Code, why, cancel);
		return true;
	}

	async Task DeleteAsync(string code, string why, CancellationToken cancel)
	{
		using var response = await SendAsync(HttpMethod.Delete, UrlOf(code), null, cancel);
		if (response.StatusCode != HttpStatusCode.NotFound)
		{
			await CheckAsync(response, "delete a server");
		}
		deleted[code] = time.GetUtcNow();
		recent.TryRemove(code, out _);
		found.TryRemove(code, out _);
		listed = null;
		log.LogInformation("Deleted match {Code}: {Why}", code, why);
	}

	bool IsStartOverdue(Server server) => time.GetUtcNow() - server.Created >= TimeSpan.FromSeconds(options.StartTimeoutSeconds);

	static bool HasEnded(Server server)
	{
		var properties = server.Group["properties"];
		var container = properties?["containers"]?[0]?["properties"]?["instanceView"];
		return (string?)properties?["provisioningState"] == "Failed"
			|| (string?)properties?["instanceView"]?["state"] is "Stopped" or "Failed" or "Succeeded"
			|| (string?)container?["currentState"]?["state"] == "Terminated"
			// Azure may restart one that crashed, whatever its restart policy. Its match is lost.
			|| (int?)container?["restartCount"] > 0;
	}

	/// <summary>Looks for the ready line in the server's output, and tags the server if it's there: Azure drops old output.</summary>
	async Task<bool> CheckReadyAsync(Server server, CancellationToken cancel)
	{
		if (await ReadOutputAsync(server.Code, cancel) is not { } output || !output.Contains(ReadyLine, StringComparison.Ordinal))
		{
			return false;
		}
		try
		{
			var tags = server.Group["tags"]!.DeepClone().AsObject();
			tags[ReadyTag] = "true";
			using var response = await SendAsync(HttpMethod.Patch, UrlOf(server.Code), new JsonObject { ["tags"] = tags }, cancel);
			await CheckAsync(response, "tag a server");
			log.LogInformation("Match {Code} is ready", server.Code);
		}
		catch (Exception error) when (!cancel.IsCancellationRequested)
		{
			log.LogWarning(error, "Couldn't tag match {Code} as ready; trying again later", server.Code);
		}
		return true;
	}

	/// <summary>What a server has printed. Null if there's none to get, as before its container runs.</summary>
	async Task<string?> ReadOutputAsync(string code, CancellationToken cancel)
	{
		using var response = await SendAsync(HttpMethod.Get, UrlOf(code, "/containers/server/logs"), null, cancel);
		return response.IsSuccessStatusCode ? (string?)(await ReadAsync(response, cancel))["content"] : null;
	}

	/// <summary>The container groups that are matches.</summary>
	async Task<List<Server>> ListAsync(CancellationToken cancel)
	{
		var servers = new List<Server>();
		for (var url = $"{groupsUrl}?{ApiVersion}"; !string.IsNullOrEmpty(url);)
		{
			using var response = await SendAsync(HttpMethod.Get, url, null, cancel);
			await CheckAsync(response, "list servers");
			var page = await ReadAsync(response, cancel);
			servers.AddRange(page["value"]!.AsArray().Select(group => Parse(group!.AsObject())).OfType<Server>());
			url = (string?)page["nextLink"];
		}
		foreach (var (code, at) in deleted)
		{
			if (time.GetUtcNow() - at >= ListDelay)
			{
				deleted.TryRemove(code, out _);
			}
		}
		servers.RemoveAll(server => deleted.ContainsKey(server.Code));
		return servers;
	}

	async Task<Server?> GetAsync(string code, CancellationToken cancel)
	{
		using var response = await SendAsync(HttpMethod.Get, UrlOf(code), null, cancel);
		if (response.StatusCode == HttpStatusCode.NotFound)
		{
			return null;
		}
		await CheckAsync(response, "look up a server");
		return Parse(await ReadAsync(response, cancel));
	}

	/// <summary>Null for a container group that isn't a match of ours, which is then never touched.</summary>
	static Server? Parse(JsonObject group)
	{
		var tags = group["tags"];
		return (string?)tags?[CodeTag] is { } code && JoinCode.IsValid(code)
			&& string.Equals((string?)group["name"], NameOf(code), StringComparison.OrdinalIgnoreCase)
			&& long.TryParse((string?)tags[CreatedTag], NumberStyles.None, CultureInfo.InvariantCulture, out var created)
			? new Server(code, (string?)tags[PlayerTag], DateTimeOffset.FromUnixTimeSeconds(created), (string?)tags[ReadyTag] == "true", group)
			: null;
	}

	async Task CreateAsync(string code, MatchRequest request, string? player)
	{
		static JsonObject Variable(string name, object value) =>
			new() { ["name"] = name, ["value"] = Convert.ToString(value, CultureInfo.InvariantCulture) };
		// Azure never shows a secure value again.
		static JsonObject Secret(string name, string value) => new() { ["name"] = name, ["secureValue"] = value };
		static JsonArray Port() => [new JsonObject { ["port"] = GamePort, ["protocol"] = "UDP" }];

		var tags = new JsonObject { [CodeTag] = code, [CreatedTag] = time.GetUtcNow().ToUnixTimeSeconds().ToString(CultureInfo.InvariantCulture) };
		if (player is not null)
		{
			tags[PlayerTag] = player;
		}
		var variables = new JsonArray(
			Variable("MAP", $"/Game/Maps/{request.Map}"),
			Variable("BOTS", request.Bots),
			Variable("BOT_DIFFICULTY", request.BotDifficulty),
			Variable("PORT", GamePort),
			Variable("EMPTY_EXIT_SECONDS", options.EmptyExitSeconds),
			Variable("MAX_LIFE_SECONDS", options.MaxLifeSeconds),
			Variable(ReportVariables.Code, code),
			Variable(ReportVariables.Url, options.ServiceUrl),
			Secret(PassSigner.KeyVariable, passes.KeyFor(code)));
		if (request.MatchedPlayers is { } players)
		{
			variables.Add(Variable(MatchedPlayers.Variable, players));
		}
		var group = new JsonObject
		{
			["location"] = options.Location,
			["tags"] = tags,
			["identity"] = new JsonObject
			{
				["type"] = "UserAssigned",
				["userAssignedIdentities"] = new JsonObject { [options.ServerIdentity] = new JsonObject() },
			},
			["properties"] = new JsonObject
			{
				["osType"] = "Linux",
				["restartPolicy"] = "Never",
				["imageRegistryCredentials"] = new JsonArray(new JsonObject { ["server"] = options.Registry, ["identity"] = options.ServerIdentity }),
				["ipAddress"] = new JsonObject { ["type"] = "Public", ["ports"] = Port() },
				["containers"] = new JsonArray(new JsonObject
				{
					["name"] = "server",
					["properties"] = new JsonObject
					{
						["image"] = $"{options.Registry}/{options.Image}",
						["ports"] = Port(),
						["resources"] = new JsonObject { ["requests"] = new JsonObject { ["cpu"] = options.Cpu, ["memoryInGB"] = options.MemoryGb } },
						["environmentVariables"] = variables,
					},
				}),
			},
		};
		using var response = await SendAsync(HttpMethod.Put, UrlOf(code), group, CancellationToken.None);
		await CheckAsync(response, "create a server");
	}

	async Task<HttpResponseMessage> SendAsync(HttpMethod method, string url, JsonObject? body, CancellationToken cancel)
	{
		using var request = new HttpRequestMessage(method, url);
		request.Headers.Authorization = new AuthenticationHeaderValue("Bearer", (await credential.GetTokenAsync(Scope, cancel)).Token);
		// Not JsonContent, which goes out in chunks: Azure refuses those when changing tags.
		request.Content = body is null ? null : new StringContent(body.ToJsonString(), Encoding.UTF8, "application/json");
		return await http.SendAsync(request, cancel);
	}

	static async Task<JsonObject> ReadAsync(HttpResponseMessage response, CancellationToken cancel) =>
		(await JsonNode.ParseAsync(await response.Content.ReadAsStreamAsync(cancel), cancellationToken: cancel))!.AsObject();

	static async Task CheckAsync(HttpResponseMessage response, string what)
	{
		if (!response.IsSuccessStatusCode)
		{
			throw new InvalidOperationException($"Azure couldn't {what} ({(int)response.StatusCode}): {await response.Content.ReadAsStringAsync()}");
		}
	}
}

/// <summary>Deletes servers that are done, every minute.</summary>
public sealed class AzureSweeper(AzureServerHost host, ILogger<AzureSweeper> log) : BackgroundService
{
	protected override async Task ExecuteAsync(CancellationToken stopping)
	{
		using var timer = new PeriodicTimer(TimeSpan.FromMinutes(1));
		do
		{
			try
			{
				await host.DeleteEndedAsync(stopping);
			}
			catch (Exception error) when (!stopping.IsCancellationRequested)
			{
				log.LogError(error, "Couldn't check on the servers");
			}
		}
		while (await timer.WaitForNextTickAsync(stopping));
	}
}
