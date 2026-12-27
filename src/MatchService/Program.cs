// Starts a dedicated server for each match and tells players where it is. The game's side is Online/MatchService.
//
//   POST /matches {"map": "Drydock", "bots": 1, "botDifficulty": "Hard"}  ->  201 {"code": "7K3M-Q2XP", "address": "host:port"}
//   GET  /matches/7K3M-Q2XP                                              ->  200, the same, or 404
//
// Nothing here says who may start servers. Before it's reachable from the internet it needs that, and rate limits.

using System.Text.Json;
using System.Text.Json.Serialization;
using System.Text.RegularExpressions;
using MatchService;

const int MaxBots = 8;

var builder = WebApplication.CreateBuilder(args);
builder.Services.ConfigureHttpJsonOptions(json =>
	json.SerializerOptions.Converters.Add(new JsonStringEnumConverter(JsonNamingPolicy.CamelCase, allowIntegerValues: false)));
builder.Services.AddSingleton(builder.Configuration.GetSection("Docker").Get<DockerOptions>() ?? new DockerOptions());
builder.Services.AddSingleton<IServerHost, DockerServerHost>();
var app = builder.Build();

app.MapGet("/health", () => "ok");

app.MapPost("/matches", async (MatchRequest request, IServerHost host, ILogger<Program> log, CancellationToken cancel) =>
{
	// The name ends up in the server's map URL, so nothing that could add options to it.
	if (request.Map is null || !Regex.IsMatch(request.Map, @"\A[A-Za-z0-9_]{1,64}\z"))
	{
		return Results.Problem("Not a map name.", statusCode: 400);
	}
	if (request.Bots is < 0 or > MaxBots)
	{
		return Results.Problem($"From 0 to {MaxBots} bots.", statusCode: 400);
	}
	try
	{
		var match = await host.StartAsync(JoinCode.Create(), request, cancel);
		return Results.Created($"/matches/{match.Code}", match);
	}
	catch (NoRoomException)
	{
		return Results.Problem("Every server is taken.", statusCode: 503);
	}
	catch (Exception error) when (!cancel.IsCancellationRequested)
	{
		log.LogError(error, "Couldn't start a server");
		return Results.Problem("Couldn't start a server.", statusCode: 500);
	}
});

app.MapGet("/matches/{code}", async (string code, IServerHost host, CancellationToken cancel) =>
	JoinCode.IsValid(code) && await host.FindAsync(code, cancel) is { } match ? Results.Ok(match) : Results.NotFound());

app.Run();
