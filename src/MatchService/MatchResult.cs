using System.Globalization;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Text.RegularExpressions;

namespace MatchService;

public enum EndedBy
{
	/// <summary>Someone reached the kills to win.</summary>
	Score,
	/// <summary>Someone left, and so lost.</summary>
	Leaving,
}

/// <param name="Account">Their Steam ID, or null for a bot.</param>
/// <param name="BotDifficulty">Only for bots.</param>
/// <param name="ShotsHit">Rifle shots that hit at least one player.</param>
public record PlayerResult(int Slot, bool Won, int Kills, int Deaths, int RifleKills, int HeadshotKills, int GrenadeKills, int RocketKills, int MeleeKills,
	int ShotsFired, int ShotsHit, string? Account = null, BotDifficulty? BotDifficulty = null)
{
	/// <summary>Steam IDs of people start here; there are 32 bits of them.</summary>
	const long FirstAccount = 76561197960265728;

	[JsonIgnore]
	public long? AccountId => ParseAccount(Account);

	public static long? ParseAccount(string? account) =>
		long.TryParse(account, NumberStyles.None, CultureInfo.InvariantCulture, out var id) && id is >= FirstAccount and <= FirstAccount + uint.MaxValue ? id : null;
}

/// <summary>What a match's server says happened in it. See etc/design/player-stats.md.</summary>
/// <param name="Id">Made by the server, so that sending a result twice does no harm.</param>
/// <param name="Seconds">In play.</param>
public record MatchResult(Guid Id, string Mode, string Map, int Seconds, int KillsToWin, EndedBy EndedBy, PlayerResult[] Players)
{
	const int MaxSeconds = 24 * 60 * 60;
	const int MaxKills = 1000;
	const int MaxShots = 100_000;

	/// <summary>Strict, as a field that's missing would otherwise count as 0.</summary>
	static readonly JsonSerializerOptions Json = new(JsonSerializerDefaults.Web)
	{
		Converters = { new JsonStringEnumConverter(JsonNamingPolicy.CamelCase, allowIntegerValues: false) },
		NumberHandling = JsonNumberHandling.Strict,
		RespectNullableAnnotations = true,
		RespectRequiredConstructorParameters = true,
	};

	[JsonIgnore]
	public bool HasBots => Players.Any(player => player.BotDifficulty is not null);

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
		if (Players is not [not null, not null] || Players[0].Slot == Players[1].Slot || Players.Any(player => player.Slot is < 0 or > 1))
		{
			return "Not two players, in slots 0 and 1.";
		}
		if (Players.Count(player => player.Won) != 1)
		{
			return "Not one winner.";
		}
		if (Players.Any(player => player.Account is null == player.BotDifficulty is null || (player.Account is not null && player.AccountId is null)))
		{
			return "Each player has either a Steam ID or a bot's difficulty.";
		}
		if (Players.All(player => player.Account is null) || Players[0].AccountId == Players[1].AccountId)
		{
			return "Nobody to record it for, or the same player twice.";
		}
		foreach (var player in Players)
		{
			int[] kills = [player.Kills, player.Deaths, player.RifleKills, player.HeadshotKills, player.GrenadeKills, player.RocketKills, player.MeleeKills];
			if (kills.Any(count => count is < 0 or > MaxKills) || player.ShotsFired is < 0 or > MaxShots || player.ShotsHit < 0 || player.ShotsHit > player.ShotsFired)
			{
				return "A number is out of range.";
			}
			if (player.RifleKills + player.GrenadeKills + player.RocketKills + player.MeleeKills != player.Kills || player.HeadshotKills > player.RifleKills)
			{
				return "The kills don't add up.";
			}
			if (EndedBy == EndedBy.Score && player.Won && player.Kills < KillsToWin)
			{
				return "The winner didn't have the kills to win.";
			}
		}
		return null;
	}
}
