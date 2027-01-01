// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/DamageSectionsComponent.h"
#include "Combat/SweepSnipeSimSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "Player/BodyMeshComponent.h"
#include "Settings/SweepSnipeSettings.h"

using namespace SweepSnipe::Ballistics;

namespace
{
	/** Recorded history is kept a little past the furthest rewind. */
	constexpr double HistoryMarginSeconds = 0.25;
}

UDamageSectionsComponent::UDamageSectionsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UDamageSectionsComponent::SetSourceMesh(USkeletalMeshComponent* InMesh)
{
	SourceMesh = InMesh;
}

void UDamageSectionsComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!SourceMesh)
	{
		if (const ACharacter* Character = Cast<ACharacter>(GetOwner()))
		{
			SourceMesh = Character->GetMesh();
		}
	}

	if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		Sim->RegisterTarget(this);
	}
}

void UDamageSectionsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (USweepSnipeSimSubsystem* Sim = GetWorld()->GetSubsystem<USweepSnipeSimSubsystem>())
	{
		Sim->UnregisterTarget(this);
	}
	Super::EndPlay(EndPlayReason);
}

FTransform UDamageSectionsComponent::BoneTransform(FName Bone) const
{
	if (SourceMesh && !Bone.IsNone() && SourceMesh->GetBoneIndex(Bone) != INDEX_NONE)
	{
		return SourceMesh->GetSocketTransform(Bone, RTS_World);
	}
	return GetOwner()->GetActorTransform();
}

FVector UDamageSectionsComponent::ResolvePoint(FName Bone, const FVector& Offset) const
{
	// What's drawn may flinch, which shots don't see.
	const UBodyMeshComponent* Body = Cast<UBodyMeshComponent>(SourceMesh);
	const bool bHasBone = Body && !Bone.IsNone() && Body->GetBoneIndex(Bone) != INDEX_NONE;
	return (bHasBone ? Body->GetHitTransform(Bone) : BoneTransform(Bone)).TransformPositionNoScale(Offset);
}

FTransform UDamageSectionsComponent::GetSectionTransform(int32 SectionIndex) const
{
	const TArray<FDamageSectionDef>& Defs = USweepSnipeSettings::Get().DamageSections;
	return BoneTransform(Defs.IsValidIndex(SectionIndex) ? Defs[SectionIndex].BoneA : NAME_None);
}

void UDamageSectionsComponent::GetCurrentCapsules(int32 InTargetIndex, TArray<FSectionCapsule>& OutCapsules) const
{
	const TArray<FDamageSectionDef>& Defs = USweepSnipeSettings::Get().DamageSections;
	for (int32 Index = 0; Index < Defs.Num(); ++Index)
	{
		const FDamageSectionDef& Def = Defs[Index];
		FSectionCapsule& Capsule = OutCapsules.AddDefaulted_GetRef();
		Capsule.A = ResolvePoint(Def.BoneA, Def.OffsetA);
		Capsule.B = ResolvePoint(Def.BoneB.IsNone() ? Def.BoneA : Def.BoneB, Def.OffsetB);
		Capsule.Radius = Def.Radius;
		Capsule.Type = Def.Type;
		Capsule.TargetIndex = InTargetIndex;
		Capsule.SectionIndex = Index;
	}
}

void UDamageSectionsComponent::RecordSnapshot(double Time)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const double Keep = Settings.MaxRewindSeconds + HistoryMarginSeconds;
	while (History.Num() > 0 && History[0].Time < Time - Keep)
	{
		History.RemoveAt(0, EAllowShrinking::No);
	}

	FSnapshot& Snapshot = History.AddDefaulted_GetRef();
	Snapshot.Time = Time;
	Snapshot.bHittable = bHittable;
	Snapshot.Facing = GetOwner()->GetActorForwardVector();
	GetCurrentCapsules(TargetIndex, Snapshot.Capsules);
}

FVector UDamageSectionsComponent::GetFacingAtTime(double Time) const
{
	const FSnapshot* Snapshot = History.FindByPredicate([Time](const FSnapshot& S) { return S.Time >= Time - UE_KINDA_SMALL_NUMBER; });
	return Snapshot ? Snapshot->Facing : GetOwner()->GetActorForwardVector();
}

bool UDamageSectionsComponent::GetCapsulesAtTime(double Time, int32 InTargetIndex, TArray<FSectionCapsule>& OutCapsules) const
{
	if (History.Num() == 0)
	{
		if (!bHittable)
		{
			return false;
		}
		GetCurrentCapsules(InTargetIndex, OutCapsules);
		return true;
	}

	// Find the recorded ticks either side of Time; clamp to the oldest/newest.
	int32 After = History.IndexOfByPredicate([Time](const FSnapshot& S) { return S.Time >= Time; });
	if (After == INDEX_NONE)
	{
		After = History.Num() - 1;
	}
	const int32 Before = FMath::Max(After - 1, 0);
	const FSnapshot& A = History[Before];
	const FSnapshot& B = History[After];
	const double Span = B.Time - A.Time;
	const float Alpha = Span > UE_DOUBLE_SMALL_NUMBER ? float(FMath::Clamp((Time - A.Time) / Span, 0.0, 1.0)) : 1.f;
	const FSnapshot& Nearest = Alpha < 0.5f ? A : B;
	if (!Nearest.bHittable)
	{
		return false;
	}

	const int32 Count = FMath::Min(A.Capsules.Num(), B.Capsules.Num());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FSectionCapsule Capsule = B.Capsules[Index];
		Capsule.A = FMath::Lerp(A.Capsules[Index].A, B.Capsules[Index].A, Alpha);
		Capsule.B = FMath::Lerp(A.Capsules[Index].B, B.Capsules[Index].B, Alpha);
		Capsule.TargetIndex = InTargetIndex;
		OutCapsules.Add(Capsule);
	}
	return true;
}
