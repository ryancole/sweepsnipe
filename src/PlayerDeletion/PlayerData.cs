using System.Data.Common;
using Azure.Storage.Blobs;
using Azure.Storage.Blobs.Models;
using MatchService;
using Microsoft.EntityFrameworkCore;

namespace PlayerDeletion;

/// <summary>What there is of a player, and what goes with it.</summary>
/// <param name="Matches">All they played. They stay for their opponents, without the player's account.</param>
/// <param name="LastMatch">UTC. Null if they have none.</param>
/// <param name="Files">In the storage: replays of those matches.</param>
/// <param name="Crashes">In the storage: reports of when their game crashed.</param>
public record PlayerSummary(int Matches, DateTime? LastMatch, int? Rating, int Replays, int OwnClips, int OthersClips, IReadOnlyList<string> Files, IReadOnlyList<string> Crashes)
{
	public bool IsEmpty => Matches == 0 && Rating is null && OwnClips == 0 && Crashes.Count == 0;
}

/// <summary>
/// Deletes a player's data: see etc/design/player-stats.md. The match service mustn't run meanwhile, as it remembers what it has read.
/// Their account is cleared last, once the files are gone: until then it says which matches those are of, so after failing
/// halfway it can be run again.
/// </summary>
/// <param name="database">Not opened here for longer than each step, so it can be anyone's who may change the tables.</param>
/// <param name="files">The container replays are in.</param>
/// <param name="crashes">The one crash reports are in.</param>
public class PlayerData(Func<DbConnection> database, BlobContainerClient files, BlobContainerClient crashes, long account, TimeProvider time)
{
	const int MaxAtOnce = 8;

	StatsDb Open() => new(new DbContextOptionsBuilder<StatsDb>().UseSqlServer(database(), contextOwnsConnection: true).Options);

	public async Task<PlayerSummary> FindAsync(CancellationToken cancel)
	{
		await using var db = Open();
		var matches = await db.MatchPlayers.Where(player => player.AccountId == account).Select(player => new { player.MatchId, player.Match.EndedAt }).ToListAsync(cancel);
		return new PlayerSummary(matches.Count,
			matches.Count > 0 ? matches.Max(match => match.EndedAt) : null,
			await db.Players.Where(player => player.AccountId == account).Select(player => (int?)player.Rating).SingleOrDefaultAsync(cancel),
			await TheirMatches(db).Join(db.Replays, match => match, replay => replay.MatchId, (match, replay) => match).CountAsync(cancel),
			await db.Clips.CountAsync(clip => clip.AccountId == account, cancel),
			await db.Clips.CountAsync(clip => clip.AccountId != account && TheirMatches(db).Contains(clip.MatchId), cancel),
			await FindFilesAsync([.. matches.Select(match => match.MatchId)], cancel),
			await FindCrashesAsync(cancel));
	}

	/// <returns>When it can be done, if it can't now: until then a server may still send the replay of their last match.</returns>
	public DateTime? WaitUntil(PlayerSummary found) =>
		found.LastMatch + Replays.UploadWindow + BlobReplayStore.LinkLife is { } safe && safe > time.GetUtcNow().UtcDateTime ? safe : null;

	/// <summary>Throws if anything fails or is left. Whatever it had done by then stays done.</summary>
	public async Task DeleteAsync(CancellationToken cancel)
	{
		List<Guid> matches;
		await using (var db = Open())
		{
			matches = await TheirMatches(db).ToListAsync(cancel);
			await using var transaction = await db.Database.BeginTransactionAsync(cancel);
			// Nobody is offered a replay whose file is gone.
			await db.Clips.Where(clip => clip.AccountId == account || TheirMatches(db).Contains(clip.MatchId)).ExecuteDeleteAsync(cancel);
			await db.Replays.Where(replay => TheirMatches(db).Contains(replay.MatchId)).ExecuteDeleteAsync(cancel);
			await transaction.CommitAsync(cancel);
		}

		await Parallel.ForEachAsync(await FindFilesAsync(matches, cancel), new ParallelOptions { MaxDegreeOfParallelism = MaxAtOnce, CancellationToken = cancel },
			async (file, stop) => await files.GetBlobClient(file).DeleteIfExistsAsync(DeleteSnapshotsOption.IncludeSnapshots, cancellationToken: stop));
		if (await FindFilesAsync(matches, cancel) is { Count: > 0 } left)
		{
			throw new InvalidOperationException($"{left.Count} files are still there, such as {left[0]}. The account isn't cleared yet: run this again.");
		}

		foreach (var crash in await FindCrashesAsync(cancel))
		{
			await crashes.GetBlobClient(crash).DeleteIfExistsAsync(DeleteSnapshotsOption.IncludeSnapshots, cancellationToken: cancel);
		}

		await using (var db = Open())
		{
			await using var transaction = await db.Database.BeginTransactionAsync(cancel);
			await db.Players.Where(player => player.AccountId == account).ExecuteDeleteAsync(cancel);
			await db.MatchPlayers.Where(player => player.AccountId == account).ExecuteUpdateAsync(player => player.SetProperty(p => p.AccountId, (long?)null), cancel);
			await transaction.CommitAsync(cancel);
		}
	}

	IQueryable<Guid> TheirMatches(StatsDb db) => db.MatchPlayers.Where(player => player.AccountId == account).Select(player => player.MatchId);

	async Task<IReadOnlyList<string>> FindCrashesAsync(CancellationToken cancel) =>
		[.. (await BlobCrashStore.ListAsync(crashes, account, cancel)).Select(crash => crash.Name)];

	/// <summary>Also those the database doesn't know of, as when a server sent one but never said so.</summary>
	async Task<IReadOnlyList<string>> FindFilesAsync(IReadOnlyCollection<Guid> matches, CancellationToken cancel)
	{
		if (matches.Count == 0)
		{
			return [];
		}
		var theirs = matches.SelectMany(match => new[] { BlobReplayStore.NameOf(match, false), BlobReplayStore.NameOf(match, true) }).ToHashSet();
		var found = new List<string>();
		await foreach (var file in files.GetBlobsAsync(cancellationToken: cancel))
		{
			if (theirs.Contains(file.Name))
			{
				found.Add(file.Name);
			}
		}
		return found;
	}
}
