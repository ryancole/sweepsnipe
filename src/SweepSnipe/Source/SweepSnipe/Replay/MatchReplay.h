// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "Settings/SweepSnipeSettings.h"
#include "MatchReplay.generated.h"

enum class EWeaponKind : uint8;

/** What only replays record of a match, and the plain logic for playing it back. See etc/design/replays.md. */

/** Where a player looked from, and where to, on one tick of the server. */
USTRUCT()
struct FRecordedView
{
	GENERATED_BODY()

	/** Seconds into the replay. */
	UPROPERTY()
	float Time = -1.f;

	UPROPERTY()
	FVector_NetQuantize10 Eye;

	/** Compressed as the engine does a rotation's axes. */
	UPROPERTY()
	uint16 Yaw = 0;

	UPROPERTY()
	uint16 Pitch = 0;

	FRotator GetAim() const { return FRotator(FRotator::DecompressAxisFromShort(Pitch), FRotator::DecompressAxisFromShort(Yaw), 0.0); }
};

/** A damage section of someone a shot could have hit. */
USTRUCT()
struct FRecordedSection
{
	GENERATED_BODY()

	UPROPERTY()
	FVector_NetQuantize10 A;

	UPROPERTY()
	FVector_NetQuantize10 B;

	UPROPERTY()
	float Radius = 0.f;

	/** The one the shot reached. */
	UPROPERTY()
	bool bHit = false;
};

/** A rifle shot as the server judged it. */
USTRUCT()
struct FRecordedShot
{
	GENERATED_BODY()

	/** Seconds into the replay. */
	UPROPERTY()
	float Time = -1.f;

	/** The aim of the tick before the shot and of its own, spread included: it swept what's between them. */
	UPROPERTY()
	FVector_NetQuantize10 PrevOrigin;

	UPROPERTY()
	FVector_NetQuantizeNormal PrevDirection;

	UPROPERTY()
	FVector_NetQuantize10 CurOrigin;

	UPROPERTY()
	FVector_NetQuantizeNormal CurDirection;

	/** The bullet's, in the shot's own tick. */
	UPROPERTY()
	TArray<FVector_NetQuantize10> Path;

	/** How long ago the shooter saw the targets like this. */
	UPROPERTY()
	float RewindSeconds = 0.f;

	/** Everyone else, where the shooter saw them. */
	UPROPERTY()
	TArray<FRecordedSection> Sections;

	UPROPERTY()
	bool bHit = false;

	UPROPERTY()
	bool bHeadshot = false;

	UPROPERTY()
	bool bKilled = false;
};

namespace SweepSnipe::Replay
{
	/**
	 * Raise it when replays recorded before would be wrong: when they don't open any more, or a map has changed under them. Players
	 * then lose theirs, so not otherwise. The game only opens those with its own.
	 */
	inline constexpr int32 Version = 1;

	/** A kill, as an event in the replay. */
	struct SWEEPSNIPE_API FKill
	{
		/** The engine's name for this kind of event. */
		static const FString EventGroup;

		/** Seconds into the replay. The event has it, not its text. */
		float Time = 0.f;
		/** Slots. The killer is INDEX_NONE if it was the victim's own doing. */
		int32 Killer = INDEX_NONE;
		int32 Victim = INDEX_NONE;
		EWeaponKind Weapon = EWeaponKind(0);
		/** What was special about it: that makes it a highlight. */
		TOptional<EAnnouncement> Highlight;

		FString ToText() const;
		static TOptional<FKill> FromText(const FString& Text);
		/** Such as "No scope" or "Grenade". */
		FText GetLabel() const;
	};

	/** The kill to go to from Time: the first after it, or the last before. Kills are in order. Null if there's none. */
	SWEEPSNIPE_API const FKill* FindKill(TConstArrayView<FKill> Kills, float Time, bool bNext);

	/** The next speed up or down from this one, from 1/8 to 4. */
	SWEEPSNIPE_API float StepSpeed(float Speed, int32 Steps);
	/** Such as 1/4x. */
	SWEEPSNIPE_API FText FormatSpeed(float Speed);

	/** Recorded views, to move evenly between: they come 30 times a second, and pictures more often. */
	class SWEEPSNIPE_API FViewHistory
	{
	public:
		/** Ignores one it has. One from before the last, as after going back in time, starts it afresh. */
		void Add(const FRecordedView& View);

		/** The view this far into the replay, or the nearest there is. False without any. */
		bool At(float Time, FVector& OutEye, FRotator& OutAim) const;

		/** How far behind the replay to look, so that there's a later view to move toward. */
		static constexpr float DelaySeconds = 0.04f;

	private:
		TArray<FRecordedView, TInlineAllocator<8>> Views;
	};
}
