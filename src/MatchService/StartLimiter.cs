namespace MatchService;

/// <summary>How many matches, or other things, each player may start in an hour, or another time. Kept in memory: a restart forgets it.</summary>
public class StartLimiter(int most, TimeProvider time, TimeSpan? per = null)
{
	readonly TimeSpan window = per ?? TimeSpan.FromHours(1);
	readonly Dictionary<string, List<DateTimeOffset>> starts = [];

	/// <summary>Counts a start, unless the player has none left.</summary>
	public bool TryTake(string player)
	{
		lock (starts)
		{
			var now = time.GetUtcNow();
			foreach (var (other, times) in starts)
			{
				times.RemoveAll(at => now - at >= window);
				if (times.Count == 0)
				{
					starts.Remove(other);
				}
			}
			if (!starts.TryGetValue(player, out var mine))
			{
				starts[player] = mine = [];
			}
			if (mine.Count >= most)
			{
				return false;
			}
			mine.Add(now);
			return true;
		}
	}

	/// <summary>For a start that was counted but refused.</summary>
	public void GiveBack(string player)
	{
		lock (starts)
		{
			if (starts.TryGetValue(player, out var mine) && mine.Count > 0)
			{
				mine.RemoveAt(mine.Count - 1);
			}
		}
	}
}
