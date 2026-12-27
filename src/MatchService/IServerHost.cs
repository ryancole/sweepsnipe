namespace MatchService;

public enum BotDifficulty { Easy, Normal, Hard }

/// <param name="Map">A level's name, such as "Drydock".</param>
public record MatchRequest(string Map, int Bots = 0, BotDifficulty BotDifficulty = BotDifficulty.Normal);

/// <param name="Code">What others type to join it.</param>
/// <param name="Address">"host:port" to connect the game to.</param>
public record Match(string Code, string Address);

/// <summary>Every server allowed is already running.</summary>
public class NoRoomException : Exception;

/// <summary>
/// Where dedicated servers run. Each match has its own, which ends itself once it has been empty for a while. The host
/// is also the record of what's running, so the service keeps no state and can restart at any time.
/// </summary>
public interface IServerHost
{
	/// <summary>Start a server. Returns once it takes players.</summary>
	Task<Match> StartAsync(string code, MatchRequest request, CancellationToken cancel);

	/// <summary>Null if there's no such match, or it has ended.</summary>
	Task<Match?> FindAsync(string code, CancellationToken cancel);
}
