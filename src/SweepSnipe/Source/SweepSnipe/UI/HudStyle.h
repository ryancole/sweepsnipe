// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"

struct FSlateBrush;

/** The in-game HUD's colours and icons, and those of players' ranks. The icons are the SVG files in Content/SweepSnipe/UI. */
namespace SweepSnipe::HudStyle
{
	inline const FLinearColor Text(0.42f, 0.76f, 1.f, 1.f);
	/** The visor blue most of the HUD is drawn in. */
	inline const FLinearColor Main(0.16f, 0.52f, 1.f, 0.95f);
	inline const FLinearColor Shield(0.12f, 0.5f, 1.f, 0.8f);
	inline const FLinearColor Panel(0.04f, 0.2f, 0.42f, 0.4f);
	/** Behind text, icons and lines, so they show against a bright sky. */
	inline const FLinearColor Shadow(0.f, 0.01f, 0.03f, 0.6f);
	inline const FLinearColor Foe(1.f, 0.06f, 0.04f, 1.f);
	inline const FLinearColor Good(0.5f, 1.f, 0.6f, 1.f);
	/** Over everything outside the scope's window: dark, but not so dark that you can't see someone coming. */
	inline const FLinearColor ScopeSurround(0.f, 0.004f, 0.008f, 0.72f);
	/** The scope window's side margins, as if the glass were thicker there. */
	inline const FLinearColor ScopeGlass(0.5f, 0.75f, 0.72f, 0.16f);
	/** The scope's etched lines. */
	inline const FLinearColor ScopeEtching(0.f, 0.01f, 0.015f, 0.8f);

	/** Of a team, by number: red or blue, whichever side you're on. */
	inline FLinearColor TeamColor(int32 Team) { return Team == 0 ? FLinearColor(1.f, 0.06f, 0.04f, 1.f) : FLinearColor(0.12f, 0.5f, 1.f, 1.f); }
	/** The same behind text: a player's row on the score screen or in the lobby. Your own is lighter. */
	inline FLinearColor TeamRow(int32 Team, bool bMine)
	{
		return Team == 0 ? (bMine ? FLinearColor(0.75f, 0.1f, 0.08f, 0.9f) : FLinearColor(0.36f, 0.012f, 0.025f, 0.8f))
			: bMine ? FLinearColor(0.1f, 0.42f, 0.9f, 0.9f) : FLinearColor(0.01f, 0.08f, 0.45f, 0.8f);
	}

	/** None left. */
	inline const FLinearColor Empty(0.35f, 0.38f, 0.42f, 0.5f);

	/** Registers the style with Slate. The game module calls these as it starts and stops. */
	void Initialize();
	void Shutdown();

	/** Rifle, Launcher, Grenade, Cartridge, Rocket, Speaker, Arrow, Cog or Disc, white to tint; SelectedBox, a panel outlined in Main; or an FPlayerRank's Icon, in its own colours. */
	const FSlateBrush* Brush(FName Name);

	/** The menus' pictures, also in Content/SweepSnipe/UI: scripts/art/make_menu_art.ps1 makes them. Logo or FindMatch. */
	const FSlateBrush* Picture(FName Name);
	/** A map's, by its asset's name: Map<Name>.png. Null without one. */
	SWEEPSNIPE_API const FSlateBrush* MapPicture(const FSoftObjectPath& Map);

	/** Swings between A and B, for warnings. */
	FLinearColor Flash(double Time, const FLinearColor& A, const FLinearColor& B);
}
