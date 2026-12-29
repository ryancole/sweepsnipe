using System;
using Microsoft.EntityFrameworkCore.Migrations;

#nullable disable

namespace MatchService.Migrations;

/// <inheritdoc />
public partial class _20261229221426_Replays : Migration
{
    /// <inheritdoc />
    protected override void Up(MigrationBuilder migrationBuilder)
    {
        migrationBuilder.CreateTable(
            name: "Replays",
            columns: table => new
            {
                MatchId = table.Column<Guid>(type: "uniqueidentifier", nullable: false),
                Version = table.Column<int>(type: "int", nullable: false),
                Bytes = table.Column<int>(type: "int", nullable: false),
                StoredAt = table.Column<DateTime>(type: "datetime2(0)", precision: 0, nullable: false)
            },
            constraints: table =>
            {
                table.PrimaryKey("PK_Replays", x => x.MatchId);
                table.ForeignKey(
                    name: "FK_Replays_Matches_MatchId",
                    column: x => x.MatchId,
                    principalTable: "Matches",
                    principalColumn: "Id",
                    onDelete: ReferentialAction.Restrict);
            });
    }

    /// <inheritdoc />
    protected override void Down(MigrationBuilder migrationBuilder)
    {
        migrationBuilder.DropTable(
            name: "Replays");
    }
}
