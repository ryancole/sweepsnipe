// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/BallisticsMath.h"
#include "DamageSectionsComponent.generated.h"

class USkeletalMeshComponent;

/**
 * The capsules shots hit on a player or dummy. They follow the skeleton's bones but are never the visual mesh.
 * The server records them every simulation tick so it can rewind targets to what a shooter saw.
 */
UCLASS(ClassGroup = (SweepSnipe), meta = (BlueprintSpawnableComponent))
class SWEEPSNIPE_API UDamageSectionsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDamageSectionsComponent();

	/** The mesh whose bones the sections follow. Defaults to the character's main mesh. */
	void SetSourceMesh(USkeletalMeshComponent* InMesh);

	/** Dead targets can't be hit. */
	void SetHittable(bool bInHittable) { bHittable = bInHittable; }
	bool IsHittable() const { return bHittable; }

	/** World-space capsules right now. */
	void GetCurrentCapsules(int32 TargetIndex, TArray<SweepSnipe::Ballistics::FSectionCapsule>& OutCapsules) const;

	/** The space a section moves in (its first bone's) as it's drawn, for attaching things to it. */
	FTransform GetSectionTransform(int32 SectionIndex) const;

	/** Server: store this tick's capsules. */
	void RecordSnapshot(double Time);

	/** Server: capsules as they were at Time, interpolated between recorded ticks. Returns false if not hittable then. */
	bool GetCapsulesAtTime(double Time, int32 TargetIndex, TArray<SweepSnipe::Ballistics::FSectionCapsule>& OutCapsules) const;

	/** Which way the target faced at Time on the server; now if nothing was recorded. */
	FVector GetFacingAtTime(double Time) const;

	/** Index the simulation subsystem gave this target. */
	int32 GetTargetIndex() const { return TargetIndex; }
	void SetTargetIndex(int32 InIndex) { TargetIndex = InIndex; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FSnapshot
	{
		double Time = 0.0;
		bool bHittable = true;
		FVector Facing = FVector::ForwardVector;
		TArray<SweepSnipe::Ballistics::FSectionCapsule> Capsules;
	};

	FTransform BoneTransform(FName Bone) const;
	FVector ResolvePoint(FName Bone, const FVector& Offset) const;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> SourceMesh;

	/** Ring of recorded ticks, oldest first. */
	TArray<FSnapshot> History;

	int32 TargetIndex = INDEX_NONE;
	bool bHittable = true;
};
