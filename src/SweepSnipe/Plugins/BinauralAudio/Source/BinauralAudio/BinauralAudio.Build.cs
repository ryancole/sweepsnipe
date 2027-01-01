// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class BinauralAudio : ModuleRules
{
	public BinauralAudio(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "AudioExtensions", "SteamAudio" });
	}
}
