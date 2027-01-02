// Starts a dedicated server for each match and tells players where it is. The game's side is Online/MatchService.
//
//   POST /matches {"map": "Drydock"}
//     ->  201 {"code": "7K3M-Q2XP", "status": "ready", "address": "host:port"}
//     or  202 {"code": "7K3M-Q2XP", "status": "starting"}: ask for the match until its status is "ready" or "failed"
//   GET /matches/7K3M-Q2XP  ->  200, the same, or 404
//   POST /matches/7K3M-Q2XP/pass  ->  200 {"pass": "..."}, which tells the match's server who the player is. Needs a ticket,
//     as below. 404 if there's no such match. 204 without a Steam key, as on a developer's machine: servers let anyone in.
//   POST /matches/7K3M-Q2XP/results {...}  ->  204. From the match's server, signed with its key: see MatchResult.
//     400 it makes no sense, 401 wrong signature, 503 the database is waking up or down: send it again
//   POST /matches/7K3M-Q2XP/ratings {"account": "..."}  ->  200 {"rating": 1234}, a player's, to show their rank. From the
//     match's server, as above. 404 if there's no database
//   POST /matches/7K3M-Q2XP/replays {"match": "<id>", "version": 1}  ->  200 {"url": "..."}, where to PUT the replay of a match whose
//     result is stored. From the match's server, as above. 404 there's no storage for them, 409 the match isn't stored, 410 it has a
//     replay or was too long ago
//   POST /matches/7K3M-Q2XP/replays/done, the same  ->  204. It's there. 409 it isn't, 413 it was too large and is gone
//   GET /history  ->  200 {"matches": [...]}, the player's own last ones: see History. Like /stats
//   GET /replays/<match id>  ->  200 {"url": "..."}, where to get the replay of one of those. Like /stats. 404 if there's none
//   GET /clips  ->  200 {"clips": [...]}, the player's own: see Clips.cs. Like /stats. 404 if there's no storage for replays
//   POST /clips {"id": "...", "match": "...", "start": 61000, "end": 69000, "camera": "eyes:0", "label": "NoScope"}  ->  the same, with
//     it. 400 it makes no sense, 404 the match isn't theirs or has no replay, 409 they have too many, 429 too many changes
//   DELETE /clips/<id>  ->  the same, without it
//   GET /stats  ->  200 {"matches": 41, "wins": 23, ...}, the player's own. Needs a ticket, as below.
//     404 if there's no database, 503 as above
//   GET /leaderboard  ->  200 {"players": 230, "place": 14, "rating": 1234, "top": [{"place": 1, "name": "Ann", "rating": 1500,
//     "you": false}, ...]}, the best players and the player's own place, which is left out if they have none. Otherwise like /stats
//   GET /regions  ->  200 {"dots": [{"latitude": 40.1, "longitude": -75.2, "weight": 0.8}, ...]}, where on Earth is played, for the
//     globe: see Places.cs. Otherwise like /stats
//   POST /search  ->  200 {"id": "...", "status": "searching"}: look for an opponent. Needs a ticket, as below. See Matchmaker
//   GET /search/<id>  ->  200, the same. Its status becomes "starting" or "full", then "ready", with a match's code and address, or
//     "failed". The game must keep asking, or the search ends. 404 if there's no such search
//   DELETE /search/<id>  ->  204, or 404
//   POST /crashes, what Unreal's crash client sends: see CrashReport  ->  204. From a player's machine after the game crashed, and
//     from anyone else who likes, as the crash client can't say who it is. 400 it isn't one, 404 there's no storage for them,
//     413 it's too large, 429 too many from there, or from everyone today, 503 the storage isn't available
//   DELETE /matches/7K3M-Q2XP  ->  204, or 404 if it isn't starting any more. Only the host knows the code until then.
//
// "ServerHost" says where servers run: "Docker", this machine, for developers, or "Azure". On Azure the service faces the
// internet, so starting a match needs "Authorization: Steam <ticket in hexadecimal>", and there are limits:
//   401 no valid ticket, 403 not allowed to host, 409 already hosting, 429 too many requests, 502 Steam isn't answering

using System.Net;
using System.Net.Sockets;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Text.RegularExpressions;
using System.Threading.RateLimiting;
using Azure.Identity;
using MatchService;
using Microsoft.AspNetCore.HttpOverrides;

const string TicketScheme = "Steam ";
const string HostingLimit = "hosting";
const string LookupLimit = "lookup";
const string PassLimit = "pass";
const string ResultLimit = "result";
const string StatsLimit = "stats";
const string SearchLimit = "search";
const string SearchStarts = "searches";
const string ClipChanges = "clips";
const string CrashLimit = "crash";
const string CrashesPerDay = "crashes";
const string SignatureHeader = "X-SweepSnipe-Signature";

var builder = WebApplication.CreateBuilder(args);
builder.WebHost.ConfigureKestrel(kestrel => kestrel.Limits.MaxRequestBodySize = 4096); // Results of matches may be larger.
builder.Services.ConfigureHttpJsonOptions(json =>
{
	json.SerializerOptions.Converters.Add(new JsonStringEnumConverter(JsonNamingPolicy.CamelCase, allowIntegerValues: false));
	json.SerializerOptions.DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull;
});
builder.Services.AddSingleton(TimeProvider.System);
// It would log each request's address in full, and the crash client puts IDs of the player's machine in there.
builder.Logging.AddFilter("Microsoft.AspNetCore.Hosting.Diagnostics", LogLevel.Warning);

var steam = builder.Configuration.GetSection("Steam").Get<SteamOptions>() ?? new SteamOptions();
var limits = builder.Configuration.GetSection("Limits").Get<LimitOptions>() ?? new LimitOptions();
// Made from the Steam key, so there's no second secret to look after. A server's key doesn't give it away.
var passes = new PassSigner(steam.ApiKey);
var hostName = builder.Configuration["ServerHost"] ?? "Docker";
var isPublic = hostName == "Azure";
switch (hostName)
{
	case "Docker":
		builder.Services.AddSingleton(builder.Configuration.GetSection("Docker").Get<DockerOptions>() ?? new DockerOptions());
		builder.Services.AddSingleton<IServerHost, DockerServerHost>();
		break;
	case "Azure":
		var azure = builder.Configuration.GetSection("Azure").Get<AzureOptions>() ?? new AzureOptions();
		azure.Validate();
		steam.Validate();
		builder.Services.AddSingleton(services => new AzureServerHost(azure,
			azure.ServiceIdentityClientId is { Length: > 0 } id ? new ManagedIdentityCredential(ManagedIdentityId.FromUserAssignedClientId(id)) : new AzureCliCredential(),
			new HttpClient(), passes, services.GetRequiredService<TimeProvider>(), services.GetRequiredService<ILogger<AzureServerHost>>()));
		builder.Services.AddSingleton<IServerHost>(services => services.GetRequiredService<AzureServerHost>());
		builder.Services.AddHostedService<AzureSweeper>();
		break;
	default:
		throw new InvalidOperationException($"ServerHost is \"{hostName}\"; it can be Docker or Azure.");
}
var stats = builder.Configuration.GetSection("Stats").Get<StatsOptions>() ?? new StatsOptions();
if (stats.ConnectionString.Length > 0)
{
	if (!passes.IsEnabled)
	{
		throw new InvalidOperationException("Stats need Steam:ApiKey: without it nobody has an account, and results can't be checked.");
	}
	builder.Services.AddSingleton<IResultStore>(services =>
	{
		var time = services.GetRequiredService<TimeProvider>();
		return new CachedResultStore(new SqlResultStore(stats, time), time);
	});
	var replays = builder.Configuration.GetSection("Replays").Get<ReplayOptions>() ?? new ReplayOptions();
	if (replays.IsEnabled) // They belong to stored matches.
	{
		var identity = builder.Configuration["Azure:ServiceIdentityClientId"];
		builder.Services.AddSingleton<IReplayStore>(services => new BlobReplayStore(replays,
			identity is { Length: > 0 } ? new ManagedIdentityCredential(ManagedIdentityId.FromUserAssignedClientId(identity)) : new AzureCliCredential(),
			services.GetRequiredService<TimeProvider>()));
	}
}
var crashes = builder.Configuration.GetSection("Crashes").Get<CrashOptions>() ?? new CrashOptions();
if (crashes.IsEnabled)
{
	var identity = builder.Configuration["Azure:ServiceIdentityClientId"];
	builder.Services.AddSingleton<ICrashStore>(services => crashes.Folder.Length > 0
		? new FolderCrashStore(crashes.Folder, services.GetRequiredService<TimeProvider>())
		: BlobCrashStore.Open(crashes, identity is { Length: > 0 } ? new ManagedIdentityCredential(ManagedIdentityId.FromUserAssignedClientId(identity)) : new AzureCliCredential(),
			services.GetRequiredService<TimeProvider>()));
}
builder.Services.AddKeyedSingleton(CrashesPerDay, (services, _) => new StartLimiter(limits.CrashesPerDay, services.GetRequiredService<TimeProvider>(), TimeSpan.FromDays(1)));
// Each takes up to 40 MB of memory while it's read, and the service has little.
var crashReaders = new SemaphoreSlim(2);
builder.Services.AddSingleton(builder.Configuration.GetSection("Places").Get<PlaceOptions>() ?? new PlaceOptions());
builder.Services.AddSingleton<IPlaceFinder, PlaceFinder>();
builder.Services.AddSingleton<PlayerPlaces>();
builder.Services.AddSingleton(steam);
builder.Services.AddSingleton(passes);
builder.Services.AddSingleton(new SteamAuth(steam, new HttpClient { Timeout = TimeSpan.FromSeconds(10) }));
builder.Services.AddSingleton(services => new SteamNames(steam, new HttpClient { Timeout = TimeSpan.FromSeconds(5) },
	services.GetRequiredService<TimeProvider>(), services.GetRequiredService<ILogger<SteamNames>>()));
builder.Services.AddSingleton(services => new StartLimiter(limits.StartsPerPlayerPerHour, services.GetRequiredService<TimeProvider>()));
builder.Services.AddKeyedSingleton(SearchStarts, (services, _) => new StartLimiter(limits.SearchesPerPlayerPerHour, services.GetRequiredService<TimeProvider>()));
builder.Services.AddKeyedSingleton(ClipChanges, (services, _) => new StartLimiter(limits.ClipChangesPerPlayerPerHour, services.GetRequiredService<TimeProvider>()));
builder.Services.AddSingleton(services => ActivatorUtilities.CreateInstance<ClipKeeper>(services)); // A function, as it can only be made with both stores, and only then is.
builder.Services.AddSingleton(builder.Configuration.GetSection("Matchmaking").Get<MatchmakingOptions>() ?? new MatchmakingOptions());
builder.Services.AddSingleton<Matchmaker>();
builder.Services.AddHostedService<MatchmakerLoop>();
builder.Services.AddRateLimiter(limiter =>
{
	limiter.RejectionStatusCode = StatusCodes.Status429TooManyRequests;
	limiter.AddPolicy(HostingLimit, context => PerAddress(context, limits.HostingPerAddressPerMinute));
	limiter.AddPolicy(LookupLimit, context => PerAddress(context, limits.LookupsPerAddressPerMinute));
	limiter.AddPolicy(PassLimit, context => PerAddress(context, limits.PassesPerAddressPerMinute));
	limiter.AddPolicy(ResultLimit, context => PerAddress(context, limits.ResultsPerAddressPerMinute));
	limiter.AddPolicy(StatsLimit, context => PerAddress(context, limits.StatsPerAddressPerMinute));
	limiter.AddPolicy(SearchLimit, context => PerAddress(context, limits.SearchLookupsPerAddressPerMinute));
	limiter.AddPolicy(CrashLimit, context => PerAddress(context, limits.CrashesPerAddressPerHour, TimeSpan.FromHours(1)));
});
if (isPublic)
{
	// The caller's address is the last one in the header: Azure's proxy adds it. The caller can make up the others.
	builder.Services.Configure<ForwardedHeadersOptions>(forwarded =>
	{
		forwarded.ForwardedHeaders = ForwardedHeaders.XForwardedFor;
		forwarded.ForwardLimit = 1;
		forwarded.KnownProxies.Clear();
		forwarded.KnownIPNetworks.Clear();
	});
}

var app = builder.Build();
if (isPublic)
{
	app.UseForwardedHeaders();
}
app.UseRateLimiter();

app.MapGet("/health", () => "ok");

app.MapPost("/matches", async (MatchRequest request, HttpRequest http, IServerHost host, SteamAuth auth, StartLimiter starts, ILogger<Program> log,
	CancellationToken cancel) =>
{
	// The name ends up in the server's map URL, so nothing that could add options to it.
	if (request.Map is null || !Regex.IsMatch(request.Map, @"\A[A-Za-z0-9_]{1,64}\z"))
	{
		return Results.Problem("Not a map name.", statusCode: 400);
	}

	string? player = null;
	if (steam.ApiKey.Length > 0)
	{
		(player, var refused) = await IdentifyAsync(http, auth, log, cancel);
		if (player is null)
		{
			return refused!;
		}
		if (!steam.IsAllowed(player))
		{
			log.LogInformation("{Player} isn't on the list of hosts", player);
			return Results.Problem("You can't start matches yet.", statusCode: 403);
		}
		if (!starts.TryTake(player))
		{
			return Results.Problem("You've started too many matches. Try again later.", statusCode: 429);
		}
	}

	try
	{
		var match = await host.StartAsync(JoinCode.Create(), request, player, cancel);
		var url = $"/matches/{match.Code}";
		return match.Status == MatchStatus.Ready ? Results.Created(url, match) : Results.Accepted(url, match);
	}
	catch (Exception refusal) when (refusal is NoRoomException or AlreadyHostingException)
	{
		if (player is not null)
		{
			starts.GiveBack(player);
		}
		return refusal is NoRoomException
			? Results.Problem("Every server is taken.", statusCode: 503)
			: Results.Problem("Your last match is still running.", statusCode: 409);
	}
	catch (Exception error) when (!cancel.IsCancellationRequested)
	{
		log.LogError(error, "Couldn't start a server");
		return Results.Problem("Couldn't start a server.", statusCode: 500);
	}
}).RequireRateLimiting(HostingLimit);

app.MapGet("/matches/{code}", async (string code, IServerHost host, CancellationToken cancel) =>
	JoinCode.IsValid(code) && await host.FindAsync(code, cancel) is { } match ? Results.Ok(match) : Results.NotFound())
	.RequireRateLimiting(LookupLimit);

app.MapPost("/matches/{code}/pass", async (string code, HttpRequest http, IServerHost host, SteamAuth auth, IServiceProvider services, PlayerPlaces places, ILogger<Program> log,
	CancellationToken cancel) =>
{
	if (!JoinCode.IsValid(code) || await host.FindAsync(code, cancel) is null)
	{
		return Results.NotFound();
	}
	if (!passes.IsEnabled)
	{
		return Results.NoContent();
	}
	var (player, refused) = await IdentifyAsync(http, auth, log, cancel);
	if (player is null)
	{
		return refused!;
	}
	if (services.GetService<IResultStore>() is not null && PlayerResult.ParseAccount(player) is { } account)
	{
		places.Note(code, account, http.HttpContext.Connection.RemoteIpAddress);
	}
	return Results.Ok(new { pass = passes.Sign(code, player), key = passes.TrafficKeyFor(code, player) });
}).RequireRateLimiting(PassLimit);

// Doesn't look for the match: its server may be gone by the time a result gets through.
app.MapPost("/matches/{code}/results", async (string code, HttpRequest http, IServiceProvider services, PlayerPlaces places, ILogger<Program> log, CancellationToken cancel) =>
{
	if (!JoinCode.IsValid(code))
	{
		return Results.NotFound();
	}
	if (services.GetService<IResultStore>() is not { } store)
	{
		return Results.NoContent(); // Nothing is recorded, and the server needn't try again.
	}
	using var body = new MemoryStream();
	await http.Body.CopyToAsync(body, cancel);
	if (!passes.IsSigned(code, body.ToArray(), http.Headers[SignatureHeader]))
	{
		log.LogWarning("Refused a result for {Code}: wrong signature", code);
		return Results.Problem("Not signed by this match's server.", statusCode: 401);
	}
	if (MatchResult.Parse(body.ToArray(), out var problem) is not { } result)
	{
		log.LogWarning("Refused a result for {Code}: {Problem}", code, problem);
		return Results.Problem(problem, statusCode: 400);
	}
	try
	{
		await store.AddAsync(result, cancel, places.Of(code, result));
		log.LogInformation("Stored match {Id} of {Code}", result.Id, code);
		return Results.NoContent();
	}
	catch (StoreUnavailableException error)
	{
		return Unavailable(error, log);
	}
}).RequireRateLimiting(ResultLimit).WithMetadata(new Microsoft.AspNetCore.Mvc.RequestSizeLimitAttribute(MatchResult.MaxBytes));

app.MapPost("/matches/{code}/ratings", async (string code, HttpRequest http, IServiceProvider services, ILogger<Program> log, CancellationToken cancel) =>
{
	if (!JoinCode.IsValid(code) || services.GetService<IResultStore>() is not { } store)
	{
		return Results.NotFound();
	}
	using var body = new MemoryStream();
	await http.Body.CopyToAsync(body, cancel);
	if (!passes.IsSigned(code, body.ToArray(), http.Headers[SignatureHeader]))
	{
		return Results.Problem("Not signed by this match's server.", statusCode: 401);
	}
	if (RatingRequest.Parse(body.ToArray()) is not { } account)
	{
		return Results.Problem("Not a player's Steam ID.", statusCode: 400);
	}
	try
	{
		return Results.Ok(new { rating = (await store.GetStatsAsync(account, cancel)).Rating });
	}
	catch (StoreUnavailableException error)
	{
		return Unavailable(error, log);
	}
}).RequireRateLimiting(ResultLimit);

app.MapPost("/matches/{code}/replays", (string code, HttpRequest http, IServiceProvider services, TimeProvider time, ILogger<Program> log, CancellationToken cancel) =>
	HandleReplayAsync(code, http, services, passes, log, async (request, store, files) =>
	{
		if (await store.FindMatchAsync(request.Match, cancel) is not { } match)
		{
			return Results.Problem("There's no such match.", statusCode: 409);
		}
		// Match IDs aren't secret from its players, so this also keeps old replays from being replaced.
		return match.HasReplay || time.GetUtcNow() - match.EndedAt > Replays.UploadWindow
			? Results.Problem("It's too late for this match's replay.", statusCode: 410)
			: Results.Ok(new { url = (await files.GetUploadLinkAsync(request.Match, cancel)).AbsoluteUri });
	}, cancel)).RequireRateLimiting(ResultLimit);

app.MapPost("/matches/{code}/replays/done", (string code, HttpRequest http, IServiceProvider services, TimeProvider time, ILogger<Program> log, CancellationToken cancel) =>
	HandleReplayAsync(code, http, services, passes, log, async (request, store, files) =>
	{
		if (await store.FindMatchAsync(request.Match, cancel) is not { } match)
		{
			return Results.Problem("There's no such match.", statusCode: 409);
		}
		if (match.HasReplay)
		{
			return Results.NoContent(); // Said before, and the answer got lost.
		}
		if (time.GetUtcNow() - match.EndedAt > Replays.UploadWindow)
		{
			return Results.Problem("It's too late for this match's replay.", statusCode: 410);
		}
		if (await files.GetSizeAsync(request.Match, cancel) is not { } bytes)
		{
			return Results.Problem("There's no file.", statusCode: 409);
		}
		if (bytes is 0 or > Replays.MaxBytes)
		{
			await files.DeleteAsync(request.Match, cancel);
			log.LogWarning("Deleted a replay of {Match}: it had {Bytes} bytes", request.Match, bytes);
			return Results.Problem("A replay can't be that large, or empty.", statusCode: 413);
		}
		await store.AddReplayAsync(request.Match, request.Version, (int)bytes, cancel);
		log.LogInformation("Stored the replay of match {Id}, {Bytes} bytes", request.Match, bytes);
		return Results.NoContent();
	}, cancel)).RequireRateLimiting(ResultLimit);

app.MapGet("/history", (HttpRequest http, IServiceProvider services, SteamAuth auth, SteamNames names, TimeProvider time, ILogger<Program> log, CancellationToken cancel) =>
	ReadStatsAsync(http, services, auth, log, async (store, account) =>
	{
		var matches = await store.GetHistoryAsync(account, cancel);
		var opponents = matches.Select(match => match.Opponent).OfType<long>().Distinct().ToList();
		return Results.Ok(History.For(matches, await names.GetAsync(opponents, cancel), services.GetService<IReplayStore>() is not null, time.GetUtcNow()));
	}, cancel)).RequireRateLimiting(StatsLimit);

// Only to those who played: it's looked for among their own matches and clips.
app.MapGet("/replays/{match:guid}", (Guid match, HttpRequest http, IServiceProvider services, SteamAuth auth, TimeProvider time, ILogger<Program> log, CancellationToken cancel) =>
	ReadStatsAsync(http, services, auth, log, async (store, account) =>
	{
		return services.GetService<IReplayStore>() is { } files && await ClipKeeper.FindReplayAsync(store, account, match, time.GetUtcNow(), cancel) is { } isKept
			? Results.Ok(new { url = (await files.GetDownloadLinkAsync(match, isKept, cancel)).AbsoluteUri }) : Results.NotFound();
	}, cancel)).RequireRateLimiting(StatsLimit);

app.MapGet("/clips", (HttpRequest http, IServiceProvider services, SteamAuth auth, ILogger<Program> log, CancellationToken cancel) =>
	ReadStatsAsync(http, services, auth, log, async (store, account) =>
		services.GetService<IReplayStore>() is null ? Results.NotFound() : Results.Ok(new ClipList(await store.GetClipsAsync(account, cancel))), cancel))
	.RequireRateLimiting(StatsLimit);

app.MapPost("/clips", (HttpRequest http, IServiceProvider services, SteamAuth auth, [FromKeyedServices(ClipChanges)] StartLimiter changes, ILogger<Program> log,
	CancellationToken cancel) => ReadStatsAsync(http, services, auth, log, async (store, account) =>
	{
		if (services.GetService<IReplayStore>() is null)
		{
			return Results.NotFound();
		}
		using var body = new MemoryStream();
		await http.Body.CopyToAsync(body, cancel);
		if (ClipRequest.Parse(body.ToArray()) is not { } clip)
		{
			return Results.Problem("Not a clip.", statusCode: 400);
		}
		if (!changes.TryTake($"{account}"))
		{
			return Results.Problem("You've changed too many clips. Try again later.", statusCode: 429);
		}
		return await services.GetRequiredService<ClipKeeper>().AddAsync(account, clip, cancel) switch
		{
			ClipKeeper.Outcome.Added => Results.Ok(new ClipList(await store.GetClipsAsync(account, cancel))),
			ClipKeeper.Outcome.TooMany => Results.Problem("You have too many clips.", statusCode: 409),
			_ => Results.Problem("There's no such replay.", statusCode: 404),
		};
	}, cancel)).RequireRateLimiting(StatsLimit);

app.MapDelete("/clips/{clip:guid}", (Guid clip, HttpRequest http, IServiceProvider services, SteamAuth auth, [FromKeyedServices(ClipChanges)] StartLimiter changes,
	ILogger<Program> log, CancellationToken cancel) => ReadStatsAsync(http, services, auth, log, async (store, account) =>
	{
		if (services.GetService<IReplayStore>() is null)
		{
			return Results.NotFound();
		}
		if (!changes.TryTake($"{account}"))
		{
			return Results.Problem("You've changed too many clips. Try again later.", statusCode: 429);
		}
		await services.GetRequiredService<ClipKeeper>().DeleteAsync(account, clip, cancel);
		return Results.Ok(new ClipList(await store.GetClipsAsync(account, cancel)));
	}, cancel)).RequireRateLimiting(StatsLimit);

app.MapGet("/stats", (HttpRequest http, IServiceProvider services, SteamAuth auth, ILogger<Program> log, CancellationToken cancel) =>
	ReadStatsAsync(http, services, auth, log, async (store, account) => Results.Ok(await store.GetStatsAsync(account, cancel)), cancel)).RequireRateLimiting(StatsLimit);

app.MapGet("/leaderboard", (HttpRequest http, IServiceProvider services, SteamAuth auth, SteamNames names, ILogger<Program> log, CancellationToken cancel) =>
	ReadStatsAsync(http, services, auth, log, async (store, account) =>
	{
		var ranking = await store.GetRankingAsync(cancel);
		var top = ranking.Take(Leaderboard.TopPlayers).Select(player => player.AccountId).ToList();
		return Results.Ok(Leaderboard.For(ranking, account, await names.GetAsync(top, cancel)));
	}, cancel)).RequireRateLimiting(StatsLimit);

app.MapGet("/regions", (HttpRequest http, IServiceProvider services, SteamAuth auth, ILogger<Program> log, CancellationToken cancel) =>
	ReadStatsAsync(http, services, auth, log, async (store, _) => Results.Ok(new { dots = GlobeDot.From(await store.GetRegionsAsync(cancel)) }), cancel))
	.RequireRateLimiting(StatsLimit);

app.MapPost("/search", async (HttpRequest http, Matchmaker matchmaker, SteamAuth auth, [FromKeyedServices(SearchStarts)] StartLimiter starts, ILogger<Program> log,
	CancellationToken cancel) =>
{
	string? player = null;
	if (steam.ApiKey.Length > 0)
	{
		(player, var refused) = await IdentifyAsync(http, auth, log, cancel);
		if (player is null)
		{
			return refused!;
		}
		if (!steam.IsAllowed(player)) // It starts servers.
		{
			return Results.Problem("You can't start matches yet.", statusCode: 403);
		}
		if (!starts.TryTake(player))
		{
			return Results.Problem("You've searched too many times. Try again later.", statusCode: 429);
		}
	}
	var (search, replacedUnpaired) = matchmaker.Start(player);
	if (player is not null && replacedUnpaired)
	{
		starts.GiveBack(player);
	}
	return Results.Ok(search);
}).RequireRateLimiting(HostingLimit);

app.MapGet("/search/{id}", (string id, Matchmaker matchmaker) => matchmaker.Find(id) is { } search ? Results.Ok(search) : Results.NotFound())
	.RequireRateLimiting(SearchLimit);

app.MapDelete("/search/{id}", (string id, Matchmaker matchmaker, [FromKeyedServices(SearchStarts)] StartLimiter starts) =>
{
	if (!matchmaker.Stop(id, out var unpairedPlayer))
	{
		return Results.NotFound();
	}
	if (unpairedPlayer is not null)
	{
		starts.GiveBack(unpairedPlayer);
	}
	return Results.NoContent();
}).RequireRateLimiting(SearchLimit);

// Nobody has to be anyone for this. So it only keeps what reads as a report, and not many.
app.MapPost("/crashes", async (HttpRequest http, IServiceProvider services, [FromKeyedServices(CrashesPerDay)] StartLimiter today, ILogger<Program> log, CancellationToken cancel) =>
{
	if (services.GetService<ICrashStore>() is not { } store)
	{
		return Results.NotFound();
	}
	if (http.ContentLength > CrashReport.MaxBytes)
	{
		return Results.Problem("That's too large for a crash report.", statusCode: 413);
	}
	using var deadline = CancellationTokenSource.CreateLinkedTokenSource(cancel);
	deadline.CancelAfter(TimeSpan.FromMinutes(1));
	try
	{
		await crashReaders.WaitAsync(deadline.Token);
		try
		{
			using var body = new MemoryStream();
			await http.Body.CopyToAsync(body, deadline.Token);
			var sent = body.ToArray();
			var report = CrashReport.Read(sent);
			if (!today.TryTake("everyone"))
			{
				log.LogWarning("Refused a crash report: there have been too many today");
				return Results.Problem("Too many crash reports today.", statusCode: 429);
			}
			log.LogInformation("Stored the crash report {Name}, {Bytes} bytes", await store.AddAsync(sent, report, deadline.Token), sent.Length);
			return Results.NoContent();
		}
		finally
		{
			crashReaders.Release();
		}
	}
	catch (InvalidDataException error)
	{
		log.LogWarning("Refused a crash report: {Problem}", error.Message);
		return Results.Problem("Not a crash report.", statusCode: 400);
	}
	catch (StoreUnavailableException error)
	{
		return Unavailable(error, log);
	}
	catch (OperationCanceledException) when (!cancel.IsCancellationRequested)
	{
		return Results.Problem("That took too long.", statusCode: 408);
	}
}).RequireRateLimiting(CrashLimit).WithMetadata(new Microsoft.AspNetCore.Mvc.RequestSizeLimitAttribute(CrashReport.MaxBytes));

app.MapDelete("/matches/{code}", async (string code, IServerHost host, CancellationToken cancel) =>
	JoinCode.IsValid(code) && await host.CancelAsync(code, cancel) ? Results.NoContent() : Results.NotFound())
	.RequireRateLimiting(LookupLimit);

app.Run();

// The Steam ID of whoever sent this, or the answer to refuse them with.
static async Task<(string? Player, IResult? Refused)> IdentifyAsync(HttpRequest http, SteamAuth auth, ILogger log, CancellationToken cancel)
{
	var authorization = http.Headers.Authorization.ToString();
	try
	{
		var player = authorization.StartsWith(TicketScheme, StringComparison.OrdinalIgnoreCase)
			? await auth.VerifyAsync(authorization[TicketScheme.Length..], cancel) : null;
		return player is null ? (null, Results.Problem("This needs a valid Steam ticket.", statusCode: 401)) : (player, null);
	}
	catch (Exception error) when (!cancel.IsCancellationRequested)
	{
		log.LogError(error, "Couldn't check a Steam ticket");
		return (null, Results.Problem("Steam isn't answering.", statusCode: 502));
	}
}

// Answers a player with something from the database.
static async Task<IResult> ReadStatsAsync(HttpRequest http, IServiceProvider services, SteamAuth auth, ILogger log,
	Func<IResultStore, long, Task<IResult>> read, CancellationToken cancel)
{
	if (services.GetService<IResultStore>() is not { } store)
	{
		return Results.NotFound();
	}
	var (player, refused) = await IdentifyAsync(http, auth, log, cancel);
	if (player is null)
	{
		return refused!;
	}
	if (PlayerResult.ParseAccount(player) is not { } account)
	{
		return Results.Problem("Not a player's Steam ID.", statusCode: 401);
	}
	try
	{
		return await read(store, account);
	}
	catch (StoreUnavailableException error)
	{
		return Unavailable(error, log);
	}
}

// Answers a match's server about its replay.
static async Task<IResult> HandleReplayAsync(string code, HttpRequest http, IServiceProvider services, PassSigner passes, ILogger log,
	Func<ReplayRequest, IResultStore, IReplayStore, Task<IResult>> handle, CancellationToken cancel)
{
	if (!JoinCode.IsValid(code) || services.GetService<IResultStore>() is not { } store || services.GetService<IReplayStore>() is not { } files)
	{
		return Results.NotFound();
	}
	using var body = new MemoryStream();
	await http.Body.CopyToAsync(body, cancel);
	if (!passes.IsSigned(code, body.ToArray(), http.Headers[SignatureHeader]))
	{
		return Results.Problem("Not signed by this match's server.", statusCode: 401);
	}
	if (ReplayRequest.Parse(body.ToArray()) is not { } request)
	{
		return Results.Problem("Not a match and a version.", statusCode: 400);
	}
	try
	{
		return await handle(request, store, files);
	}
	catch (StoreUnavailableException error)
	{
		return Unavailable(error, log);
	}
}

static IResult Unavailable(StoreUnavailableException error, ILogger log)
{
	log.LogWarning(error.InnerException, "The database or the storage isn't available");
	return Results.Problem("The database or the storage isn't available. Try again soon.", statusCode: 503);
}

static RateLimitPartition<string> PerAddress(HttpContext context, int permits, TimeSpan? window = null)
{
	var address = context.Connection.RemoteIpAddress ?? IPAddress.None;
	if (address.IsIPv4MappedToIPv6)
	{
		address = address.MapToIPv4();
	}
	// One household has a whole /64 of IPv6 addresses to choose from.
	var key = address.AddressFamily == AddressFamily.InterNetworkV6 ? Convert.ToHexString(address.GetAddressBytes(), 0, 8) : address.ToString();
	return RateLimitPartition.GetFixedWindowLimiter(key, _ => new FixedWindowRateLimiterOptions { PermitLimit = permits, Window = window ?? TimeSpan.FromMinutes(1) });
}

public class LimitOptions
{
	public int StartsPerPlayerPerHour { get; set; } = 10;
	public int HostingPerAddressPerMinute { get; set; } = 10;
	/// <summary>The game asks 30 times a minute while a server starts, and several players can share an address.</summary>
	public int LookupsPerAddressPerMinute { get; set; } = 120;
	/// <summary>One for each match joined.</summary>
	public int PassesPerAddressPerMinute { get; set; } = 20;
	/// <summary>A server tries every 10 s until a result is stored, and on a developer's machine they share an address.</summary>
	public int ResultsPerAddressPerMinute { get; set; } = 60;
	/// <summary>The game asks again every few seconds while the database wakes.</summary>
	public int StatsPerAddressPerMinute { get; set; } = 30;
	/// <summary>Those stopped before there's an opponent don't count.</summary>
	public int SearchesPerPlayerPerHour { get; set; } = 20;
	/// <summary>Each wakes the database.</summary>
	public int ClipChangesPerPlayerPerHour { get; set; } = 60;
	/// <summary>A game asks 30 times a minute while it searches, and several players can share an address.</summary>
	public int SearchLookupsPerAddressPerMinute { get; set; } = 120;
	/// <summary>A game that crashes whenever it starts is worth a few reports, not one each time.</summary>
	public int CrashesPerAddressPerHour { get; set; } = 10;
	/// <summary>Of everyone together. At the largest size, and kept for 30 days, that's 48 GB: about a dollar a month.</summary>
	public int CrashesPerDay { get; set; } = 200;
}
