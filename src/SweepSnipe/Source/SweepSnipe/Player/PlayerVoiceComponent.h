// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Net/VoiceConfig.h"
#include "PlayerVoiceComponent.generated.h"

class APlayerController;
class FUniqueNetId;
class UAudioComponent;
struct FSoundAttenuationSettings;

namespace SweepSnipe::Voice
{
	/** How a voice fades with distance; or, for everyone, the same wherever they are. */
	SWEEPSNIPE_API FSoundAttenuationSettings MakeAttenuation(bool bForEveryone);

	/** Whether the server passes a voice on. Players without a pawn are nowhere, and only heard when it's for everyone. */
	SWEEPSNIPE_API bool CanHear(bool bForEveryone, const AActor* Listener, const AActor* Speaker);

	/**
	 * Whether a voice packet that names Sender may come from this player. Not if someone else has the same id either:
	 * a player's own game chooses it when joining, and clients couldn't tell whose voice it is.
	 */
	SWEEPSNIPE_API bool IsFrom(const FUniqueNetId* Sender, const APlayerController* Player);
}

/**
 * Another player's voice, on their player state. The engine finds it by the player's id when they speak, and plays them
 * from their head: their body's too once they're dead, until they respawn. Does nothing on a server.
 */
UCLASS()
class SWEEPSNIPE_API UPlayerVoiceComponent : public UVOIPTalker
{
	GENERATED_BODY()

public:
	UPlayerVoiceComponent(const FObjectInitializer& ObjectInitializer);

	bool IsTalking() const { return bTalking; }
	/** Cuts them off, if they're talking. */
	void Silence();

	/** What the voice comes from. Given by the player state, which owns it. */
	void SetMouth(USceneComponent* InMouth) { Mouth = InMouth; }

	virtual void OnTalkingBegin(UAudioComponent* AudioComponent) override;
	virtual void OnTalkingEnd() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void UpdatePlacement();

	UPROPERTY()
	TObjectPtr<USceneComponent> Mouth;

	/** The engine's, while they talk. */
	TWeakObjectPtr<UAudioComponent> Audio;
	bool bTalking = false;
	bool bForEveryone = false;
	/** What the player's setting was last. */
	bool bBinaural = false;
};
