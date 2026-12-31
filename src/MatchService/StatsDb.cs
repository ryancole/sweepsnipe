using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.Design;

namespace MatchService;

/// <summary>A match in the database.</summary>
public class StoredMatch
{
	/// <summary>Made by the match's server.</summary>
	public Guid Id { get; set; }
	/// <summary>UTC, when the service got the result.</summary>
	public DateTime EndedAt { get; set; }
	public required string Mode { get; set; }
	public required string Map { get; set; }
	/// <summary>In play.</summary>
	public int Seconds { get; set; }
	public byte KillsToWin { get; set; }
	public EndedBy EndedBy { get; set; }
	public List<StoredPlayer> Players { get; set; } = [];
	/// <summary>Null if none came.</summary>
	public StoredReplay? Replay { get; set; }
}

/// <summary>That a match's replay is in the storage (IReplayStore), or was: see Replays.Kept.</summary>
public class StoredReplay
{
	public Guid MatchId { get; set; }
	/// <summary>Of the game's replays: a game only plays its own.</summary>
	public int Version { get; set; }
	public int Bytes { get; set; }
	/// <summary>UTC.</summary>
	public DateTime StoredAt { get; set; }
	/// <summary>It has clips, so its file is kept until they're deleted.</summary>
	public bool Kept { get; set; }
}

/// <summary>See ClipRequest.</summary>
public class StoredClip
{
	public Guid Id { get; set; }
	public Guid MatchId { get; set; }
	public StoredMatch Match { get; set; } = null!;
	/// <summary>The Steam ID of whoever made it.</summary>
	public long AccountId { get; set; }
	public int StartMs { get; set; }
	public int EndMs { get; set; }
	public required string Camera { get; set; }
	public string? Label { get; set; }
	/// <summary>UTC.</summary>
	public DateTime CreatedAt { get; set; }
}

/// <summary>What a player did in one.</summary>
public class StoredPlayer
{
	public Guid MatchId { get; set; }
	public StoredMatch Match { get; set; } = null!;
	public byte Slot { get; set; }
	/// <summary>0 or 1. In a duel, the slot.</summary>
	public byte Team { get; set; }
	/// <summary>Their Steam ID. Null once a player's data is deleted.</summary>
	public long? AccountId { get; set; }
	public bool Won { get; set; }
	public short Kills { get; set; }
	/// <summary>Teammates they killed, which are not among the kills. A team's points are its kills less these.</summary>
	public short FriendlyKills { get; set; }
	public short Deaths { get; set; }
	public short RifleKills { get; set; }
	public short HeadshotKills { get; set; }
	public short GrenadeKills { get; set; }
	public short RocketKills { get; set; }
	public short MeleeKills { get; set; }
	public int ShotsFired { get; set; }
	public int ShotsHit { get; set; }
	/// <summary>What the match did to their rating, for the record: the rating itself is in RatedPlayer. Null if it wasn't rated: only matchmade ones are, and only so many between the same two players (Rating.Share).</summary>
	public short? RatingChange { get; set; }
}

/// <summary>How good a player is now: see Rating. Whoever hasn't played a rated match has none, and is at Rating.Start.</summary>
public class RatedPlayer
{
	/// <summary>Their Steam ID.</summary>
	public long AccountId { get; set; }
	public int Rating { get; set; }
	/// <summary>How many rated matches made it, without those that didn't count (Rating.Share).</summary>
	public int RatedMatches { get; set; }
}

/// <summary>Where on Earth is played, as a running average for each area: see PlayRegions. It has nothing about who plays.</summary>
public class PlayRegion
{
	/// <summary>PlayRegions.Of.</summary>
	public int Id { get; set; }
	/// <summary>The average, in degrees.</summary>
	public double Latitude { get; set; }
	public double Longitude { get; set; }
	/// <summary>How many it's of: each player of each match counts.</summary>
	public long Players { get; set; }
}

/// <summary>
/// The stats database: see etc/design/player-stats.md. After changing anything here, make a migration for it from the
/// repository's root: dotnet ef migrations add &lt;Name&gt; --project src/MatchService. The service never applies them
/// itself, as it may only do with rows what it must.
/// </summary>
public class StatsDb(DbContextOptions<StatsDb> options) : DbContext(options)
{
	public DbSet<StoredMatch> Matches => Set<StoredMatch>();
	public DbSet<StoredPlayer> MatchPlayers => Set<StoredPlayer>();
	public DbSet<RatedPlayer> Players => Set<RatedPlayer>();
	public DbSet<StoredReplay> Replays => Set<StoredReplay>();
	public DbSet<StoredClip> Clips => Set<StoredClip>();
	public DbSet<PlayRegion> PlayRegions => Set<PlayRegion>();

	protected override void OnModelCreating(ModelBuilder model)
	{
		model.Entity<StoredMatch>(match =>
		{
			// The rows are in the order they come in, which random IDs aren't.
			match.HasKey(m => m.Id).IsClustered(false);
			match.HasIndex(m => m.EndedAt).IsClustered();
			match.Property(m => m.Id).ValueGeneratedNever();
			match.Property(m => m.EndedAt).HasPrecision(0);
			match.Property(m => m.Mode).HasMaxLength(32).IsUnicode(false);
			match.Property(m => m.Map).HasMaxLength(64).IsUnicode(false);
			match.Property(m => m.EndedBy).HasConversion<string>().HasMaxLength(16).IsUnicode(false);
		});
		model.Entity<StoredPlayer>(player =>
		{
			player.HasKey(p => new { p.MatchId, p.Slot });
			player.HasOne(p => p.Match).WithMany(m => m.Players).HasForeignKey(p => p.MatchId).OnDelete(DeleteBehavior.Restrict);
			player.HasIndex(p => p.AccountId);
		});
		model.Entity<RatedPlayer>(player =>
		{
			player.HasKey(p => p.AccountId);
			player.Property(p => p.AccountId).ValueGeneratedNever();
		});
		model.Entity<StoredReplay>(replay =>
		{
			replay.HasKey(r => r.MatchId);
			replay.HasOne<StoredMatch>().WithOne(m => m.Replay).HasForeignKey<StoredReplay>(r => r.MatchId).OnDelete(DeleteBehavior.Restrict);
			replay.Property(r => r.StoredAt).HasPrecision(0);
		});
		model.Entity<StoredClip>(clip =>
		{
			clip.HasKey(c => c.Id);
			clip.Property(c => c.Id).ValueGeneratedNever();
			clip.HasOne(c => c.Match).WithMany().HasForeignKey(c => c.MatchId).OnDelete(DeleteBehavior.Restrict);
			clip.HasIndex(c => c.AccountId);
			clip.Property(c => c.Camera).HasMaxLength(ClipRequest.MaxCamera).IsUnicode(false);
			clip.Property(c => c.Label).HasMaxLength(ClipRequest.MaxLabel).IsUnicode(false);
			clip.Property(c => c.CreatedAt).HasPrecision(0);
		});
		model.Entity<PlayRegion>().Property(region => region.Id).ValueGeneratedNever();
	}
}

/// <summary>For "dotnet ef" only. It's told which database to change with --connection.</summary>
public class StatsDbFactory : IDesignTimeDbContextFactory<StatsDb>
{
	public StatsDb CreateDbContext(string[] args) => new(new DbContextOptionsBuilder<StatsDb>().UseSqlServer("Server=localhost;Database=SweepSnipe").Options);
}
