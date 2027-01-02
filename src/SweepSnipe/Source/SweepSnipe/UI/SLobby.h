// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/DuelPhase.h"
#include "UI/SMatchMenu.h"

class ASweepSnipeGameState;
class ASweepSnipePlayerController;
class ASweepSnipePlayerState;
class SRatingChange;

/**
 * Before and after a match: getting ready and what there is to open in a column like the main menu's, and at the right the two
 * teams, one above the other, each with a way to join it. Just left of them is what's open: for the host the match options,
 * which are the map, bots and the score, unless they open their settings or invite someone. What it's waiting for is at the
 * bottom. It's all over a view of the map. The match starts once everyone is ready.
 * A matchmade match has only the two players, and nothing to pick.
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
	/** One of a team's rows, from 0. */
	struct FPlace
	{
		int32 Team = 0;
		int32 Row = 0;
	};

	/** A team's players, and under them the way to join it. */
	TSharedRef<SWidget> MakeTeam(int32 Team);
	/** Every map. Only the host sees them. */
	TSharedRef<SWidget> MakeMaps();
	/** Kills to win, how many bots each team has and how good they are. Only the host sees them. */
	TSharedRef<SWidget> MakeRules();
	TSharedRef<SMenuButton> MakeBotRow(int32 Team);
	TSharedRef<SWidget> MakePlayerRow(FPlace Place) const;
	/** Whether they're this player, the host or a bot. Empty for none of these. */
	FText GetPlayerTag(FPlace Place) const;
	/** Not set for a free place either. This player's own counts along with the animation. */
	TOptional<int32> GetRating(FPlace Place) const;
	/** What the last match did to it. 0 for a free place, and until the animation has told this player. */
	int32 GetRatingChange(FPlace Place) const;
	/** Null while the map changes. */
	const ASweepSnipeGameState* GetState() const;
	/** Until the new map is loaded and the match state and this player have arrived in it. */
	bool IsChangingMap() const;
	/** The one the match is on, or on its way to. */
	FString GetMap() const;
	/** Opaque while the map changes, then fades out. */
	FSlateColor GetCover();
	/** Null while that place is free. */
	const ASweepSnipePlayerState* GetPlayer(FPlace Place) const;
	/** By slot. */
	TArray<const ASweepSnipePlayerState*> GetTeam(int32 Team) const;
	const ASweepSnipePlayerState* GetMine() const;
	bool IsMatchmade() const;
	/** This player isn't on the team, and it has room beside its humans. */
	bool CanJoin(int32 Team) const;
	int32 CountHumans(int32 Team) const;
	/** How many bots the host has given a team, as far as there's room. */
	int32 GetBots(int32 Team) const;
	/** What to focus among the teams, or null if there's nothing to press: only the one this player isn't on can be joined. */
	TSharedPtr<SWidget> GetTeamFocus() const;
	/** The same for the column beside them. */
	TSharedPtr<SWidget> GetOptionFocus() const;
	/** The row at the left that what's in that column belongs to. */
	TSharedPtr<SWidget> GetOptionRowFocus() const;
	bool IsHost() const;
	/** The map, the score to reach and the join code, if there is one. */
	FText GetMatchText() const;
	/** The host picked it from the list. */
	void ChangeMap(const FString& Map);
	/** How the last match ended. Empty when there was none. */
	FText GetLastResult() const;
	/** What the match is waiting for. */
	FText GetStatus() const;

	TWeakObjectPtr<ASweepSnipePlayerController> PlayerController;
	/** When the map was last seen changing. */
	double ChangingTime = 0.0;
	/** What to go by while the player state is being replaced. */
	mutable bool bWasHost = false;
	/** What takes the focus when it comes over from another column. */
	TWeakPtr<SWidget> JoinRows[SweepSnipe::NumTeams];
	TWeakPtr<SWidget> FirstMap;
	TWeakPtr<SWidget> OptionsRow;
	/** What the last match did to this player's rating and rank, in the middle of the screen. */
	TSharedPtr<SRatingChange> RatingChange;
};
