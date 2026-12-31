using Microsoft.Data.SqlClient;
using Microsoft.EntityFrameworkCore;

namespace MatchService;

public class StatsOptions
{
	/// <summary>The SQL database, with the tables of StatsDb. Empty: nothing is recorded.</summary>
	public string ConnectionString { get; set; } = "";
}

/// <summary>What a player did in all their matches. Rates are left to whoever shows them.</summary>
/// <param name="Rating">See the class Rating.</param>
public record PlayerStats(long Matches, long Wins, long Seconds, long Kills, long Deaths, long RifleKills, long HeadshotKills, long GrenadeKills,
	long RocketKills, long MeleeKills, long ShotsFired, long ShotsHit, long Rating)
{
	public static readonly PlayerStats None = new(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, MatchService.Rating.Start);
}

/// <summary>The database can't be used now: it's waking up, say. Asking again later may work.</summary>
public class StoreUnavailableException(Exception inner) : Exception("The database isn't available.", inner);

/// <summary>Where results of matches are kept.</summary>
public interface IResultStore
{
	/// <summary>Does nothing if it has a result with this ID already.</summary>
	/// <param name="places">Where its players are, as far as that's known. Kept only in the averages of PlayRegion.</param>
	Task AddAsync(MatchResult result, CancellationToken cancel, IReadOnlyList<Place>? places = null);

	/// <param name="account">A Steam ID.</param>
	Task<PlayerStats> GetStatsAsync(long account, CancellationToken cancel);

	/// <summary>Everyone who has played a rated match, best first.</summary>
	Task<IReadOnlyList<RankedPlayer>> GetRankingAsync(CancellationToken cancel);

	/// <summary>Where players are, the busiest area first.</summary>
	Task<IReadOnlyList<PlayRegion>> GetRegionsAsync(CancellationToken cancel);

	/// <summary>A player's last History.MaxMatches matches, the latest first.</summary>
	Task<IReadOnlyList<PastMatch>> GetHistoryAsync(long account, CancellationToken cancel);

	/// <returns>When this match's result came, and whether it has a replay. Null if there's no such match.</returns>
	Task<(DateTimeOffset EndedAt, bool HasReplay)?> FindMatchAsync(Guid match, CancellationToken cancel);

	/// <summary>A match's replay is in the storage. Does nothing if that's known.</summary>
	Task AddReplayAsync(Guid match, int version, int bytes, CancellationToken cancel);

	/// <summary>A player's own, the latest first.</summary>
	Task<IReadOnlyList<Clip>> GetClipsAsync(long account, CancellationToken cancel);

	/// <summary>Also marks the match's replay as kept. ClipKeeper sees to it that they may.</summary>
	Task AddClipAsync(long account, ClipRequest clip, CancellationToken cancel);

	/// <summary>Does nothing if it isn't theirs.</summary>
	/// <returns>The clip's match, if it was the last clip of it: its replay isn't marked as kept any more.</returns>
	Task<Guid?> DeleteClipAsync(long account, Guid clip, CancellationToken cancel);
}

public class SqlResultStore(StatsOptions options, TimeProvider time) : IResultStore
{
	const int DuplicateKey = 2627;

	/// <summary>Without a pool, as a connection kept open would keep Azure's database awake, which uses up its free time.</summary>
	readonly DbContextOptions<StatsDb> database = new DbContextOptionsBuilder<StatsDb>()
		.UseSqlServer(new SqlConnectionStringBuilder(options.ConnectionString) { Pooling = false }.ConnectionString).Options;

	public Task AddAsync(MatchResult result, CancellationToken cancel, IReadOnlyList<Place>? places = null) => UseAsync(async db =>
	{
		// The ratings and the match are written together or not at all, so a result sent twice changes them once.
		await using var transaction = await db.Database.BeginTransactionAsync(cancel);
		var changes = result.Rated ? await RateAsync(db, result, cancel) : [];
		await CountPlacesAsync(db, places ?? [], cancel);

		db.Matches.Add(new StoredMatch
		{
			Id = result.Id,
			EndedAt = time.GetUtcNow().UtcDateTime,
			Mode = result.Mode,
			Map = result.Map,
			Seconds = result.Seconds,
			KillsToWin = checked((byte)result.KillsToWin),
			EndedBy = result.EndedBy,
			Players = [.. result.Players.Select(player => new StoredPlayer
			{
				Slot = checked((byte)player.Slot),
				Team = checked((byte)player.Side),
				AccountId = player.AccountId,
				Won = player.Won,
				Kills = checked((short)player.Kills),
				FriendlyKills = checked((short)player.FriendlyKills),
				Deaths = checked((short)player.Deaths),
				RifleKills = checked((short)player.RifleKills),
				HeadshotKills = checked((short)player.HeadshotKills),
				GrenadeKills = checked((short)player.GrenadeKills),
				RocketKills = checked((short)player.RocketKills),
				MeleeKills = checked((short)player.MeleeKills),
				ShotsFired = player.ShotsFired,
				ShotsHit = player.ShotsHit,
				RatingChange = changes.TryGetValue(player.Slot, out var change) ? change : null,
			})],
		});
		try
		{
			var rows = await db.SaveChangesAsync(cancel);
			await transaction.CommitAsync(cancel);
			return rows;
		}
		catch (DbUpdateException error) when (error.InnerException is SqlException { Number: DuplicateKey })
		{
			await transaction.RollbackAsync(cancel);
			// Sent before, unless something else is there twice.
			return await db.Matches.AnyAsync(match => match.Id == result.Id, cancel) ? 0 : throw error.InnerException;
		}
	}, cancel);

	/// <summary>Adds to the averages, for the caller to save.</summary>
	static async Task CountPlacesAsync(StatsDb db, IReadOnlyList<Place> places, CancellationToken cancel)
	{
		// In order, so that two results at once can't each wait for an area the other has.
		foreach (var area in places.GroupBy(PlayRegions.Of).OrderBy(area => area.Key))
		{
			// Locked until the end, as in RateAsync.
			var region = await db.PlayRegions.FromSql($"SELECT * FROM dbo.PlayRegions WITH (UPDLOCK, HOLDLOCK) WHERE Id = {area.Key}").SingleOrDefaultAsync(cancel);
			if (region is null)
			{
				db.PlayRegions.Add(region = new PlayRegion { Id = area.Key });
			}
			foreach (var place in area)
			{
				(region.Latitude, region.Longitude) = PlayRegions.Average(new Place(region.Latitude, region.Longitude), region.Players, place);
				++region.Players;
			}
		}
	}

	/// <summary>
	/// Changes both players' ratings, for the caller to save. Returns the changes by slot, or none if the two have played
	/// each other too often lately for it to count.
	/// </summary>
	async Task<Dictionary<int, short>> RateAsync(StatsDb db, MatchResult result, CancellationToken cancel)
	{
		var (one, other) = (result.Players[0], result.Players[1]);
		// Locked until the end, also if they aren't there yet: another result of either waits, and starts from what this one makes of them.
		var known = await db.Players.FromSql($"SELECT * FROM dbo.Players WITH (UPDLOCK, HOLDLOCK) WHERE AccountId IN ({one.AccountId}, {other.AccountId})").ToListAsync(cancel);
		// Once they're locked, so of several results at once each counts those before it.
		var since = time.GetUtcNow().UtcDateTime - Rating.RepeatWindow;
		var share = Rating.Share(await db.MatchPlayers.CountAsync(player => player.AccountId == one.AccountId && player.RatingChange != null
			&& player.Match.EndedAt > since && player.Match.Players.Any(opponent => opponent.AccountId == other.AccountId), cancel));
		if (share == 0)
		{
			return [];
		}
		RatedPlayer Find(PlayerResult player)
		{
			if (known.Find(row => row.AccountId == player.AccountId) is { } found)
			{
				return found;
			}
			var added = new RatedPlayer { AccountId = player.AccountId!.Value, Rating = Rating.Start };
			db.Players.Add(added);
			return added;
		}
		var (first, second) = (Find(one), Find(other));
		// Both from the ratings before the match.
		var changes = new Dictionary<int, short>
		{
			[one.Slot] = checked((short)Rating.Change(first.Rating, second.Rating, first.RatedMatches, one.Won, share)),
			[other.Slot] = checked((short)Rating.Change(second.Rating, first.Rating, second.RatedMatches, other.Won, share)),
		};
		first.Rating += changes[one.Slot];
		second.Rating += changes[other.Slot];
		++first.RatedMatches;
		++second.RatedMatches;
		return changes;
	}

	public Task<PlayerStats> GetStatsAsync(long account, CancellationToken cancel) => UseAsync(async db =>
	{
		var rating = await db.Players.Where(player => player.AccountId == account).Select(player => (int?)player.Rating).SingleOrDefaultAsync(cancel) ?? Rating.Start;
		var stats = await db.MatchPlayers.Where(player => player.AccountId == account).GroupBy(player => player.AccountId).Select(all => new PlayerStats(
			all.LongCount(),
			all.Sum(player => player.Won ? 1L : 0L),
			all.Sum(player => (long)player.Match.Seconds),
			all.Sum(player => (long)player.Kills),
			all.Sum(player => (long)player.Deaths),
			all.Sum(player => (long)player.RifleKills),
			all.Sum(player => (long)player.HeadshotKills),
			all.Sum(player => (long)player.GrenadeKills),
			all.Sum(player => (long)player.RocketKills),
			all.Sum(player => (long)player.MeleeKills),
			all.Sum(player => (long)player.ShotsFired),
			all.Sum(player => (long)player.ShotsHit),
			Rating.Start)).SingleOrDefaultAsync(cancel) ?? PlayerStats.None;
		return stats with { Rating = rating }; // Not worked out from their matches, which may be deleted some day.
	}, cancel);

	public Task<IReadOnlyList<RankedPlayer>> GetRankingAsync(CancellationToken cancel) => UseAsync<IReadOnlyList<RankedPlayer>>(async db =>
		await db.Players.OrderByDescending(player => player.Rating).ThenBy(player => player.AccountId)
			.Select(player => new RankedPlayer(player.AccountId, player.Rating)).ToListAsync(cancel), cancel);

	public Task<IReadOnlyList<PlayRegion>> GetRegionsAsync(CancellationToken cancel) => UseAsync<IReadOnlyList<PlayRegion>>(async db =>
		await db.PlayRegions.AsNoTracking().OrderByDescending(region => region.Players).ThenBy(region => region.Id).ToListAsync(cancel), cancel);

	public Task<IReadOnlyList<PastMatch>> GetHistoryAsync(long account, CancellationToken cancel) => UseAsync<IReadOnlyList<PastMatch>>(async db =>
	{
		var rows = await db.MatchPlayers.Where(player => player.AccountId == account).OrderByDescending(player => player.Match.EndedAt).ThenBy(player => player.MatchId).ThenBy(player => player.Slot)
			.Take(History.MaxMatches).Select(player => new
			{
				Own = player,
				player.Match,
				Replay = player.Match.Replay,
				Players = player.Match.Players.OrderBy(other => other.Slot).Select(other => new { other.Team, other.AccountId, other.Kills, other.FriendlyKills }).ToList(),
			}).AsNoTracking().ToListAsync(cancel);
		return [.. rows.Select(row =>
		{
			var own = row.Players.Where(player => player.Team == row.Own.Team).ToList();
			var others = row.Players.Where(player => player.Team != row.Own.Team).ToList();
			return new PastMatch(row.Own.MatchId, row.Match.EndedAt, row.Match.Mode, row.Match.Map, row.Match.Seconds, row.Match.EndedBy, row.Own.Won, row.Own.Kills,
				others.Sum(player => player.Kills - player.FriendlyKills), own.Count == 1 && others.Count == 1 ? others[0].AccountId : null, row.Own.RatingChange, row.Replay?.Version,
				row.Replay is { Kept: true }, row.Own.Slot, own.Sum(player => player.Kills - player.FriendlyKills), own.Count, others.Count);
		})];
	}, cancel);

	public Task<(DateTimeOffset EndedAt, bool HasReplay)?> FindMatchAsync(Guid match, CancellationToken cancel) => UseAsync<(DateTimeOffset, bool)?>(async db =>
		await db.Matches.Where(stored => stored.Id == match).Select(stored => new { stored.EndedAt, HasReplay = stored.Replay != null }).SingleOrDefaultAsync(cancel) is { } found
			? (new DateTimeOffset(DateTime.SpecifyKind(found.EndedAt, DateTimeKind.Utc)), found.HasReplay) : null, cancel);

	public Task AddReplayAsync(Guid match, int version, int bytes, CancellationToken cancel) => UseAsync(async db =>
	{
		db.Replays.Add(new StoredReplay { MatchId = match, Version = version, Bytes = bytes, StoredAt = time.GetUtcNow().UtcDateTime });
		try
		{
			return await db.SaveChangesAsync(cancel);
		}
		catch (DbUpdateException error) when (error.InnerException is SqlException { Number: DuplicateKey })
		{
			return 0;
		}
	}, cancel);

	public Task<IReadOnlyList<Clip>> GetClipsAsync(long account, CancellationToken cancel) => UseAsync<IReadOnlyList<Clip>>(async db =>
		[.. (await db.Clips.Where(clip => clip.AccountId == account).OrderByDescending(clip => clip.CreatedAt).ThenBy(clip => clip.Id)
			.Select(clip => new { Clip = clip, clip.Match.Map, clip.Match.Replay!.Version }).ToListAsync(cancel))
			.Select(row => new Clip(row.Clip.Id, row.Clip.MatchId, row.Clip.StartMs, row.Clip.EndMs, row.Clip.Camera, row.Clip.Label, row.Map, row.Version,
				new DateTimeOffset(DateTime.SpecifyKind(row.Clip.CreatedAt, DateTimeKind.Utc))))], cancel);

	public Task AddClipAsync(long account, ClipRequest clip, CancellationToken cancel) => UseAsync(async db =>
	{
		await using var transaction = await db.Database.BeginTransactionAsync(cancel);
		db.Clips.Add(new StoredClip
		{
			Id = clip.Id, MatchId = clip.Match, AccountId = account, StartMs = clip.Start, EndMs = clip.End, Camera = clip.Camera, Label = clip.Label,
			CreatedAt = time.GetUtcNow().UtcDateTime,
		});
		await db.SaveChangesAsync(cancel);
		await db.Replays.Where(replay => replay.MatchId == clip.Match).ExecuteUpdateAsync(replay => replay.SetProperty(r => r.Kept, true), cancel);
		await transaction.CommitAsync(cancel);
		return 0;
	}, cancel);

	public Task<Guid?> DeleteClipAsync(long account, Guid clip, CancellationToken cancel) => UseAsync<Guid?>(async db =>
	{
		await using var transaction = await db.Database.BeginTransactionAsync(cancel);
		if (await db.Clips.Where(c => c.Id == clip && c.AccountId == account).Select(c => (Guid?)c.MatchId).SingleOrDefaultAsync(cancel) is not { } match)
		{
			return null;
		}
		await db.Clips.Where(c => c.Id == clip).ExecuteDeleteAsync(cancel);
		var wasLast = !await db.Clips.AnyAsync(c => c.MatchId == match, cancel);
		if (wasLast)
		{
			await db.Replays.Where(replay => replay.MatchId == match).ExecuteUpdateAsync(replay => replay.SetProperty(r => r.Kept, false), cancel);
		}
		await transaction.CommitAsync(cancel);
		return wasLast ? match : null;
	}, cancel);

	async Task<T> UseAsync<T>(Func<StatsDb, Task<T>> use, CancellationToken cancel)
	{
		try
		{
			await using var db = new StatsDb(database);
			return await use(db);
		}
		catch (Exception error) when (!cancel.IsCancellationRequested && (error as SqlException ?? error.InnerException as SqlException) is { } cause)
		{
			throw new StoreUnavailableException(cause);
		}
	}
}

/// <summary>
/// Remembers stats, past matches and clips until the player's next result or change, and the ranking until anyone's rated one, so that looking at them again and again doesn't wake the database or keep
/// it awake. That's right only as long as one copy of the service runs and nothing else writes to the database; whatever is
/// changed by hand shows after a day at most.
/// </summary>
public class CachedResultStore(IResultStore store, TimeProvider time) : IResultStore
{
	const int MaxPlayers = 10_000;
	/// <summary>Fewer, as each is up to 50 matches.</summary>
	const int MaxHistories = 1000;
	static readonly TimeSpan MaxAge = TimeSpan.FromDays(1);

	readonly Dictionary<long, (PlayerStats Stats, DateTimeOffset At)> known = [];
	/// <summary>Locked with known.</summary>
	readonly Dictionary<long, (IReadOnlyList<PastMatch> Matches, DateTimeOffset At)> histories = [];
	/// <summary>All of it, as one reading of the database then serves every player until the next rated result.</summary>
	(IReadOnlyList<RankedPlayer> Players, DateTimeOffset At)? ranking;
	/// <summary>Locked with known. Each player has at most 50.</summary>
	readonly Dictionary<long, (IReadOnlyList<Clip> Clips, DateTimeOffset At)> clips = [];
	/// <summary>Locked with known. All of them, like the ranking, until the next result that adds to them.</summary>
	(IReadOnlyList<PlayRegion> Regions, DateTimeOffset At)? regions;
	/// <summary>Counts results, replays and clips, to notice one that came while something was being read.</summary>
	long results;

	public async Task AddAsync(MatchResult result, CancellationToken cancel, IReadOnlyList<Place>? places = null)
	{
		try
		{
			await store.AddAsync(result, cancel, places);
		}
		finally
		{
			// Also if it failed: it may have been stored all the same, with only the answer lost.
			lock (known)
			{
				++results;
				if (result.Rated)
				{
					ranking = null;
				}
				if (places is { Count: > 0 })
				{
					regions = null;
				}
				foreach (var player in result.Players)
				{
					if (player.AccountId is { } account)
					{
						known.Remove(account);
						histories.Remove(account);
					}
				}
			}
		}
	}

	public async Task<PlayerStats> GetStatsAsync(long account, CancellationToken cancel)
	{
		long before;
		lock (known)
		{
			if (known.TryGetValue(account, out var found) && time.GetUtcNow() - found.At < MaxAge)
			{
				return found.Stats;
			}
			before = results;
		}
		var stats = await store.GetStatsAsync(account, cancel);
		lock (known)
		{
			if (results == before)
			{
				if (known.Count >= MaxPlayers)
				{
					known.Clear();
				}
				known[account] = (stats, time.GetUtcNow());
			}
		}
		return stats;
	}

	public async Task<IReadOnlyList<RankedPlayer>> GetRankingAsync(CancellationToken cancel)
	{
		long before;
		lock (known)
		{
			if (ranking is { } found && time.GetUtcNow() - found.At < MaxAge)
			{
				return found.Players;
			}
			before = results;
		}
		var players = await store.GetRankingAsync(cancel);
		lock (known)
		{
			if (results == before)
			{
				ranking = (players, time.GetUtcNow());
			}
		}
		return players;
	}

	public async Task<IReadOnlyList<PlayRegion>> GetRegionsAsync(CancellationToken cancel)
	{
		long before;
		lock (known)
		{
			if (regions is { } found && time.GetUtcNow() - found.At < MaxAge)
			{
				return found.Regions;
			}
			before = results;
		}
		var all = await store.GetRegionsAsync(cancel);
		lock (known)
		{
			if (results == before)
			{
				regions = (all, time.GetUtcNow());
			}
		}
		return all;
	}

	public async Task<IReadOnlyList<PastMatch>> GetHistoryAsync(long account, CancellationToken cancel)
	{
		long before;
		lock (known)
		{
			if (histories.TryGetValue(account, out var found) && time.GetUtcNow() - found.At < MaxAge)
			{
				return found.Matches;
			}
			before = results;
		}
		var matches = await store.GetHistoryAsync(account, cancel);
		lock (known)
		{
			if (results == before)
			{
				if (histories.Count >= MaxHistories)
				{
					histories.Clear();
				}
				histories[account] = (matches, time.GetUtcNow());
			}
		}
		return matches;
	}

	/// <summary>Not remembered: only a match's server asks, while the database is awake from its result.</summary>
	public Task<(DateTimeOffset EndedAt, bool HasReplay)?> FindMatchAsync(Guid match, CancellationToken cancel) => store.FindMatchAsync(match, cancel);

	public async Task AddReplayAsync(Guid match, int version, int bytes, CancellationToken cancel)
	{
		try
		{
			await store.AddReplayAsync(match, version, bytes, cancel);
		}
		finally
		{
			lock (known)
			{
				++results;
				ForgetHistories(match);
			}
		}
	}

	/// <summary>Of whoever played in it. While locked.</summary>
	void ForgetHistories(Guid match)
	{
		foreach (var account in histories.Where(history => history.Value.Matches.Any(past => past.Id == match)).Select(history => history.Key).ToList())
		{
			histories.Remove(account);
		}
	}

	public async Task<IReadOnlyList<Clip>> GetClipsAsync(long account, CancellationToken cancel)
	{
		long before;
		lock (known)
		{
			if (clips.TryGetValue(account, out var found) && time.GetUtcNow() - found.At < MaxAge)
			{
				return found.Clips;
			}
			before = results;
		}
		var own = await store.GetClipsAsync(account, cancel);
		lock (known)
		{
			if (results == before)
			{
				if (clips.Count >= MaxHistories)
				{
					clips.Clear();
				}
				clips[account] = (own, time.GetUtcNow());
			}
		}
		return own;
	}

	public async Task AddClipAsync(long account, ClipRequest clip, CancellationToken cancel)
	{
		try
		{
			await store.AddClipAsync(account, clip, cancel);
		}
		finally
		{
			lock (known)
			{
				++results;
				clips.Remove(account);
				ForgetHistories(clip.Match); // Its replay is kept now.
			}
		}
	}

	public async Task<Guid?> DeleteClipAsync(long account, Guid clip, CancellationToken cancel)
	{
		Guid? match = null;
		var isKnown = false;
		try
		{
			match = await store.DeleteClipAsync(account, clip, cancel);
			isKnown = true;
			return match;
		}
		finally
		{
			lock (known)
			{
				++results;
				clips.Remove(account);
				if (match is { } last)
				{
					ForgetHistories(last);
				}
				else if (!isKnown)
				{
					histories.Clear(); // It may have been the last one all the same, with only the answer lost.
				}
			}
		}
	}
}
