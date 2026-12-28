using Microsoft.EntityFrameworkCore.Migrations;

#nullable disable

namespace MatchService.Migrations;

/// <inheritdoc />
public partial class _20261228064846_Ratings : Migration
{
    /// <inheritdoc />
    protected override void Up(MigrationBuilder migrationBuilder)
    {
        migrationBuilder.AddColumn<short>(
            name: "RatingChange",
            table: "MatchPlayers",
            type: "smallint",
            nullable: true);
    }

    /// <inheritdoc />
    protected override void Down(MigrationBuilder migrationBuilder)
    {
        migrationBuilder.DropColumn(
            name: "RatingChange",
            table: "MatchPlayers");
    }
}
