namespace MatchService;

/// <summary>A player who has played a rated match, and their rating.</summary>
public record RankedPlayer(long AccountId, int Rating);

/// <param name="Place">Players with the same rating share the better place.</param>
/// <param name="Name">On Steam. Null if Steam didn't say.</param>
/// <param name="You">Whether it's the player who asked.</param>
public record LeaderboardEntry(int Place, string? Name, int Rating, bool You);

/// <summary>Everyone's place by rating, as one player sees it. It gives away nobody's Steam ID.</summary>
/// <param name="Players">How many have a place: all who have played a rated match.</param>
/// <param name="Place">The place of whoever asked, and their rating. Null if they have none yet.</param>
public record Leaderboard(int Players, int? Place, int? Rating, IReadOnlyList<LeaderboardEntry> Top)
{
	/// <summary>How many the game has room for.</summary>
	public const int TopPlayers = 10;

	/// <param name="ranking">Best first.</param>
	/// <param name="account">Whoever asks.</param>
	public static Leaderboard For(IReadOnlyList<RankedPlayer> ranking, long account, IReadOnlyDictionary<long, string> names)
	{
		var top = new List<LeaderboardEntry>();
		int? ownPlace = null, ownRating = null;
		var place = 0;
		for (var index = 0; index < ranking.Count && (index < TopPlayers || ownPlace is null); ++index)
		{
			var player = ranking[index];
			if (index == 0 || player.Rating != ranking[index - 1].Rating)
			{
				place = index + 1;
			}
			var isOwn = player.AccountId == account;
			if (isOwn)
			{
				(ownPlace, ownRating) = (place, player.Rating);
			}
			if (index < TopPlayers)
			{
				top.Add(new LeaderboardEntry(place, names.GetValueOrDefault(player.AccountId), player.Rating, isOwn));
			}
		}
		return new Leaderboard(ranking.Count, ownPlace, ownRating, top);
	}
}
