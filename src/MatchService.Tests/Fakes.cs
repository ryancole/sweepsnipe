using System.Net;
using System.Text.Json.Nodes;
using Azure.Core;

namespace MatchService.Tests;

class Clock : TimeProvider
{
	public DateTimeOffset Now = new(2026, 12, 27, 12, 0, 0, TimeSpan.Zero);
	public override DateTimeOffset GetUtcNow() => Now;
	public void Advance(double seconds) => Now += TimeSpan.FromSeconds(seconds);
}

class Credential : TokenCredential
{
	public override AccessToken GetToken(TokenRequestContext context, CancellationToken cancel) => new("token", DateTimeOffset.MaxValue);
	public override ValueTask<AccessToken> GetTokenAsync(TokenRequestContext context, CancellationToken cancel) => new(GetToken(context, cancel));
}

/// <summary>Answers requests with a function, and remembers them.</summary>
class Handler(Func<HttpRequestMessage, string, HttpResponseMessage> answer) : HttpMessageHandler
{
	public List<HttpRequestMessage> Requests { get; } = [];

	protected override async Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken cancel)
	{
		// Without a length it's sent in chunks, which Azure refuses for some requests, saying something else is wrong.
		Assert.False(request.Content is { Headers.ContentLength: null }, "The body has no length.");
		var body = request.Content is null ? "" : await request.Content.ReadAsStringAsync(cancel);
		lock (Requests)
		{
			Requests.Add(request);
			return answer(request, body);
		}
	}

	public static HttpResponseMessage Json(string json, HttpStatusCode status = HttpStatusCode.OK) => new(status) { Content = new StringContent(json) };
}

/// <summary>Azure's container groups, as far as the service uses them.</summary>
class FakeAzure
{
	public Dictionary<string, JsonObject> Groups { get; } = [];
	public Dictionary<string, string> Logs { get; } = [];
	/// <summary>Names the list leaves out, as Azure may for new ones.</summary>
	public HashSet<string> Unlisted { get; } = [];
	/// <summary>Whether it still lists deleted servers, and shows them when asked, as Azure may for a while.</summary>
	public bool DeletesSlowly { get; set; }
	/// <summary>Called when a server is created.</summary>
	public Action? Created { get; set; }
	public bool RefusesTags { get; set; }
	public bool RefusesCreate { get; set; }
	public Handler Handler { get; }

	public FakeAzure() => Handler = new Handler(Answer);

	public static string Name(string code) => $"sweepsnipe-{code.ToLowerInvariant()}-ci";
	public JsonNode Container(string code) => Groups[Name(code)]["properties"]!["containers"]![0]!["properties"]!;

	public void Become(string code, string state, int restarts = 0) =>
		Container(code)["instanceView"] = new JsonObject { ["restartCount"] = restarts, ["currentState"] = new JsonObject { ["state"] = state } };

	public void BecomeReady(string code)
	{
		Become(code, "Running");
		Logs[Name(code)] = "Starting\nSWEEPSNIPE READY\n";
	}

	HttpResponseMessage Answer(HttpRequestMessage request, string body)
	{
		Assert.Equal("Bearer token", request.Headers.Authorization!.ToString());
		Assert.Contains("api-version=", request.RequestUri!.Query);
		var path = request.RequestUri.AbsolutePath;
		Assert.StartsWith("/subscriptions/sub/resourceGroups/sweepsnipe-rg/providers/Microsoft.ContainerInstance/containerGroups", path);
		var rest = path.Split("/containerGroups")[1].Trim('/').Split('/');
		var name = rest[0];
		if (name == "")
		{
			// One per page, and without the state of containers, like the real one.
			var names = Groups.Keys.Where(key => !Unlisted.Contains(key)).ToList();
			var skip = request.RequestUri.Query.Split("&skip=") is [_, var number] ? int.Parse(number) : 0;
			var value = new JsonArray();
			foreach (var key in names.Skip(skip).Take(1))
			{
				var copy = Groups[key].DeepClone();
				(copy["properties"]?["containers"]?[0]?["properties"] as JsonObject)?.Remove("instanceView");
				value.Add(copy);
			}
			var page = new JsonObject { ["value"] = value };
			if (skip + 1 < names.Count)
			{
				page["nextLink"] = $"https://management.azure.com{path}?api-version=x&skip={skip + 1}";
			}
			return Handler.Json(page.ToJsonString());
		}
		if (request.Method == HttpMethod.Put)
		{
			if (RefusesCreate)
			{
				return Handler.Json("{\"error\":{\"code\":\"ServiceUnavailable\"}}", HttpStatusCode.Conflict);
			}
			var group = JsonNode.Parse(body)!.AsObject();
			group["name"] = name;
			group["properties"]!["provisioningState"] = "Creating";
			group["properties"]!["ipAddress"]!["ip"] = "20.1.2.3";
			Groups[name] = group;
			Created?.Invoke();
			return Handler.Json(group.ToJsonString(), HttpStatusCode.Created);
		}
		if (!Groups.TryGetValue(name, out var found))
		{
			return new HttpResponseMessage(HttpStatusCode.NotFound);
		}
		if (rest.Length > 1)
		{
			Assert.Equal("containers/server/logs", string.Join('/', rest[1..]));
			return Logs.TryGetValue(name, out var output)
				? Handler.Json(new JsonObject { ["content"] = output }.ToJsonString()) : new HttpResponseMessage(HttpStatusCode.Conflict);
		}
		if (request.Method == HttpMethod.Delete)
		{
			if (!DeletesSlowly)
			{
				Groups.Remove(name);
			}
			return new HttpResponseMessage(HttpStatusCode.OK);
		}
		if (request.Method == HttpMethod.Patch)
		{
			if (RefusesTags)
			{
				return new HttpResponseMessage(HttpStatusCode.InternalServerError);
			}
			found["tags"] = JsonNode.Parse(body)!["tags"]!.DeepClone();
		}
		return Handler.Json(found.ToJsonString());
	}
}
