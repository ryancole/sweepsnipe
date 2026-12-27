// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/SMatchMenu.h"

class ASweepSnipeGameState;
class ASweepSnipePlayerController;
class ASweepSnipePlayerState;

/**
 * Before and after a match: the match and what to do in a panel down the left, who is here and ready at the top right, over
 * the level. The match starts once both are ready.
 */
class SLobby : public SMatchMenu
{
public:
	SLATE_BEGIN_ARGS(SLobby) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ASweepSnipePlayerController>, PlayerController)
		SLATE_ARGUMENT(TWeakObjectPtr<USweepSnipeTravelSubsystem>, Travel)
		SLATE_EVENT(FSimpleDelegate, OnLeave)
		SLATE_EVENT(FSimpleDelegate, OnQuit)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

protected:
	virtual void AddMainRows() override;
	virtual TSharedRef<SMenuButton> MakeButton(const TAttribute<FText>& Label, const TAttribute<FText>& Detail, FSimpleDelegate OnClicked) const override;

private:
	TSharedRef<SWidget> MakePanel();
	TSharedRef<SWidget> MakePlayers() const;
	TSharedRef<SWidget> MakePlayerRow(int32 Slot) const;
	const ASweepSnipeGameState* GetState() const;
	/** Null while that place is free. */
	const ASweepSnipePlayerState* GetPlayer(int32 Slot) const;
	const ASweepSnipePlayerState* GetMine() const;
	/** "Easy" and so on, or that there's none. */
	FText GetBotText() const;
	void ShowMaps();
	/** From no bot through each difficulty and round again. */
	void ChangeBot();
	/** What the match is waiting for. */
	FText GetStatus() const;

	TWeakObjectPtr<ASweepSnipePlayerController> PlayerController;
};
