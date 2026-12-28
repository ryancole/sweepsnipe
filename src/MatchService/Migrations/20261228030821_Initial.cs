using System;
using Microsoft.EntityFrameworkCore.Migrations;

#nullable disable

namespace MatchService.Migrations;

/// <inheritdoc />
public partial class _20261228030821_Initial : Migration
{
    /// <inheritdoc />
    protected override void Up(MigrationBuilder migrationBuilder)
    {
        migrationBuilder.CreateTable(
            name: "Matches",
            columns: table => new
            {
                Id = table.Column<Guid>(type: "uniqueidentifier", nullable: false),
                EndedAt = table.Column<DateTime>(type: "datetime2(0)", precision: 0, nullable: false),
                Mode = table.Column<string>(type: "varchar(32)", unicode: false, maxLength: 32, nullable: false),
                Map = table.Column<string>(type: "varchar(64)", unicode: false, maxLength: 64, nullable: false),
                Seconds = table.Column<int>(type: "int", nullable: false),
                KillsToWin = table.Column<byte>(type: "tinyint", nullable: false),
                EndedBy = table.Column<string>(type: "varchar(16)", unicode: false, maxLength: 16, nullable: false)
            },
            constraints: table =>
            {
                table.PrimaryKey("PK_Matches", x => x.Id)
                    .Annotation("SqlServer:Clustered", false);
            });

        migrationBuilder.CreateTable(
            name: "MatchPlayers",
            columns: table => new
            {
                MatchId = table.Column<Guid>(type: "uniqueidentifier", nullable: false),
                Slot = table.Column<byte>(type: "tinyint", nullable: false),
                AccountId = table.Column<long>(type: "bigint", nullable: true),
                Won = table.Column<bool>(type: "bit", nullable: false),
                Kills = table.Column<short>(type: "smallint", nullable: false),
                Deaths = table.Column<short>(type: "smallint", nullable: false),
                RifleKills = table.Column<short>(type: "smallint", nullable: false),
                HeadshotKills = table.Column<short>(type: "smallint", nullable: false),
                GrenadeKills = table.Column<short>(type: "smallint", nullable: false),
                RocketKills = table.Column<short>(type: "smallint", nullable: false),
                MeleeKills = table.Column<short>(type: "smallint", nullable: false),
                ShotsFired = table.Column<int>(type: "int", nullable: false),
                ShotsHit = table.Column<int>(type: "int", nullable: false)
            },
            constraints: table =>
            {
                table.PrimaryKey("PK_MatchPlayers", x => new { x.MatchId, x.Slot });
                table.ForeignKey(
                    name: "FK_MatchPlayers_Matches_MatchId",
                    column: x => x.MatchId,
                    principalTable: "Matches",
                    principalColumn: "Id",
                    onDelete: ReferentialAction.Restrict);
            });

        migrationBuilder.CreateIndex(
            name: "IX_Matches_EndedAt",
            table: "Matches",
            column: "EndedAt")
            .Annotation("SqlServer:Clustered", true);

        migrationBuilder.CreateIndex(
            name: "IX_MatchPlayers_AccountId",
            table: "MatchPlayers",
            column: "AccountId");
    }

    /// <inheritdoc />
    protected override void Down(MigrationBuilder migrationBuilder)
    {
        migrationBuilder.DropTable(
            name: "MatchPlayers");

        migrationBuilder.DropTable(
            name: "Matches");
    }
}
