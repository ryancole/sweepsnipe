using Microsoft.EntityFrameworkCore.Migrations;

#nullable disable

namespace MatchService.Migrations;

/// <inheritdoc />
public partial class _20261231224506_Teams : Migration
{
    /// <inheritdoc />
    protected override void Up(MigrationBuilder migrationBuilder)
    {
        migrationBuilder.AddColumn<short>(
            name: "FriendlyKills",
            table: "MatchPlayers",
            type: "smallint",
            nullable: false,
            defaultValue: (short)0);

        migrationBuilder.AddColumn<byte>(
            name: "Team",
            table: "MatchPlayers",
            type: "tinyint",
            nullable: false,
            defaultValue: (byte)0);

        // Until now every match was a duel, whose players were in slots 0 and 1. EXEC, as a script with all migrations wouldn't compile before the column is there.
        migrationBuilder.Sql("EXEC('UPDATE dbo.MatchPlayers SET Team = Slot')");
    }

    /// <inheritdoc />
    protected override void Down(MigrationBuilder migrationBuilder)
    {
        migrationBuilder.DropColumn(
            name: "FriendlyKills",
            table: "MatchPlayers");

        migrationBuilder.DropColumn(
            name: "Team",
            table: "MatchPlayers");
    }
}
