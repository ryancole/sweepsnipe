using Microsoft.EntityFrameworkCore.Migrations;

#nullable disable

namespace MatchService.Migrations;

/// <inheritdoc />
public partial class _20261230054431_PlayRegions : Migration
{
    /// <inheritdoc />
    protected override void Up(MigrationBuilder migrationBuilder)
    {
        migrationBuilder.CreateTable(
            name: "PlayRegions",
            columns: table => new
            {
                Id = table.Column<int>(type: "int", nullable: false),
                Latitude = table.Column<double>(type: "float", nullable: false),
                Longitude = table.Column<double>(type: "float", nullable: false),
                Players = table.Column<long>(type: "bigint", nullable: false)
            },
            constraints: table =>
            {
                table.PrimaryKey("PK_PlayRegions", x => x.Id);
            });
    }

    /// <inheritdoc />
    protected override void Down(MigrationBuilder migrationBuilder)
    {
        migrationBuilder.DropTable(
            name: "PlayRegions");
    }
}
