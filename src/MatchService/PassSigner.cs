using System.Security.Cryptography;
using System.Text;

namespace MatchService;

/// <summary>
/// Signs passes: they tell a match's server who a player is on Steam, without it having to ask anyone. Each match has a key
/// of its own, which its server gets, so a pass is good for one match only and a server can't make passes for others. The
/// game's side is SweepSnipeMatch/Game/PlayerPass.
/// </summary>
/// <param name="secret">What the keys are made from, so that the service needn't remember them. Empty: there are no passes.</param>
public class PassSigner(string secret)
{
	/// <summary>The environment variable a server reads its key from (SweepSnipe::PlayerPass).</summary>
	public const string KeyVariable = "SWEEPSNIPE_PASS_KEY";

	/// <summary>Set to 1, a server without a key lets anyone in. Otherwise it lets nobody in.</summary>
	public const string AnyoneVariable = "SWEEPSNIPE_ALLOW_ANYONE";

	public bool IsEnabled => secret.Length > 0;

	/// <summary>What the server of the match with this code checks passes with.</summary>
	public string KeyFor(string code) => IsEnabled
		? Convert.ToHexString(HMACSHA256.HashData(Encoding.UTF8.GetBytes(secret), Encoding.UTF8.GetBytes($"sweepsnipe pass key {code}")))
		: throw new InvalidOperationException("Passes need a secret.");

	/// <summary>Whether a match's server signed this result with its key. A result is JSON and a pass signs only digits, so neither signature does for the other.</summary>
	/// <param name="signature">In hexadecimal.</param>
	public bool IsSigned(string code, ReadOnlySpan<byte> result, string? signature)
	{
		var expected = HMACSHA1.HashData(Encoding.ASCII.GetBytes(KeyFor(code)), result);
		var given = new byte[expected.Length];
		return signature?.Length == 2 * expected.Length && Convert.FromHexString(signature, given, out _, out _) == System.Buffers.OperationStatus.Done
			&& CryptographicOperations.FixedTimeEquals(given, expected);
	}

	/// <param name="player">A Steam ID that Steam has confirmed.</param>
	/// <returns>The Steam ID, a hyphen and the signature: fit for a URL.</returns>
	public string Sign(string code, string player) =>
		// The engine has no other HMAC built in. SHA-1's weakness, collisions, doesn't matter to one.
		$"{player}-{Convert.ToHexString(HMACSHA1.HashData(Encoding.ASCII.GetBytes(KeyFor(code)), Encoding.ASCII.GetBytes(player)))}";

	/// <summary>What this player's game and the match's server encrypt their traffic with: AES-256. The server works it out from its own key.</summary>
	/// <returns>In hexadecimal. Only for that player, over HTTPS.</returns>
	public string TrafficKeyFor(string code, string player)
	{
		// Two signatures, as one is 20 bytes and the key 32. They start with a letter, so they're never a pass's or a result's.
		var key = Encoding.ASCII.GetBytes(KeyFor(code));
		byte[] Part(int number) => HMACSHA1.HashData(key, Encoding.ASCII.GetBytes($"sweepsnipe traffic key {number} {player}"));
		return Convert.ToHexString([.. Part(1), .. Part(2)[..12]]);
	}
}
