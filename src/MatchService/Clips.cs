using System.Text.Json;
using System.Text.Json.Serialization;
using System.Text.RegularExpressions;

namespace MatchService;

/// <summary>A stretch of a match's replay that a player keeps: see etc/design/replays.md. Only they see it.</summary>
/// <param name="Id">Made by the game, so that saving it twice does no harm.</param>
/// <param name="Start">In the replay, in ms.</param>
/// <param name="Camera">The game's own notation (Replay::FClip), which the service only keeps.</param>
/// <param name="Label">What's in it, by the game's name for it, such as NoScope. Not free text, which would need moderating.</param>
public record ClipRequest(Guid Id, Guid Match, int Start, int End, string Camera, string? Label = null)
{
	const int MinMilliseconds = 1000;
	const int MaxMilliseconds = 60_000;
	const int MaxStart = 24 * 60 * 60 * 1000;
	public const int MaxCamera = 3000;
	public const int MaxLabel = 16;

	static readonly JsonSerializerOptions Json = new(JsonSerializerDefaults.Web)
	{
		NumberHandling = JsonNumberHandling.Strict,
		RespectNullableAnnotations = true,
		RespectRequiredConstructorParameters = true,
	};

	/// <returns>Null if it isn't one.</returns>
	public static ClipRequest? Parse(ReadOnlySpan<byte> json)
	{
		try
		{
			return JsonSerializer.Deserialize<ClipRequest>(json, Json) is { } clip && clip.Id != Guid.Empty && clip.Match != Guid.Empty
				&& clip.Start is >= 0 and <= MaxStart && (long)clip.End - clip.Start is >= MinMilliseconds and <= MaxMilliseconds
				&& clip.Camera.Length <= MaxCamera && Regex.IsMatch(clip.Camera, @"\A[a-z0-9:;,.\-]+\z")
				&& (clip.Label is null || (clip.Label.Length <= MaxLabel && Regex.IsMatch(clip.Label, @"\A[A-Za-z]+\z"))) ? clip : null;
		}
		catch (JsonException)
		{
			return null;
		}
	}
}

/// <param name="Replay">The version of the game's replays it can be watched with.</param>
public record Clip(Guid Id, Guid Match, int Start, int End, string Camera, string? Label, string Map, int Replay, DateTimeOffset CreatedAt)
{
	/// <summary>So that there's a limit to the replays kept for them.</summary>
	public const int MaxPerPlayer = 50;
}

/// <summary>A player's own, the latest first.</summary>
public record ClipList(IReadOnlyList<Clip> Clips);

/// <summary>Adds and deletes clips, one at a time, together with the replays kept for them.</summary>
public class ClipKeeper(IResultStore store, IReplayStore files, TimeProvider time, ILogger<ClipKeeper> log)
{
	readonly SemaphoreSlim changing = new(1, 1);

	public enum Outcome
	{
		Added,
		/// <summary>They didn't play in this match, or it has no replay any more.</summary>
		NoReplay,
		TooMany,
	}

	/// <summary>Whether they may watch this match's replay, and whether it's among those kept for clips. Null if they may not, or there's none.</summary>
	public static async Task<bool?> FindReplayAsync(IResultStore store, long account, Guid match, DateTimeOffset now, CancellationToken cancel)
	{
		if ((await store.GetHistoryAsync(account, cancel)).FirstOrDefault(past => past.Id == match) is { } own)
		{
			return own.HasReplay(now) ? own.KeptReplay : null;
		}
		// Too long ago for the list of their matches, but for a clip.
		return (await store.GetClipsAsync(account, cancel)).Any(clip => clip.Match == match) ? true : null;
	}

	public async Task<Outcome> AddAsync(long account, ClipRequest clip, CancellationToken cancel)
	{
		await changing.WaitAsync(cancel);
		try
		{
			var clips = await store.GetClipsAsync(account, cancel);
			if (clips.Any(known => known.Id == clip.Id))
			{
				return Outcome.Added; // Said before, and the answer got lost.
			}
			if (await FindReplayAsync(store, account, clip.Match, time.GetUtcNow(), cancel) is not { } isKept)
			{
				return Outcome.NoReplay;
			}
			if (clips.Count >= Clip.MaxPerPlayer)
			{
				return Outcome.TooMany;
			}
			if (!isKept && !await files.KeepAsync(clip.Match, cancel))
			{
				return Outcome.NoReplay;
			}
			await store.AddClipAsync(account, clip, cancel);
			return Outcome.Added;
		}
		finally
		{
			changing.Release();
		}
	}

	/// <summary>Does nothing if it isn't theirs.</summary>
	public async Task DeleteAsync(long account, Guid clip, CancellationToken cancel)
	{
		await changing.WaitAsync(cancel);
		try
		{
			if (await store.DeleteClipAsync(account, clip, cancel) is { } match)
			{
				try
				{
					await files.DeleteKeptAsync(match, CancellationToken.None);
				}
				catch (StoreUnavailableException error)
				{
					// The clip is gone, so nobody asks for this again.
					log.LogError(error.InnerException, "Couldn't delete kept/{Match}, which no clip needs any more", match);
				}
			}
		}
		finally
		{
			changing.Release();
		}
	}
}
