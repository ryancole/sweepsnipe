namespace MatchService;

/// <summary>A match someone played, as the database has it.</summary>
/// <param name="Opponent">Their Steam ID. Null once their data is deleted.</param>
/// <param name="RatingChange">Null if it wasn't rated.</param>
/// <param name="ReplayVersion">Null if there's no replay.</param>
/// <param name="KeptReplay">It has clips, so it's kept longer than others.</param>
/// <param name="Slot">The player's own.</param>
public record PastMatch(Guid Id, DateTime EndedAt, string Mode, string Map, int Seconds, EndedBy EndedBy, bool Won, int Kills, int OpponentKills, long? Opponent,
	int? RatingChange, int? ReplayVersion, bool KeptReplay = false, int Slot = 0)
{
	public bool HasReplay(DateTimeOffset now) => ReplayVersion is not null && (KeptReplay || now.UtcDateTime - EndedAt < Replays.Kept);
}

/// <param name="Opponent">Their name on Steam now. Null if Steam doesn't say, or their data is deleted.</param>
/// <param name="Replay">The version of the game's replays it can be watched with. Null if there's none.</param>
/// <param name="Slot">The player's own, 0 or 1, to know them in the replay.</param>
public record HistoryEntry(Guid Id, DateTimeOffset EndedAt, string Mode, string Map, int Seconds, EndedBy EndedBy, bool Won, int Kills, int OpponentKills, string? Opponent,
	int? RatingChange, int Slot, int? Replay);

/// <summary>A player's last matches, for themselves. It gives away nobody's Steam ID.</summary>
public record History(IReadOnlyList<HistoryEntry> Matches)
{
	public const int MaxMatches = 50;

	/// <param name="hasStorage">Without it, no replay can be watched.</param>
	public static History For(IReadOnlyList<PastMatch> matches, IReadOnlyDictionary<long, string> names, bool hasStorage, DateTimeOffset now) => new([.. matches.Select(match =>
		new HistoryEntry(match.Id, new DateTimeOffset(DateTime.SpecifyKind(match.EndedAt, DateTimeKind.Utc)), match.Mode, match.Map, match.Seconds, match.EndedBy, match.Won, match.Kills,
			match.OpponentKills, match.Opponent is { } opponent ? names.GetValueOrDefault(opponent) : null, match.RatingChange, match.Slot,
			hasStorage && match.HasReplay(now) ? match.ReplayVersion : null))]);
}
