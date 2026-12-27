using System.Security.Cryptography;

namespace MatchService;

/// <summary>Join codes such as "7K3M-Q2XP": random enough (40 bits) that nobody finds a match by guessing.</summary>
public static class JoinCode
{
	/// <summary>Without the easily confused 0/O and 1/I. The game's Online/JoinCode.cpp has the same.</summary>
	const string Alphabet = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";

	public static string Create() => RandomNumberGenerator.GetString(Alphabet, 4) + "-" + RandomNumberGenerator.GetString(Alphabet, 4);

	public static bool IsValid(string code) =>
		code.Length == 9 && code[4] == '-' && code.Where((_, index) => index != 4).All(Alphabet.Contains);
}
