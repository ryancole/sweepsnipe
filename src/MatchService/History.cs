namespace MatchService;

/// <summary>A match someone played, as the database has it.</summary>
/// <param name="Kills">The player's own.</param>
/// <param name="OpponentKills">The other team's points.</param>
/// <param name="Opponent">The Steam ID of the only one, in a duel. Null once their data is deleted, and in a match with teammates.</param>
/// <param name="RatingChange">Null if it wasn't rated.</param>
/// <param name="ReplayVersion">Null if there's no replay.</param>
/// <param name="KeptReplay">It has clips, so it's kept longer than others.</param>
/// <param name="Slot">The player's own.</param>
/// <param name="TeamKills">The points of the player's team.</param>
/// <param name="TeamSize">Everyone who played on it, the player included.</param>
public record PastMatch(Guid Id, DateTime EndedAt, string Mode, string Map, int Seconds, EndedBy EndedBy, bool Won, int Kills, int OpponentKills, long? Opponent,
	int? RatingChange, int? ReplayVersion, bool KeptReplay = false, int Slot = 0, int TeamKills = 0, int TeamSize = 1, int Opponents = 1)
{
	public bool IsDuel => TeamSize == 1 && Opponents == 1;

	public bool HasReplay(DateTimeOffset now) => ReplayVersion is not null && (KeptReplay || now.UtcDateTime - EndedAt < Replays.Kept);
}

/// <param name="Opponent">Their name on Steam now. Null if Steam doesn't say, or their data is deleted.</param>
/// <param name="Replay">The version of the game's replays it can be watched with. Null if there's none.</param>
/// <param name="Slot">The player's own, to know them in the replay.</param>
/// <param name="TeamKills">The points of the player's team. This and the numbers of players are null for a duel.</param>
public record HistoryEntry(Guid Id, DateTimeOffset EndedAt, string Mode, string Map, int Seconds, EndedBy EndedBy, bool Won, int Kills, int OpponentKills, string? Opponent,
	int? RatingChange, int Slot, int? Replay, int? TeamKills = null, int? TeamSize = null, int? Opponents = null);

/// <summary>A player's last matches, for themselves. It gives away nobody's Steam ID.</summary>
public record History(IReadOnlyList<HistoryEntry> Matches)
{
	public const int MaxMatches = 50;

	/// <param name="hasStorage">Without it, no replay can be watched.</param>
	public static History For(IReadOnlyList<PastMatch> matches, IReadOnlyDictionary<long, string> names, bool hasStorage, DateTimeOffset now) => new([.. matches.Select(match =>
		new HistoryEntry(match.Id, new DateTimeOffset(DateTime.SpecifyKind(match.EndedAt, DateTimeKind.Utc)), match.Mode, match.Map, match.Seconds, match.EndedBy, match.Won, match.Kills,
			match.OpponentKills, match.Opponent is { } opponent ? names.GetValueOrDefault(opponent) : null, match.RatingChange, match.Slot,
			hasStorage && match.HasReplay(now) ? match.ReplayVersion : null,
			match.IsDuel ? null : match.TeamKills, match.IsDuel ? null : match.TeamSize, match.IsDuel ? null : match.Opponents))]);
}
