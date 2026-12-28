using System.Data;
using Microsoft.Data.SqlClient;

namespace MatchService;

public class StatsOptions
{
	/// <summary>The SQL database with the tables of scripts/server/sql. Empty: nothing is recorded.</summary>
	public string ConnectionString { get; set; } = "";
}

/// <summary>One player's totals. Rates are left to whoever shows them.</summary>
public record Totals(long Matches, long Wins, long Seconds, long Kills, long Deaths, long RifleKills, long HeadshotKills, long GrenadeKills, long RocketKills,
	long MeleeKills, long ShotsFired, long ShotsHit)
{
	public static readonly Totals None = new(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
}

/// <param name="People">From matches between people.</param>
/// <param name="Bots">From matches with a bot.</param>
public record PlayerStats(Totals People, Totals Bots);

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

	const string AddMatch = """
		INSERT INTO dbo.Matches (Id, EndedAt, Mode, Map, Seconds, KillsToWin, EndedBy, HasBots)
		VALUES (@Id, @EndedAt, @Mode, @Map, @Seconds, @KillsToWin, @EndedBy, @HasBots);
		""";

	const string AddPlayer = """
		INSERT INTO dbo.MatchPlayers (MatchId, Slot, AccountId, BotDifficulty, Won, Kills, Deaths, RifleKills, HeadshotKills, GrenadeKills, RocketKills, MeleeKills,
			ShotsFired, ShotsHit)
		VALUES (@MatchId, @Slot, @AccountId, @BotDifficulty, @Won, @Kills, @Deaths, @RifleKills, @HeadshotKills, @GrenadeKills, @RocketKills, @MeleeKills,
			@ShotsFired, @ShotsHit);
		""";

	const string GetTotals = """
		SELECT m.HasBots, COUNT_BIG(*), SUM(CAST(p.Won AS bigint)), SUM(CAST(m.Seconds AS bigint)), SUM(CAST(p.Kills AS bigint)), SUM(CAST(p.Deaths AS bigint)),
			SUM(CAST(p.RifleKills AS bigint)), SUM(CAST(p.HeadshotKills AS bigint)), SUM(CAST(p.GrenadeKills AS bigint)), SUM(CAST(p.RocketKills AS bigint)),
			SUM(CAST(p.MeleeKills AS bigint)), SUM(CAST(p.ShotsFired AS bigint)), SUM(CAST(p.ShotsHit AS bigint))
		FROM dbo.MatchPlayers p JOIN dbo.Matches m ON m.Id = p.MatchId
		WHERE p.AccountId = @AccountId
		GROUP BY m.HasBots;
		""";

	/// <summary>Without a pool, as a connection kept open would keep Azure's database awake, which uses up its free time.</summary>
	readonly string connectionString = new SqlConnectionStringBuilder(options.ConnectionString) { Pooling = false }.ConnectionString;

	public Task AddAsync(MatchResult result, CancellationToken cancel) => UseAsync(async connection =>
	{
		await using var transaction = (SqlTransaction)await connection.BeginTransactionAsync(cancel);
		await using (var command = new SqlCommand(AddMatch, connection, transaction))
		{
			command.Parameters.Add("@Id", SqlDbType.UniqueIdentifier).Value = result.Id;
			command.Parameters.Add("@EndedAt", SqlDbType.DateTime2).Value = time.GetUtcNow().UtcDateTime;
			command.Parameters.Add("@Mode", SqlDbType.VarChar, 32).Value = result.Mode;
			command.Parameters.Add("@Map", SqlDbType.VarChar, 64).Value = result.Map;
			command.Parameters.Add("@Seconds", SqlDbType.Int).Value = result.Seconds;
			command.Parameters.Add("@KillsToWin", SqlDbType.TinyInt).Value = result.KillsToWin;
			command.Parameters.Add("@EndedBy", SqlDbType.VarChar, 16).Value = result.EndedBy.ToString();
			command.Parameters.Add("@HasBots", SqlDbType.Bit).Value = result.HasBots;
			try
			{
				await command.ExecuteNonQueryAsync(cancel);
			}
			catch (SqlException error) when (error.Number == DuplicateKey)
			{
				return true; // Sent before, and stored whole: it's one transaction.
			}
		}
		foreach (var player in result.Players)
		{
			await using var command = new SqlCommand(AddPlayer, connection, transaction);
			command.Parameters.Add("@MatchId", SqlDbType.UniqueIdentifier).Value = result.Id;
			command.Parameters.Add("@Slot", SqlDbType.TinyInt).Value = player.Slot;
			command.Parameters.Add("@AccountId", SqlDbType.BigInt).Value = (object?)player.AccountId ?? DBNull.Value;
			command.Parameters.Add("@BotDifficulty", SqlDbType.VarChar, 16).Value = (object?)player.BotDifficulty?.ToString() ?? DBNull.Value;
			command.Parameters.Add("@Won", SqlDbType.Bit).Value = player.Won;
			command.Parameters.Add("@Kills", SqlDbType.SmallInt).Value = player.Kills;
			command.Parameters.Add("@Deaths", SqlDbType.SmallInt).Value = player.Deaths;
			command.Parameters.Add("@RifleKills", SqlDbType.SmallInt).Value = player.RifleKills;
			command.Parameters.Add("@HeadshotKills", SqlDbType.SmallInt).Value = player.HeadshotKills;
			command.Parameters.Add("@GrenadeKills", SqlDbType.SmallInt).Value = player.GrenadeKills;
			command.Parameters.Add("@RocketKills", SqlDbType.SmallInt).Value = player.RocketKills;
			command.Parameters.Add("@MeleeKills", SqlDbType.SmallInt).Value = player.MeleeKills;
			command.Parameters.Add("@ShotsFired", SqlDbType.Int).Value = player.ShotsFired;
			command.Parameters.Add("@ShotsHit", SqlDbType.Int).Value = player.ShotsHit;
			await command.ExecuteNonQueryAsync(cancel);
		}
		await transaction.CommitAsync(cancel);
		return true;
	}, cancel);

	public Task<PlayerStats> GetStatsAsync(long account, CancellationToken cancel) => UseAsync(async connection =>
	{
		await using var command = new SqlCommand(GetTotals, connection);
		command.Parameters.Add("@AccountId", SqlDbType.BigInt).Value = account;
		await using var rows = await command.ExecuteReaderAsync(cancel);
		var stats = new PlayerStats(Totals.None, Totals.None);
		while (await rows.ReadAsync(cancel))
		{
			var totals = new Totals(rows.GetInt64(1), rows.GetInt64(2), rows.GetInt64(3), rows.GetInt64(4), rows.GetInt64(5), rows.GetInt64(6), rows.GetInt64(7),
				rows.GetInt64(8), rows.GetInt64(9), rows.GetInt64(10), rows.GetInt64(11), rows.GetInt64(12));
			stats = rows.GetBoolean(0) ? stats with { Bots = totals } : stats with { People = totals };
		}
		return stats;
	}, cancel);

	async Task<T> UseAsync<T>(Func<SqlConnection, Task<T>> use, CancellationToken cancel)
	{
		try
		{
			await using var connection = new SqlConnection(connectionString);
			await connection.OpenAsync(cancel);
			return await use(connection);
		}
		catch (SqlException error) when (!cancel.IsCancellationRequested)
		{
			throw new StoreUnavailableException(error);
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
