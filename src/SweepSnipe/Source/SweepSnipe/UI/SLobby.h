// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/SMatchMenu.h"

class ASweepSnipeGameState;
class ASweepSnipePlayerController;
class ASweepSnipePlayerState;

/** Before and after a match: who is here and who is ready, over the level. The match starts once both are. */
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
	TSharedRef<SWidget> MakePlayerRow(int32 Slot) const;
	const ASweepSnipeGameState* GetState() const;
	/** Null while that place is free. */
	const ASweepSnipePlayerState* GetPlayer(int32 Slot) const;
	const ASweepSnipePlayerState* GetMine() const;
	FText GetMatchText() const;
	/** What the match is waiting for. */
	FText GetStatus() const;

	TWeakObjectPtr<ASweepSnipePlayerController> PlayerController;
};
