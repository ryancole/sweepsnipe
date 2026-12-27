// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

using UnrealBuildTool;

public class SweepSnipe : ModuleRules
{
	public SweepSnipe(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "DeveloperSettings", "NetCore", "PhysicsCore", "AIModule", "NavigationSystem" });

		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "UMG", "MoviePlayer", "Sockets", "ApplicationCore", "RenderCore", "RHI", "AnimationCore" });

		// The platforms the engine's Steam plugins support. Players reach a dedicated server by address, so it has no Steam.
		bool bSteam = Target.Type != TargetType.Server
			&& ((Target.Platform == UnrealTargetPlatform.Win64 && Target.Architecture != UnrealArch.Arm64)
				|| Target.Platform == UnrealTargetPlatform.Linux || Target.Platform == UnrealTargetPlatform.Mac);
		PrivateDefinitions.Add("WITH_SWEEPSNIPE_STEAM=" + (bSteam ? "1" : "0"));
		if (bSteam)
		{
			PrivateDependencyModuleNames.Add("OnlineSubsystem");
			AddEngineThirdPartyPrivateStaticDependencies(Target, "Steamworks");
		}
	}
}
