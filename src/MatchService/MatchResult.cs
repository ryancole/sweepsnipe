using System.Globalization;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Text.RegularExpressions;

namespace MatchService;

public enum EndedBy
{
	/// <summary>A team reached the kills to win.</summary>
	Score,
	/// <summary>Everyone on a team left, which so lost.</summary>
	Leaving,
}

/// <param name="Slot">A number nobody else in the match has.</param>
/// <param name="Account">Their Steam ID.</param>
/// <param name="Won">Their team won, and they were there to the end.</param>
/// <param name="Team">0 or 1. Servers from before there were teams don't say: each player was a team, with the number of their slot.</param>
/// <param name="FriendlyKills">Teammates they killed, each of which cost their team a point. Not among the kills.</param>
/// <param name="ShotsHit">Rifle shots that hit at least one player.</param>
public record PlayerResult(int Slot, string Account, bool Won, int Kills, int Deaths, int RifleKills, int HeadshotKills, int GrenadeKills, int RocketKills, int MeleeKills,
	int ShotsFired, int ShotsHit, int? Team = null, int FriendlyKills = 0)
{
	/// <summary>Steam IDs of people start here; there are 32 bits of them.</summary>
	const long FirstAccount = 76561197960265728;

	/// <summary>Slots are below this. It's more than play at once, as whoever comes after someone who left gets a new one.</summary>
	public const int MaxSlots = 64;

	[JsonIgnore]
	public int Side => Team ?? Slot;

	[JsonIgnore]
	public long? AccountId => ParseAccount(Account);

	public static long? ParseAccount(string? account) =>
		long.TryParse(account, NumberStyles.None, CultureInfo.InvariantCulture, out var id) && id is >= FirstAccount and <= FirstAccount + uint.MaxValue ? id : null;
}

/// <summary>What a match's server says happened in it. Only matches between people: those with a bot aren't recorded. See etc/design/player-stats.md.</summary>
/// <param name="Id">Made by the server, so that sending a result twice does no harm.</param>
/// <param name="Seconds">In play.</param>
/// <param name="Rated">Whether it changes ratings: only matchmade ones do. Servers from before there was matchmaking don't say.</param>
public record MatchResult(Guid Id, string Mode, string Map, int Seconds, int KillsToWin, EndedBy EndedBy, PlayerResult[] Players, bool Rated = false)
{
	const int MaxSeconds = 24 * 60 * 60;
	const int MaxKills = 1000;
	const int MaxShots = 100_000;

	/// <summary>For one with as many players as there can be, the most its JSON takes.</summary>
	public const int MaxBytes = 24 * 1024;

	/// <summary>A team's points.</summary>
	int Score(int side) => Players.Where(player => player.Side == side).Sum(player => player.Kills - player.FriendlyKills);

	/// <summary>Strict, as a field that's missing would otherwise count as 0.</summary>
	static readonly JsonSerializerOptions Json = new(JsonSerializerDefaults.Web)
	{
		Converters = { new JsonStringEnumConverter(JsonNamingPolicy.CamelCase, allowIntegerValues: false) },
		NumberHandling = JsonNumberHandling.Strict,
		RespectNullableAnnotations = true,
		RespectRequiredConstructorParameters = true,
	};

	/// <returns>Null, with what's wrong, if it isn't a result or can't have happened.</returns>
	public static MatchResult? Parse(ReadOnlySpan<byte> json, out string? problem)
	{
		try
		{
			var result = JsonSerializer.Deserialize<MatchResult>(json, Json);
			problem = result is null ? "Not a result." : result.FindProblem();
			return problem is null ? result : null;
		}
		catch (JsonException error)
		{
			problem = error.Message;
			return null;
		}
	}

	string? FindProblem()
	{
		if (Id == Guid.Empty)
		{
			return "No id.";
		}
		if (!Regex.IsMatch(Mode, @"\A[A-Za-z0-9_]{1,32}\z") || !Regex.IsMatch(Map, @"\A[A-Za-z0-9_]{1,64}\z"))
		{
			return "Not the name of a mode or map.";
		}
		if (Seconds is < 0 or > MaxSeconds || KillsToWin is < 1 or > byte.MaxValue)
		{
			return "Seconds or killsToWin is out of range.";
		}
		if (Players.Length is < 2 or > PlayerResult.MaxSlots || Players.Any(player => player is null) || Players.Any(player => player.Slot is < 0 or >= PlayerResult.MaxSlots)
			|| Players.DistinctBy(player => player.Slot).Count() != Players.Length)
		{
			return "Not two players or more, each in a slot of their own.";
		}
		if (Players.Any(player => player.Side is < 0 or > 1) || Players.DistinctBy(player => player.Side).Count() != 2)
		{
			return "Not two teams.";
		}
		if (Players.Where(player => player.Won).DistinctBy(player => player.Side).Count() != 1)
		{
			return "Not one winning team.";
		}
		// Someone who comes back when their old team is full is there twice.
		if (Players.Any(player => player.AccountId is null) || Players.DistinctBy(player => player.AccountId).Count() < 2)
		{
			return "Not the Steam IDs of people.";
		}
		if (Rated && (Players.Length != 2 || Players[0].AccountId == Players[1].AccountId))
		{
			return "Only duels are rated.";
		}
		foreach (var player in Players)
		{
			int[] kills = [player.Kills, player.Deaths, player.RifleKills, player.HeadshotKills, player.GrenadeKills, player.RocketKills, player.MeleeKills, player.FriendlyKills];
			if (kills.Any(count => count is < 0 or > MaxKills) || player.ShotsFired is < 0 or > MaxShots || player.ShotsHit < 0 || player.ShotsHit > player.ShotsFired)
			{
				return "A number is out of range.";
			}
			if (player.RifleKills + player.GrenadeKills + player.RocketKills + player.MeleeKills != player.Kills || player.HeadshotKills > player.RifleKills)
			{
				return "The kills don't add up.";
			}
		}
		var winner = Players.First(player => player.Won).Side;
		if (EndedBy == EndedBy.Score && (Score(winner) < KillsToWin || Score(winner) <= Score(1 - winner)))
		{
			return "The winners didn't have the kills to win.";
		}
		return null;
	}
}
