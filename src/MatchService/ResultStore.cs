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
	Task AddAsync(MatchResult result, CancellationToken cancel);

	/// <param name="account">A Steam ID.</param>
	Task<PlayerStats> GetStatsAsync(long account, CancellationToken cancel);
}

public class SqlResultStore(StatsOptions options, TimeProvider time) : IResultStore
{
	const int DuplicateKey = 2627;

	/// <summary>Without a pool, as a connection kept open would keep Azure's database awake, which uses up its free time.</summary>
	readonly DbContextOptions<StatsDb> database = new DbContextOptionsBuilder<StatsDb>()
		.UseSqlServer(new SqlConnectionStringBuilder(options.ConnectionString) { Pooling = false }.ConnectionString).Options;

	public Task AddAsync(MatchResult result, CancellationToken cancel) => UseAsync(async db =>
	{
		// Should two results of one player ever come at once, both start from the same rating. Neither change is lost, as they're added up.
		var accounts = result.Players.Select(player => player.AccountId).ToArray();
		var before = !result.Rated ? [] : await db.MatchPlayers.Where(player => accounts.Contains(player.AccountId)).GroupBy(player => player.AccountId)
			.Select(all => new { Account = all.Key, Points = all.Sum(player => (long)(player.RatingChange ?? 0)), Rated = all.Sum(player => player.RatingChange != null ? 1L : 0L) })
			.ToListAsync(cancel);
		(long Rating, long Rated) Before(PlayerResult player) =>
			before.Find(all => all.Account == player.AccountId) is { } all ? (Rating.Start + all.Points, all.Rated) : (Rating.Start, 0);
		short? ChangeFor(PlayerResult player)
		{
			if (!result.Rated)
			{
				return null;
			}
			var (rating, rated) = Before(player);
			var opponent = Before(result.Players.Single(other => other.Slot != player.Slot)).Rating;
			return checked((short)Rating.Change(rating, opponent, rated, player.Won));
		}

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
				AccountId = player.AccountId,
				Won = player.Won,
				Kills = checked((short)player.Kills),
				Deaths = checked((short)player.Deaths),
				RifleKills = checked((short)player.RifleKills),
				HeadshotKills = checked((short)player.HeadshotKills),
				GrenadeKills = checked((short)player.GrenadeKills),
				RocketKills = checked((short)player.RocketKills),
				MeleeKills = checked((short)player.MeleeKills),
				ShotsFired = player.ShotsFired,
				ShotsHit = player.ShotsHit,
				RatingChange = ChangeFor(player),
			})],
		});
		try
		{
			return await db.SaveChangesAsync(cancel); // All of it or nothing: it's one transaction.
		}
		catch (DbUpdateException error) when (error.InnerException is SqlException { Number: DuplicateKey })
		{
			// Sent before, unless something else is there twice.
			return await db.Matches.AnyAsync(match => match.Id == result.Id, cancel) ? 0 : throw error.InnerException;
		}
	}, cancel);

	public Task<PlayerStats> GetStatsAsync(long account, CancellationToken cancel) => UseAsync(async db =>
		await db.MatchPlayers.Where(player => player.AccountId == account).GroupBy(player => player.AccountId).Select(all => new PlayerStats(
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
			Rating.Start + all.Sum(player => (long)(player.RatingChange ?? 0)))).SingleOrDefaultAsync(cancel) ?? PlayerStats.None, cancel);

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
/// Remembers stats until the player's next result, so that looking at them again and again doesn't wake the database or keep
/// it awake. That's right only as long as one copy of the service runs and nothing else writes to the database; whatever is
/// changed by hand shows after a day at most.
/// </summary>
public class CachedResultStore(IResultStore store, TimeProvider time) : IResultStore
{
	const int MaxPlayers = 10_000;
	static readonly TimeSpan MaxAge = TimeSpan.FromDays(1);

	readonly Dictionary<long, (PlayerStats Stats, DateTimeOffset At)> known = [];
	/// <summary>Counts results, to notice one that came while stats were being read.</summary>
	long results;

	public async Task AddAsync(MatchResult result, CancellationToken cancel)
	{
		try
		{
			await store.AddAsync(result, cancel);
		}
		finally
		{
			// Also if it failed: it may have been stored all the same, with only the answer lost.
			lock (known)
			{
				++results;
				foreach (var player in result.Players)
				{
					if (player.AccountId is { } account)
					{
						known.Remove(account);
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
}
