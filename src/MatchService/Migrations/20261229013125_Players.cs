using Microsoft.EntityFrameworkCore.Migrations;

#nullable disable

namespace MatchService.Migrations;

/// <inheritdoc />
public partial class _20261229013125_Players : Migration
{
    /// <inheritdoc />
    protected override void Up(MigrationBuilder migrationBuilder)
    {
        migrationBuilder.CreateTable(
            name: "Players",
            columns: table => new
            {
                AccountId = table.Column<long>(type: "bigint", nullable: false),
                Rating = table.Column<int>(type: "int", nullable: false),
                RatedMatches = table.Column<int>(type: "int", nullable: false)
            },
            constraints: table =>
            {
                table.PrimaryKey("PK_Players", x => x.AccountId);
            });

        // Until now a rating was 1200 and the sum of its changes.
        migrationBuilder.Sql("""
            INSERT INTO dbo.Players (AccountId, Rating, RatedMatches)
            SELECT AccountId, 1200 + SUM(RatingChange), COUNT(*)
            FROM dbo.MatchPlayers
            WHERE AccountId IS NOT NULL AND RatingChange IS NOT NULL
            GROUP BY AccountId;
            """);
    }

    /// <inheritdoc />
    protected override void Down(MigrationBuilder migrationBuilder)
    {
        migrationBuilder.DropTable(
            name: "Players");
    }
}
