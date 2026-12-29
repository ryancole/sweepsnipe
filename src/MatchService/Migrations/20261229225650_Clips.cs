using System;
using Microsoft.EntityFrameworkCore.Migrations;

#nullable disable

namespace MatchService.Migrations;

/// <inheritdoc />
public partial class _20261229225650_Clips : Migration
{
    /// <inheritdoc />
    protected override void Up(MigrationBuilder migrationBuilder)
    {
        migrationBuilder.AddColumn<bool>(
            name: "Kept",
            table: "Replays",
            type: "bit",
            nullable: false,
            defaultValue: false);

        migrationBuilder.CreateTable(
            name: "Clips",
            columns: table => new
            {
                Id = table.Column<Guid>(type: "uniqueidentifier", nullable: false),
                MatchId = table.Column<Guid>(type: "uniqueidentifier", nullable: false),
                AccountId = table.Column<long>(type: "bigint", nullable: false),
                StartMs = table.Column<int>(type: "int", nullable: false),
                EndMs = table.Column<int>(type: "int", nullable: false),
                Camera = table.Column<string>(type: "varchar(3000)", unicode: false, maxLength: 3000, nullable: false),
                Label = table.Column<string>(type: "varchar(16)", unicode: false, maxLength: 16, nullable: true),
                CreatedAt = table.Column<DateTime>(type: "datetime2(0)", precision: 0, nullable: false)
            },
            constraints: table =>
            {
                table.PrimaryKey("PK_Clips", x => x.Id);
                table.ForeignKey(
                    name: "FK_Clips_Matches_MatchId",
                    column: x => x.MatchId,
                    principalTable: "Matches",
                    principalColumn: "Id",
                    onDelete: ReferentialAction.Restrict);
            });

        migrationBuilder.CreateIndex(
            name: "IX_Clips_AccountId",
            table: "Clips",
            column: "AccountId");

        migrationBuilder.CreateIndex(
            name: "IX_Clips_MatchId",
            table: "Clips",
            column: "MatchId");
    }

    /// <inheritdoc />
    protected override void Down(MigrationBuilder migrationBuilder)
    {
        migrationBuilder.DropTable(
            name: "Clips");

        migrationBuilder.DropColumn(
            name: "Kept",
            table: "Replays");
    }
}
