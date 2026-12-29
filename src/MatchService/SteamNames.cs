using System.Text.Json.Nodes;

namespace MatchService;

/// <summary>
/// Asks Steam what players call themselves now. Names change, so they aren't in the database, only remembered for a while.
/// </summary>
public class SteamNames(SteamOptions options, HttpClient http, TimeProvider time, ILogger<SteamNames> log)
{
	/// <summary>The most Steam takes at once.</summary>
	const int MaxAccounts = 100;
	const int MaxKnown = 10_000;
	static readonly TimeSpan MaxAge = TimeSpan.FromHours(1);

	readonly Dictionary<long, (string Name, DateTimeOffset At)> known = [];

	/// <returns>Names by Steam ID, without those Steam doesn't say. If it isn't answering, old ones will do.</returns>
	public virtual async Task<IReadOnlyDictionary<long, string>> GetAsync(IReadOnlyCollection<long> accounts, CancellationToken cancel)
	{
		List<long> missing;
		lock (known)
		{
			missing = [.. accounts.Where(account => !known.TryGetValue(account, out var found) || time.GetUtcNow() - found.At >= MaxAge)];
		}
		foreach (var some in missing.Chunk(MaxAccounts))
		{
			try
			{
				await AskAsync(some, cancel);
			}
			catch (Exception error) when (!cancel.IsCancellationRequested)
			{
				log.LogWarning(error, "Couldn't get players' names from Steam");
				break;
			}
		}
		lock (known)
		{
			return accounts.Where(known.ContainsKey).Distinct().ToDictionary(account => account, account => known[account].Name);
		}
	}

	async Task AskAsync(IEnumerable<long> accounts, CancellationToken cancel)
	{
		using var request = new HttpRequestMessage(HttpMethod.Get, $"{options.ApiUrl}/ISteamUser/GetPlayerSummaries/v2/?steamids={string.Join(',', accounts)}");
		// Not in the URL, where it could end up in logs.
		request.Headers.Add("x-webapi-key", options.ApiKey);
		using var response = await http.SendAsync(request, cancel);
		response.EnsureSuccessStatusCode();
		var answer = await JsonNode.ParseAsync(await response.Content.ReadAsStreamAsync(cancel), cancellationToken: cancel);
		var players = answer?["response"]?["players"]?.AsArray() ?? throw new InvalidOperationException("Steam's answer makes no sense.");
		lock (known)
		{
			if (known.Count >= MaxKnown)
			{
				known.Clear();
			}
			foreach (var player in players)
			{
				if (long.TryParse((string?)player?["steamid"], out var account) && (string?)player?["personaname"] is { Length: > 0 } name)
				{
					known[account] = (name, time.GetUtcNow());
				}
			}
		}
	}
}
