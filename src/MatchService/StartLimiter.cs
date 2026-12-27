namespace MatchService;

/// <summary>How many matches each player may start in an hour. Kept in memory: a restart forgets it.</summary>
public class StartLimiter(int perHour, TimeProvider time)
{
	static readonly TimeSpan Window = TimeSpan.FromHours(1);
	readonly Dictionary<string, List<DateTimeOffset>> starts = [];

	/// <summary>Counts a start, unless the player has none left.</summary>
	public bool TryTake(string player)
	{
		lock (starts)
		{
			var now = time.GetUtcNow();
			foreach (var (other, times) in starts)
			{
				times.RemoveAll(at => now - at >= Window);
				if (times.Count == 0)
				{
					starts.Remove(other);
				}
			}
			if (!starts.TryGetValue(player, out var mine))
			{
				starts[player] = mine = [];
			}
			if (mine.Count >= perHour)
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
