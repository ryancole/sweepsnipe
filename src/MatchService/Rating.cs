using System.Text.Json;

namespace MatchService;

/// <summary>What a match's server sends to ask how good a player is.</summary>
public record RatingRequest(string? Account)
{
	/// <returns>The player's Steam ID, or null if it makes no sense.</returns>
	public static long? Parse(ReadOnlySpan<byte> json)
	{
		try
		{
			return PlayerResult.ParseAccount(JsonSerializer.Deserialize<RatingRequest>(json, JsonSerializerOptions.Web)?.Account);
		}
		catch (JsonException)
		{
			return null;
		}
	}
}

/// <summary>
/// How good a player is, as chess rates them (Elo): beating someone better gives more points than beating someone worse,
/// and losing costs as much as the win was unlikely. Everyone begins at Start, and each matchmade match changes it. The rating is in RatedPlayer. See
/// etc/design/player-stats.md.
/// </summary>
public static class Rating
{
	public const int Start = 1200;
	/// <summary>In a player's first matches their rating moves faster, to get near where it belongs.</summary>
	public const int NewPlayerMatches = 30;

	/// <summary>
	/// Against the same opponent only so many matches count within this time, so that two friends can't trade wins: the
	/// first ones fully, a few more by half, then none.
	/// </summary>
	public static readonly TimeSpan RepeatWindow = TimeSpan.FromDays(1);
	public const int FullRepeats = 3, MaxRepeats = 6;

	/// <param name="earlier">How many matches between the same two have counted within RepeatWindow.</param>
	/// <returns>How much of its change the next one makes, from 0 to 1.</returns>
	public static double Share(int earlier) => earlier < FullRepeats ? 1 : earlier < MaxRepeats ? 0.5 : 0;

	/// <summary>The most one match can change.</summary>
	const int NewPlayerStep = 40, Step = 20;
	/// <summary>Someone this much better is expected to win 10 times as often as they lose.</summary>
	const double TenToOne = 400;

	/// <summary>From 0 to 1.</summary>
	public static double ChanceToWin(long rating, long opponent) => 1 / (1 + Math.Pow(10, (opponent - rating) / TenToOne));

	/// <param name="rating">Both ratings are from before the match.</param>
	/// <param name="ratedMatches">How many of theirs were rated before this one.</param>
	/// <param name="share">See Share.</param>
	public static int Change(long rating, long opponent, long ratedMatches, bool won, double share = 1) =>
		(int)Math.Round(share * (ratedMatches < NewPlayerMatches ? NewPlayerStep : Step) * ((won ? 1 : 0) - ChanceToWin(rating, opponent)), MidpointRounding.AwayFromZero);
}
