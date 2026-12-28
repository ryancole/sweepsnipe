-- The stats: see etc/design/player-stats.md. Scripts here run in order and may run again, so each leaves alone what's
-- already there. No GO: the tests send each as one batch.

IF OBJECT_ID(N'dbo.Matches') IS NULL
BEGIN
	CREATE TABLE dbo.Matches (
		Id          uniqueidentifier NOT NULL CONSTRAINT PK_Matches PRIMARY KEY NONCLUSTERED, -- Made by the match's server.
		EndedAt     datetime2(0)     NOT NULL, -- UTC, when the service got the result.
		Mode        varchar(32)      NOT NULL, -- 'Duel'
		Map         varchar(64)      NOT NULL,
		Seconds     int              NOT NULL, -- In play.
		KillsToWin  tinyint          NOT NULL,
		EndedBy     varchar(16)      NOT NULL, -- 'Score' or 'Leaving'
		INDEX IX_Matches_EndedAt CLUSTERED (EndedAt)
	);
END;

IF OBJECT_ID(N'dbo.MatchPlayers') IS NULL
BEGIN
	CREATE TABLE dbo.MatchPlayers (
		MatchId       uniqueidentifier NOT NULL CONSTRAINT FK_MatchPlayers_Matches REFERENCES dbo.Matches (Id),
		Slot          tinyint          NOT NULL,
		AccountId     bigint           NULL, -- The Steam ID. None once a player's data is deleted.
		Won           bit              NOT NULL,
		Kills         smallint         NOT NULL,
		Deaths        smallint         NOT NULL,
		RifleKills    smallint         NOT NULL,
		HeadshotKills smallint         NOT NULL,
		GrenadeKills  smallint         NOT NULL,
		RocketKills   smallint         NOT NULL,
		MeleeKills    smallint         NOT NULL,
		ShotsFired    int              NOT NULL,
		ShotsHit      int              NOT NULL,
		CONSTRAINT PK_MatchPlayers PRIMARY KEY (MatchId, Slot),
		INDEX IX_MatchPlayers_AccountId (AccountId) WHERE AccountId IS NOT NULL
	);
END;
