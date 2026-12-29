// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

/** Running a match: rules, scoring, spawning and bots. Only in the dedicated server and the editor, never in the game. */
public class SweepSnipeMatch : ModuleRules
{
	public SweepSnipeMatch(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "CoreOnline", "Engine", "DeveloperSettings", "AIModule", "NavigationSystem", "HTTP", "SweepSnipe" });

		PrivateDependencyModuleNames.AddRange(new string[] { "NetCore", "PhysicsCore", "Json", "LocalFileNetworkReplayStreaming" });

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("HTTPServer"); // Tests stand in for the match service with it.
		}
	}
}
