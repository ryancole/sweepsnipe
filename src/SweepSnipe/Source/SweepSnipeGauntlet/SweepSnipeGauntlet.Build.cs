// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

/** What plays the packaged game by itself, for scripts/test-package.ps1. Only in the game, and never in Shipping builds: see SweepSnipe.uproject. */
public class SweepSnipeGauntlet : ModuleRules
{
	public SweepSnipeGauntlet(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "Gauntlet", "SweepSnipe" });
	}
}
