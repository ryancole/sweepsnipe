// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/SweepSnipeCameraManager.h"
#include "Engine/World.h"
#include "Game/SweepSnipeGameState.h"
#include "Settings/SweepSnipeSettings.h"

void ASweepSnipeCameraManager::UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime)
{
	Super::UpdateViewTarget(OutVT, DeltaTime);

	const ASweepSnipeGameState* State = GetWorld()->GetGameState<ASweepSnipeGameState>();
	// Without a pawn there's nothing to see through yet, so the lobby's view stays until there is.
	const bool bInLobby = State && (State->IsInLobby() || (bShowingLobby && !PCOwner->GetPawn()));
	const FPlayableMap* Map = bInLobby ? USweepSnipeSettings::Get().FindMap(GetWorld()->GetOutermost()->GetName()) : nullptr;
	if (Map)
	{
		OutVT.POV.Location = Map->LobbyViewLocation;
		OutVT.POV.Rotation = Map->LobbyViewRotation;
		OutVT.POV.FOV = Map->LobbyViewFOV;
	}
	if (bShowingLobby != (Map != nullptr))
	{
		bShowingLobby = Map != nullptr;
		SetGameCameraCutThisFrame(); // Or the jump would smear.
	}
}
