using System.Text.Json.Nodes;
using System.Text.RegularExpressions;

namespace MatchService;

public class SteamOptions
{
	/// <summary>Valve's public test app. Anyone on Steam can get a ticket for it.</summary>
	public const int TestAppId = 480;

	/// <summary>Web API key. Empty: anyone may start servers, which only a developer's machine allows.</summary>
	public string ApiKey { get; set; } = "";
	public int AppId { get; set; } = TestAppId;
	/// <summary>Takes a publisher's key. For an ordinary one: https://api.steampowered.com.</summary>
	public string ApiUrl { get; set; } = "https://partner.steam-api.com";
	/// <summary>Steam IDs that may start servers, separated by commas. Empty: everyone who has the game.</summary>
	public string AllowedHosts { get; set; } = "";

	public bool IsAllowed(string player)
	{
		var allowed = AllowedHosts.Split(',', StringSplitOptions.TrimEntries | StringSplitOptions.RemoveEmptyEntries);
		return allowed.Length == 0 || allowed.Contains(player);
	}

	/// <summary>For a service that faces the internet.</summary>
	public void Validate()
	{
		if (string.IsNullOrWhiteSpace(ApiKey))
		{
			throw new InvalidOperationException("Steam:ApiKey isn't set, so anyone could start servers.");
		}
		if (AppId == TestAppId && string.IsNullOrWhiteSpace(AllowedHosts))
		{
			throw new InvalidOperationException("Steam:AllowedHosts is empty with Valve's test app, so anyone on Steam could start servers.");
		}
	}
}

/// <summary>Asks Steam who a player is, from the ticket their game got with ISteamUser::GetAuthTicketForWebApi.</summary>
public class SteamAuth(SteamOptions options, HttpClient http)
{
	/// <summary>The game must ask for its ticket with this, so tickets meant for other services don't work here.</summary>
	public const string Identity = "sweepsnipe-match-service";

	/// <param name="ticket">In hexadecimal.</param>
	/// <returns>Their Steam ID, or null if the ticket isn't valid. Throws if Steam doesn't say.</returns>
	public virtual async Task<string?> VerifyAsync(string ticket, CancellationToken cancel)
	{
		if (!Regex.IsMatch(ticket, @"\A([0-9A-Fa-f]{2}){1,2560}\z"))
		{
			return null;
		}
		using var request = new HttpRequestMessage(HttpMethod.Get,
			$"{options.ApiUrl}/ISteamUserAuth/AuthenticateUserTicket/v1/?appid={options.AppId}&ticket={ticket}&identity={Identity}");
		// Not in the URL, where it could end up in logs.
		request.Headers.Add("x-webapi-key", options.ApiKey);
		using var response = await http.SendAsync(request, cancel);
		response.EnsureSuccessStatusCode();
		var answer = (await JsonNode.ParseAsync(await response.Content.ReadAsStreamAsync(cancel), cancellationToken: cancel))?["response"];
		if (answer?["params"] is { } player && (string?)player["result"] == "OK" && (string?)player["steamid"] is { Length: > 0 } id)
		{
			return id;
		}
		return answer?["error"] is not null ? null : throw new InvalidOperationException("Steam's answer makes no sense.");
	}
}
