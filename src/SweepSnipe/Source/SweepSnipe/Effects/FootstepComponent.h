// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FootstepComponent.generated.h"

/**
 * Plays a footstep each time one of the owner's feet comes down, by what's under it (Effects/Surface.h), and a heavier one when they land from a jump or drop.
 * It watches the foot bones of the character's animated body, so steps match the legs at any speed and direction, and
 * nothing needs to be replicated: every client hears the bodies it animates. Does nothing on a dedicated server.
 */
UCLASS(ClassGroup = (SweepSnipe))
class SWEEPSNIPE_API UFootstepComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFootstepComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;

private:
	struct FFoot
	{
		FName Bone;
		bool bLifted = false;
	};

	/** GroundZ: about how high the ground is there. */
	void PlayStep(const FVector& Foot, double GroundZ, float Volume);

	FFoot Feet[2] = { { TEXT("foot_l") }, { TEXT("foot_r") } };

	/** Place in the surface's sounds. */
	int32 SoundIndex = 0;

	double LastStepTime = -1.0;

	/** How fast the owner was dropping on the last frame in the air (cm/s); 0 on the ground. */
	float FallSpeed = 0.f;
};
