// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/SMatchMenu.h"

class ASweepSnipeGameState;
class ASweepSnipePlayerController;
class ASweepSnipePlayerState;
class SRatingChange;

/**
 * Before and after a match: getting ready and ways to leave in a column like the main menu's, and at the right, level with
 * its title, who is here and the match's settings, for the host. What it's waiting for is at the bottom. It's all over a view of the map. The match starts once both are ready.
 *
 * It stays up while the map changes, hiding the level until the new one is there. The player gets a new controller on the way.
 */
class SLobby : public SMatchMenu
{
public:
	SLATE_BEGIN_ARGS(SLobby) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ASweepSnipePlayerController>, PlayerController)
		SLATE_ARGUMENT(TWeakObjectPtr<USweepSnipeTravelSubsystem>, Travel)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetPlayerController(ASweepSnipePlayerController* InPlayerController) { PlayerController = InPlayerController; }

protected:
	virtual void AddMainRows() override;

private:
	TSharedRef<SWidget> MakePlayers() const;
	/** Only the host sees them. */
	TSharedRef<SWidget> MakeSettings();
	TSharedRef<SWidget> MakePlayerRow(int32 Slot) const;
	/** Whether they're this player, the host or a bot. Empty for none of these. */
	FText GetPlayerTag(int32 Slot) const;
	/** Not set for a free place either. This player's own counts along with the animation. */
	TOptional<int32> GetRating(int32 Slot) const;
	/** What the last match did to it. 0 for a free place, and until the animation has told this player. */
	int32 GetRatingChange(int32 Slot) const;
	/** Null while the map changes. */
	const ASweepSnipeGameState* GetState() const;
	/** Until the new map is loaded and the match state and this player have arrived in it. */
	bool IsChangingMap() const;
	/** The one the match is on, or on its way to. */
	FString GetMap() const;
	/** Opaque while the map changes, then fades out. */
	FSlateColor GetCover();
	/** Null while that place is free. */
	const ASweepSnipePlayerState* GetPlayer(int32 Slot) const;
	const ASweepSnipePlayerState* GetMine() const;
	bool IsHost() const;
	/** The map, the score to reach and the join code, if there is one. */
	FText GetMatchText() const;
	/** "Easy" and so on, or that there's none. */
	FText GetBotText() const;
	/** The host picked it from the list. */
	void ChangeMap(const FString& Map);
	/** From no bot through each difficulty and round again. */
	void ChangeBot();
	/** How the last match ended. Empty when there was none. */
	FText GetLastResult() const;
	/** What the match is waiting for. */
	FText GetStatus() const;

	TWeakObjectPtr<ASweepSnipePlayerController> PlayerController;
	/** When the map was last seen changing. */
	double ChangingTime = 0.0;
	/** What to go by while the player state is being replaced. */
	mutable bool bWasHost = false;
	/** Takes the focus when it comes over from the menu. */
	TWeakPtr<SWidget> FirstMap;
	/** What the last match did to this player's rating and rank, in the middle of the screen. */
	TSharedPtr<SRatingChange> RatingChange;
};
