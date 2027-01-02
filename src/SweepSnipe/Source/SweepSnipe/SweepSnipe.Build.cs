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

		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "UMG", "MoviePlayer", "HTTP", "Json", "ApplicationCore", "RenderCore", "RHI", "AnimationCore", "OnlineSubsystem", "OnlineSubsystemUtils", "Renderer", "AudioMixer", "AudioExtensions", "MetasoundEngine", "Niagara", "PhysicsControl" });

		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			// For writing videos (Replay/VideoWriter). Loaded when used, as some editions of Windows don't have them.
			PublicSystemLibraries.AddRange(new string[] { "mfplat.lib", "mfreadwrite.lib", "mfuuid.lib" });
			PublicDelayLoadDLLs.AddRange(new string[] { "mfplat.dll", "mfreadwrite.dll" });
		}

		if (Target.bBuildEditor)
		{
			// For tests, which stand in for the match service with the first, and play a replay in the editor.
			PrivateDependencyModuleNames.AddRange(new string[] { "HTTPServer", "NetworkReplayStreaming", "UnrealEd" });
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
