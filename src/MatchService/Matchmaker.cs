using System.Security.Cryptography;

namespace MatchService;

public class MatchmakingOptions
{
	/// <summary>Levels' names. Each match gets one at random.</summary>
	public string[] Maps { get; set; } = ["Drydock", "Farfield", "Ropeway", "Spillway"];
	/// <summary>How far apart ratings can be at first, and by how much that grows for each second waited.</summary>
	public double RatingGap { get; set; } = 100;
	public double RatingGapPerSecond { get; set; } = 10;
	/// <summary>After this long, anyone will do.</summary>
	public double AnyoneSeconds { get; set; } = 60;
	/// <summary>A game that hasn't asked for this long is gone. It asks every 2 s.</summary>
	public double GoneSeconds { get; set; } = 15;
	/// <summary>Between tries when every server is taken, one didn't start, or the database didn't answer.</summary>
	public double RetrySeconds { get; set; } = 10;
	/// <summary>Servers in a row that don't start before two players are told so.</summary>
	public int MaxFailures { get; set; } = 3;
}

public enum SearchStatus
{
	Searching,
	/// <summary>There's an opponent, and a server is starting.</summary>
	Starting,
	/// <summary>There's an opponent, but every server is taken.</summary>
	Full,
	Ready,
	/// <summary>No server would start.</summary>
	Failed,
}

/// <param name="Id">Known only to the game that searches.</param>
/// <param name="Code">The match to join, once it's ready.</param>
public record SearchState(string Id, SearchStatus Status, string? Code = null, string? Address = null);

/// <summary>What makes a server a matchmade one: only these players may join, and its results are rated.</summary>
public static class MatchedPlayers
{
	/// <summary>The environment variable a server reads their Steam IDs from, separated by commas (SweepSnipe::FMatchedPlayers).</summary>
	public const string Variable = "SWEEPSNIPE_MATCHED_PLAYERS";
	/// <summary>Without a Steam key nobody has an ID.</summary>
	public const string Anyone = "anyone";
}

/// <summary>
/// Pairs players who search for a match and has a server started for them. Searches are only in memory: after a restart games
/// search again. So only one copy of the service may run. See etc/design/matchmaking.md.
/// </summary>
/// <param name="store">For ratings. Without one, everyone is as good.</param>
public class Matchmaker(MatchmakingOptions options, IServerHost host, TimeProvider time, ILogger<Matchmaker> log, IResultStore? store = null)
{
	class Search(string? player, DateTimeOffset now)
	{
		public string Id { get; } = RandomNumberGenerator.GetHexString(32, lowercase: true);
		public string? Player { get; } = player;
		public DateTimeOffset Since { get; } = now;
		public DateTimeOffset LastSeen { get; set; } = now;
		/// <summary>Null until it's known.</summary>
		public long? Rating { get; set; }
		public Task<PlayerStats>? RatingRead { get; set; }
		public DateTimeOffset NextRatingRead { get; set; }
		public Pair? Pair { get; set; }
		/// <summary>There has been an opponent, if not for long.</summary>
		public bool WasPaired { get; set; }
	}

	class Pair(Search first, Search second)
	{
		public Search First => first;
		public Search Second => second;
		public SearchStatus Status { get; set; } = SearchStatus.Starting;
		public string Code { get; set; } = "";
		public string? Address { get; set; }
		/// <summary>The server being started or looked for.</summary>
		public Task<Match?>? Work { get; set; }
		public CancellationTokenSource Cancel { get; set; } = new();
		public DateTimeOffset NextTry { get; set; }
		public int Failures { get; set; }
		/// <summary>One of them knows where the match is, so there's no taking it back.</summary>
		public bool IsTold { get; set; }
	}

	readonly Dictionary<string, Search> searches = [];

	/// <param name="player">A Steam ID, or null if that isn't checked. An earlier search of theirs ends.</param>
	/// <returns>The new search, and whether the earlier one never had an opponent.</returns>
	public (SearchState Search, bool ReplacedUnpaired) Start(string? player)
	{
		lock (searches)
		{
			var old = player is null ? null : searches.Values.FirstOrDefault(other => other.Player == player);
			if (old is not null)
			{
				Remove(old);
			}
			var search = new Search(player, time.GetUtcNow());
			searches[search.Id] = search;
			return (Describe(search), old is { WasPaired: false });
		}
	}

	/// <summary>How a search is going. The game must keep asking, or the search ends. Null if there's no such search.</summary>
	public SearchState? Find(string id)
	{
		lock (searches)
		{
			if (!searches.TryGetValue(id, out var search))
			{
				return null;
			}
			search.LastSeen = time.GetUtcNow();
			if (search.Pair is { Status: SearchStatus.Ready } pair)
			{
				pair.IsTold = true;
			}
			return Describe(search);
		}
	}

	/// <summary>Ends a search.</summary>
	/// <param name="unpairedPlayer">The player, if there never was an opponent.</param>
	/// <returns>False if there's no such search.</returns>
	public bool Stop(string id, out string? unpairedPlayer)
	{
		lock (searches)
		{
			unpairedPlayer = null;
			if (!searches.TryGetValue(id, out var search))
			{
				return false;
			}
			unpairedPlayer = search.WasPaired ? null : search.Player;
			Remove(search);
			return true;
		}
	}

	/// <summary>Moves everything on. Never waits: whatever takes time is looked at again the next time.</summary>
	public void Tick()
	{
		lock (searches)
		{
			var now = time.GetUtcNow();
			foreach (var search in searches.Values.Where(search => now - search.LastSeen >= TimeSpan.FromSeconds(options.GoneSeconds)).ToList())
			{
				Remove(search);
			}
			foreach (var search in searches.Values)
			{
				ReadRating(search, now);
			}
			PairUp(now);
			foreach (var pair in searches.Values.Select(search => search.Pair).OfType<Pair>().Distinct().ToList())
			{
				StartServer(pair, now);
			}
		}
	}

	static SearchState Describe(Search search) => search.Pair switch
	{
		null => new(search.Id, SearchStatus.Searching),
		{ Status: SearchStatus.Ready } pair => new(search.Id, SearchStatus.Ready, pair.Code, pair.Address),
		var pair => new(search.Id, pair.Status),
	};

	void Remove(Search search)
	{
		searches.Remove(search.Id);
		if (search.Pair is not { IsTold: false } pair)
		{
			return;
		}
		// The other goes on searching.
		pair.First.Pair = pair.Second.Pair = null;
		_ = DropServerAsync(pair.Work, pair.Code, pair.Cancel);
	}

	/// <summary>For a server nobody has been told about.</summary>
	async Task DropServerAsync(Task<Match?>? work, string code, CancellationTokenSource cancel)
	{
		if (work is null)
		{
			return;
		}
		try
		{
			// While it's being created that deletes it.
			await cancel.CancelAsync();
			await ((Task)work).ConfigureAwait(ConfigureAwaitOptions.SuppressThrowing);
			await host.CancelAsync(code, CancellationToken.None);
		}
		catch (Exception error)
		{
			// It ends by itself once it has been empty for a while.
			log.LogWarning(error, "Couldn't cancel match {Code}", code);
		}
	}

	void ReadRating(Search search, DateTimeOffset now)
	{
		if (search.Rating is not null)
		{
			return;
		}
		if (store is null || PlayerResult.ParseAccount(search.Player) is not { } account)
		{
			search.Rating = Rating.Start;
			return;
		}
		if (search.RatingRead is null && now >= search.NextRatingRead)
		{
			search.RatingRead = store.GetStatsAsync(account, CancellationToken.None);
		}
		if (search.RatingRead is { IsCompleted: true } read)
		{
			search.RatingRead = null;
			if (read.IsCompletedSuccessfully)
			{
				search.Rating = read.Result.Rating;
			}
			else
			{
				search.NextRatingRead = now + TimeSpan.FromSeconds(options.RetrySeconds);
				if (read.Exception?.InnerException is not StoreUnavailableException)
				{
					log.LogError(read.Exception, "Couldn't read a rating");
				}
			}
		}
	}

	void PairUp(DateTimeOffset now)
	{
		var waiting = searches.Values.Where(search => search.Pair is null).OrderBy(search => search.Since).ToList();
		while (waiting.Count > 1)
		{
			var first = waiting[0];
			waiting.RemoveAt(0);
			// It has waited longest, so its limit is the one that counts.
			var waited = (now - first.Since).TotalSeconds;
			var limit = waited >= options.AnyoneSeconds ? double.PositiveInfinity : options.RatingGap + options.RatingGapPerSecond * waited;
			var second = waiting.MinBy(other => Gap(first, other))!;
			if (Gap(first, second) > limit)
			{
				continue;
			}
			waiting.Remove(second);
			first.Pair = second.Pair = new Pair(first, second);
			first.WasPaired = second.WasPaired = true;
			log.LogInformation("Paired {First} ({FirstRating}) and {Second} ({SecondRating}) after {Seconds:F0} s",
				first.Player, first.Rating, second.Player, second.Rating, waited);
		}
	}

	/// <summary>Infinite while either rating isn't known.</summary>
	static double Gap(Search one, Search other) =>
		one.Rating is { } mine && other.Rating is { } theirs ? Math.Abs(mine - theirs) : double.PositiveInfinity;

	void StartServer(Pair pair, DateTimeOffset now)
	{
		if (pair.Status is SearchStatus.Ready or SearchStatus.Failed)
		{
			return;
		}
		if (pair.Work is null)
		{
			if (now < pair.NextTry)
			{
				return;
			}
			pair.Code = JoinCode.Create();
			pair.Cancel = new();
			pair.Work = StartAsync(pair);
		}
		if (!pair.Work.IsCompleted)
		{
			return;
		}

		if (pair.Work.IsCompletedSuccessfully && pair.Work.Result is { Status: not MatchStatus.Failed } match)
		{
			if (match.Status == MatchStatus.Ready)
			{
				pair.Status = SearchStatus.Ready;
				pair.Address = match.Address;
			}
			else
			{
				pair.Status = SearchStatus.Starting;
				pair.Work = host.FindAsync(pair.Code, CancellationToken.None);
			}
			return;
		}

		var error = pair.Work.Exception?.InnerException;
		if (error is NoRoomException)
		{
			pair.Status = SearchStatus.Full;
		}
		else
		{
			log.LogError(error, "Match {Code} for two players didn't start", pair.Code);
			_ = DropServerAsync(pair.Work, pair.Code, pair.Cancel);
			pair.Status = ++pair.Failures >= options.MaxFailures ? SearchStatus.Failed : SearchStatus.Starting;
		}
		pair.Work = null;
		pair.NextTry = now + TimeSpan.FromSeconds(options.RetrySeconds);
	}

	async Task<Match?> StartAsync(Pair pair)
	{
		var players = pair.First.Player is { } first && pair.Second.Player is { } second ? $"{first},{second}" : MatchedPlayers.Anyone;
		var request = new MatchRequest(options.Maps[RandomNumberGenerator.GetInt32(options.Maps.Length)]) { MatchedPlayers = players };
		// It's neither player's own, so it doesn't count as the one match they may host.
		return await host.StartAsync(pair.Code, request, null, pair.Cancel.Token);
	}
}

/// <summary>Keeps the matchmaker going.</summary>
public sealed class MatchmakerLoop(Matchmaker matchmaker, ILogger<MatchmakerLoop> log) : BackgroundService
{
	protected override async Task ExecuteAsync(CancellationToken stopping)
	{
		using var timer = new PeriodicTimer(TimeSpan.FromSeconds(1));
		while (await timer.WaitForNextTickAsync(stopping))
		{
			try
			{
				matchmaker.Tick();
			}
			catch (Exception error)
			{
				log.LogError(error, "Matchmaking failed");
			}
		}
	}
}
