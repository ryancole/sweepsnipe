using System.IO.Pipes;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace MatchService;

public class DockerOptions
{
	/// <summary>The server image, from scripts/server/build.ps1.</summary>
	public string Image { get; set; } = "sweepsnipe-server:latest";

	/// <summary>How players reach this machine.</summary>
	public string PublicHost { get; set; } = "127.0.0.1";

	/// <summary>The local address servers' ports open on. 0.0.0.0 lets other machines in.</summary>
	public string BindAddress { get; set; } = "127.0.0.1";

	public int MaxServers { get; set; } = 4;
	public int StartTimeoutSeconds { get; set; } = 60;
	/// <summary>A server without players ends after this long.</summary>
	public int EmptyExitSeconds { get; set; } = 120;
	/// <summary>This service, as servers reach it to report results. Empty: they don't.</summary>
	public string ServiceUrl { get; set; } = "";
}

/// <summary>Runs each server as a container on this machine, through the Docker Engine's API on its local socket.</summary>
public sealed class DockerServerHost(DockerOptions options, PassSigner passes, ILogger<DockerServerHost> log) : IServerHost, IDisposable
{
	const string CodeLabel = "sweepsnipe.code";
	const string GamePort = "7777/udp";
	/// <summary>What a server prints once it takes players (ASweepSnipeGameMode::StartPlay).</summary>
	static readonly byte[] ReadyLine = Encoding.ASCII.GetBytes("SWEEPSNIPE READY");

	readonly HttpClient docker = new(new SocketsHttpHandler { ConnectCallback = ConnectAsync })
	{
		BaseAddress = new Uri("http://docker"),
		Timeout = Timeout.InfiniteTimeSpan,
	};
	/// <summary>Counting servers and adding one must not overlap with another request doing the same.</summary>
	readonly SemaphoreSlim starting = new(1);

	public void Dispose()
	{
		docker.Dispose();
		starting.Dispose();
	}

	static async ValueTask<Stream> ConnectAsync(SocketsHttpConnectionContext context, CancellationToken cancel)
	{
		if (OperatingSystem.IsWindows())
		{
			var pipe = new NamedPipeClientStream(".", "docker_engine", PipeDirection.InOut, PipeOptions.Asynchronous);
			await pipe.ConnectAsync(cancel);
			return pipe;
		}
		var socket = new Socket(AddressFamily.Unix, SocketType.Stream, ProtocolType.Unspecified);
		try
		{
			await socket.ConnectAsync(new UnixDomainSocketEndPoint("/var/run/docker.sock"), cancel);
			return new NetworkStream(socket, ownsSocket: true);
		}
		catch
		{
			socket.Dispose();
			throw;
		}
	}

	/// <summary>Returns once the server takes players. It's only for a developer's machine, so there's no limit per player.</summary>
	public async Task<Match> StartAsync(string code, MatchRequest request, string? player, CancellationToken cancel)
	{
		string id;
		await starting.WaitAsync(cancel);
		try
		{
			if ((await ListAsync(CodeLabel, cancel)).Count >= options.MaxServers)
			{
				throw new NoRoomException();
			}
			// Not cancelled halfway: it would leave a container nobody knows the id of.
			id = await CreateAsync(code, request);
		}
		finally
		{
			starting.Release();
		}

		try
		{
			using var timeout = CancellationTokenSource.CreateLinkedTokenSource(cancel);
			timeout.CancelAfter(TimeSpan.FromSeconds(options.StartTimeoutSeconds));
			(await docker.PostAsync($"/containers/{id}/start", null, timeout.Token)).EnsureSuccessStatusCode();
			await WaitUntilReadyAsync(id, timeout.Token);
			var match = await FindAsync(code, timeout.Token) ?? throw new InvalidOperationException("The server ended as soon as it had started.");
			log.LogInformation("Match {Code} on {Map} is at {Address}", code, request.Map, match.Address);
			return match;
		}
		catch
		{
			await docker.DeleteAsync($"/containers/{id}?force=true", CancellationToken.None);
			throw;
		}
	}

	public async Task<Match?> FindAsync(string code, CancellationToken cancel)
	{
		foreach (var container in await ListAsync($"{CodeLabel}={code}", cancel))
		{
			var port = container!["Ports"]!.AsArray().Select(p => (int?)p!["PublicPort"]).FirstOrDefault(p => p is > 0);
			if ((string?)container["State"] == "running" && port is not null)
			{
				return new Match(code, MatchStatus.Ready, $"{options.PublicHost}:{port}");
			}
		}
		return null;
	}

	/// <summary>Nobody knows a match's code until its server is ready.</summary>
	public Task<bool> CancelAsync(string code, CancellationToken cancel) => Task.FromResult(false);

	/// <summary>Containers with a label, those still being started included.</summary>
	async Task<JsonArray> ListAsync(string label, CancellationToken cancel)
	{
		var filters = JsonSerializer.Serialize(new { label = new[] { label }, status = new[] { "created", "running" } });
		var json = await docker.GetStringAsync($"/containers/json?all=true&filters={Uri.EscapeDataString(filters)}", cancel);
		return JsonNode.Parse(json)!.AsArray();
	}

	async Task<string> CreateAsync(string code, MatchRequest request)
	{
		var whoMayJoin = passes.IsEnabled ? $"{PassSigner.KeyVariable}={passes.KeyFor(code)}" : $"{PassSigner.AnyoneVariable}=1";
		var container = new
		{
			options.Image,
			Env = (string[])
			[
				$"MAP=/Game/Maps/{request.Map}",
				$"BOTS={request.Bots}",
				$"BOT_DIFFICULTY={request.BotDifficulty}",
				$"EMPTY_EXIT_SECONDS={options.EmptyExitSeconds}",
				whoMayJoin,
				$"{ReportVariables.Code}={code}",
				$"{ReportVariables.Url}={options.ServiceUrl}",
				.. request.MatchedPlayers is { } players ? [$"{MatchedPlayers.Variable}={players}"] : Array.Empty<string>(),
			],
			Labels = new Dictionary<string, string> { [CodeLabel] = code },
			ExposedPorts = new Dictionary<string, object> { [GamePort] = new { } },
			HostConfig = new
			{
				AutoRemove = true,
				Init = true,
				Memory = 1L << 30,
				CapDrop = new[] { "ALL" },
				SecurityOpt = new[] { "no-new-privileges" },
				// Docker picks a free port.
				PortBindings = new Dictionary<string, object> { [GamePort] = new[] { new { HostIp = options.BindAddress, HostPort = "" } } },
			},
		};
		using var content = new StringContent(JsonSerializer.Serialize(container), Encoding.UTF8, "application/json");
		using var response = await docker.PostAsync($"/containers/create?name=sweepsnipe-{code}", content);
		var answer = await response.Content.ReadAsStringAsync();
		if (response.StatusCode != HttpStatusCode.Created)
		{
			throw new InvalidOperationException($"Docker couldn't create a server from {options.Image}: {answer}");
		}
		return (string)JsonNode.Parse(answer)!["Id"]!;
	}

	/// <summary>Follows the server's output until it says so. Throws if it ends first.</summary>
	async Task WaitUntilReadyAsync(string id, CancellationToken cancel)
	{
		using var response = await docker.GetAsync($"/containers/{id}/logs?follow=true&stdout=true", HttpCompletionOption.ResponseHeadersRead, cancel);
		response.EnsureSuccessStatusCode();
		await using var output = await response.Content.ReadAsStreamAsync(cancel);
		var buffer = new byte[8192];
		var kept = 0;
		while (true)
		{
			var read = await output.ReadAsync(buffer.AsMemory(kept), cancel);
			if (read == 0)
			{
				throw new InvalidOperationException("The server ended before it was ready.");
			}
			var filled = kept + read;
			if (buffer.AsSpan(0, filled).IndexOf(ReadyLine) >= 0)
			{
				return;
			}
			// The line may be split between two reads.
			kept = Math.Min(filled, ReadyLine.Length - 1);
			buffer.AsSpan(filled - kept, kept).CopyTo(buffer);
		}
	}
}
