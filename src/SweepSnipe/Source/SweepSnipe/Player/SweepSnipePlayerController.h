// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "SweepSnipePlayerController.generated.h"

class SLobby;
class SPauseMenu;
class USweepSnipeInput;

UCLASS()
class SWEEPSNIPE_API ASweepSnipePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ASweepSnipePlayerController();

	/** Input actions and mapping, built on first use. */
	USweepSnipeInput* GetInputConfig() const;

	/** The score screen's key is held. */
	bool AreScoresShown() const { return bScoresShown; }

	/** The view without a pawn. Between a dead pawn and its replacement, holds what the death camera last showed. */
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

	virtual void PlayerTick(float DeltaTime) override;

	/** In the lobby: whether this player wants the match to start. Does nothing outside it. */
	UFUNCTION(Server, Reliable)
	void Server_SetReady(bool bReady);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;

private:
	void ShowScores() { bScoresShown = true; }
	void HideScores() { bScoresShown = false; }
	void OpenMenu();
	void CloseMenu();
	/** Shows the lobby screen while the match state says that's where everyone is. */
	void UpdateLobby();
	void Leave();
	void Quit();
	/** The mouse and keyboard work a menu, or the game again. */
	void FocusMenu(const TSharedRef<SWidget>& Widget);
	void FocusGame();
	void RemoveWidget(const TSharedPtr<SWidget>& Widget) const;

	TSharedPtr<SPauseMenu> Menu;
	TSharedPtr<SLobby> Lobby;
	bool bScoresShown = false;

	UPROPERTY(Transient)
	mutable TObjectPtr<USweepSnipeInput> InputConfig;
};
