// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

using UnrealBuildTool;

public class SweepSnipe : ModuleRules
{
	public SweepSnipe(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "DeveloperSettings", "NetCore", "PhysicsCore", "AIModule" });

		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "UMG", "MoviePlayer", "HTTP", "Json", "ApplicationCore", "RenderCore", "RHI", "AnimationCore", "OnlineSubsystem", "OnlineSubsystemUtils" });

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("HTTPServer"); // Tests stand in for the match service with it.
		}

		// The platforms the engine's Steam plugins support. It's for invites and for proving who starts a match, which a
		// dedicated server has nothing to do with.
		bool bSteam = Target.Type != TargetType.Server
			&& ((Target.Platform == UnrealTargetPlatform.Win64 && Target.Architecture != UnrealArch.Arm64)
				|| Target.Platform == UnrealTargetPlatform.Linux || Target.Platform == UnrealTargetPlatform.Mac);
		PrivateDefinitions.Add("WITH_SWEEPSNIPE_STEAM=" + (bSteam ? "1" : "0"));
		if (bSteam)
		{
			AddEngineThirdPartyPrivateStaticDependencies(Target, "Steamworks");
		}
	}
}
