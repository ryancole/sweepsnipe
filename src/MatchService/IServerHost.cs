using System.Text.Json.Serialization;

namespace MatchService;

public enum BotDifficulty { Easy, Normal, Hard }

/// <param name="Map">A level's name, such as "Drydock".</param>
public record MatchRequest(string Map, int Bots = 0, BotDifficulty BotDifficulty = BotDifficulty.Normal)
{
	/// <summary>For a matchmade match: what the server gets as MatchedPlayers.Variable. Never from a request, as it makes results rated.</summary>
	[JsonIgnore]
	public string? MatchedPlayers { get; init; }
}

public enum MatchStatus { Starting, Ready, Failed }

/// <param name="Code">What others type to join it.</param>
/// <param name="Status">Whether its server takes players yet, or never will.</param>
/// <param name="Address">"host:port" to connect the game to, once it's ready.</param>
public record Match(string Code, MatchStatus Status, string? Address = null);

/// <summary>The environment variables a server needs to report results (UResultReporter). PassSigner has its key.</summary>
public static class ReportVariables
{
	public const string Code = "SWEEPSNIPE_MATCH_CODE";
	/// <summary>This service, as the server reaches it.</summary>
	public const string Url = "SWEEPSNIPE_SERVICE_URL";
}

/// <summary>Every server allowed is already running.</summary>
public class NoRoomException : Exception;

/// <summary>This player's earlier match is still running.</summary>
public class AlreadyHostingException : Exception;

/// <summary>
/// Where dedicated servers run. Each match has its own, which ends itself once it has been empty for a while. The host
/// is also the record of what's running, so the service keeps no state and can restart at any time.
/// </summary>
public interface IServerHost
{
	/// <summary>Start a server. If the match returned is still starting, FindAsync tells when it's ready.</summary>
	/// <param name="player">The Steam ID of who asked, or null if that isn't checked.</param>
	/// <param name="cancel">If the player gives up meanwhile, the server goes too.</param>
	Task<Match> StartAsync(string code, MatchRequest request, string? player, CancellationToken cancel);

	/// <summary>Null if there's no such match, or it has ended.</summary>
	Task<Match?> FindAsync(string code, CancellationToken cancel);

	/// <summary>Delete a server that's still starting. False if there's no such server, or it takes players already.</summary>
	Task<bool> CancelAsync(string code, CancellationToken cancel);
}
