// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/DuelPhase.h"
#include "Settings/SweepSnipeSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "MatchMusicSubsystem.generated.h"

class UAudioComponent;
class USoundBase;

namespace SweepSnipe
{
	enum class EMatchCue : uint8
	{
		None,
		Countdown,
		MatchPoint,
		Victory,
		Defeat,
	};

	/** What a player knows about their match right now. */
	struct FMatchMoment
	{
		EDuelPhase Phase = EDuelPhase::Lobby;
		/** Seconds left in the countdown. */
		float TimeLeft = 0.f;
		int32 KillsToWin = 0;
		/** Of whoever has the most. */
		int32 MostKills = 0;
		int32 Winner = INDEX_NONE;
		int32 MyTeam = INDEX_NONE;
	};

	/** Which cue it's time for. Each comes once in a match. */
	class SWEEPSNIPE_API FMatchCues
	{
	public:
		/** Call it often, with how long before play the countdown's cue starts. */
		EMatchCue Update(const FMatchMoment& Now, float LeadSeconds);
		/** The match goes on from another moment, as in a replay. What had its cue by then gets none, but for a countdown, which can be joined. */
		void Jump();

	private:
		EMatchCue Next(const FMatchMoment& Now, float LeadSeconds);

		EDuelPhase Phase = EDuelPhase::Lobby;
		/** The phase's cue has come, or its time has passed. */
		bool bDone = false;
		/** Hasn't looked at the match since a jump. */
		bool bJumped = false;
	};
}

/**
 * Plays a short piece of music at the countdown, at match point and at the result, on each client for itself. They're
 * moments that everyone knows about, so it gives nothing away. As the first two fade, the announcer says the game mode and
 * that it's match point. Not created on a dedicated server.
 */
UCLASS()
class SWEEPSNIPE_API UMatchMusicSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** A replay goes to another moment: no music from this one, nor any whose moment had passed by then. */
	void HandleJump();

private:
	/** The game's volume for it times the player's. */
	static float GetVolume();
	/** SkipSeconds: how much of its start to leave out. */
	void Play(SweepSnipe::EMatchCue Cue, float SkipSeconds);
	void Stop();

	/** Loaded with the level, so none has to be while playing. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> Sounds;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Music;

	SweepSnipe::FMatchCues Cues;
	/** For the log. */
	SweepSnipe::EDuelPhase LastPhase = SweepSnipe::EDuelPhase::Lobby;
	/** What the announcer says next, and in how many seconds. */
	TOptional<EAnnouncement> Line;
	float LineSeconds = 0.f;
	/** What it was last set to. */
	float Volume = 0.f;
};
