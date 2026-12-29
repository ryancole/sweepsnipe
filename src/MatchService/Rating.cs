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

	/// <summary>The most one match can change.</summary>
	const int NewPlayerStep = 40, Step = 20;
	/// <summary>Someone this much better is expected to win 10 times as often as they lose.</summary>
	const double TenToOne = 400;

	/// <summary>From 0 to 1.</summary>
	public static double ChanceToWin(long rating, long opponent) => 1 / (1 + Math.Pow(10, (opponent - rating) / TenToOne));

	/// <param name="rating">Both ratings are from before the match.</param>
	/// <param name="ratedMatches">How many of theirs were rated before this one.</param>
	public static int Change(long rating, long opponent, long ratedMatches, bool won) =>
		(int)Math.Round((ratedMatches < NewPlayerMatches ? NewPlayerStep : Step) * ((won ? 1 : 0) - ChanceToWin(rating, opponent)), MidpointRounding.AwayFromZero);
}
