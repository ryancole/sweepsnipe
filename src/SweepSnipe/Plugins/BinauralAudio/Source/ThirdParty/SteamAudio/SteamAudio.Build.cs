// Copyright Epic Games, Inc. All Rights Reserved.

using System.IO;
using UnrealBuildTool;

/** Valve's Steam Audio SDK 4.8.1, of which we use only the HRTF. https://github.com/ValveSoftware/steam-audio/releases */
public class SteamAudio : ModuleRules
{
	public SteamAudio(ReadOnlyTargetRules Target) : base(Target)
	{
		Type = ModuleType.External;

		PublicSystemIncludePaths.Add(Path.Combine(ModuleDirectory, "include"));
		PublicAdditionalLibraries.Add(Path.Combine(ModuleDirectory, "Win64", "phonon.lib"));
		PublicDelayLoadDLLs.Add("phonon.dll"); // FBinauralAudioModule loads it.
		RuntimeDependencies.Add(Path.Combine(ModuleDirectory, "Win64", "phonon.dll"));

		// Its licences ask to go wherever it goes.
		RuntimeDependencies.Add(Path.Combine(ModuleDirectory, "LICENSE.md"), StagedFileType.NonUFS);
		RuntimeDependencies.Add(Path.Combine(ModuleDirectory, "THIRDPARTY.md"), StagedFileType.NonUFS);
	}
}
