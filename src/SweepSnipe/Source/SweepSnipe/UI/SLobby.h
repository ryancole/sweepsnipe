// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/SMatchMenu.h"

class ASweepSnipeGameState;
class ASweepSnipePlayerController;
class ASweepSnipePlayerState;

/**
 * Before and after a match: getting ready and ways to leave in a column like the main menu's, and at the right, level with
 * its title, who is here and the match's settings, for the host. It's all over a view of the map. The match starts once both are ready.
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

private:
	TSharedRef<SWidget> MakePlayers() const;
	/** Only the host sees them. */
	TSharedRef<SWidget> MakeSettings();
	/** What the match is waiting for, and how the last one ended. */
	TSharedRef<SWidget> MakeStatus() const;
	TSharedRef<SWidget> MakePlayerRow(int32 Slot) const;
	const ASweepSnipeGameState* GetState() const;
	/** Null while that place is free. */
	const ASweepSnipePlayerState* GetPlayer(int32 Slot) const;
	const ASweepSnipePlayerState* GetMine() const;
	bool IsHost() const;
	/** The map, the score to reach and the join code, if there is one. */
	FText GetMatchText() const;
	/** "Easy" and so on, or that there's none. */
	FText GetBotText() const;
	void ShowMaps();
	/** From no bot through each difficulty and round again. */
	void ChangeBot();
	/** What the match is waiting for. */
	FText GetStatus() const;

	TWeakObjectPtr<ASweepSnipePlayerController> PlayerController;
	/** Takes the focus when it comes over from the menu. */
	TWeakPtr<SWidget> MapSetting;
};
