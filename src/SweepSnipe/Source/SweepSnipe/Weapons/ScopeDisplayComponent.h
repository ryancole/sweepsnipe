// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ScopeDisplayComponent.generated.h"

class UMaterialInstanceDynamic;
class UMeshComponent;
class USceneCaptureComponent2D;
class USceneComponent;
class UTextureRenderTarget2D;

/**
 * The small thermal screen on the back of the rifle. For the player holding it (and only them), a low-resolution scene
 * capture looks along the aim, a post-process material turns it into a heat view (players hot, the world cold), and
 * the rifle's "Screen" material slot shows the result. Others see the screen's material without a picture. Nothing
 * runs on a dedicated server.
 *
 * The look comes from content: ScopeThermalMaterial (the capture's post process) and ScopeScreenMaterial (the screen,
 * with a texture parameter "Feed"); see scripts/editor/create_rifle.py. Heat comes from custom stencil, so anything
 * that should glow renders custom depth with ThermalStencilValue (characters and dummies do).
 */
UCLASS(ClassGroup = (SweepSnipe))
class SWEEPSNIPE_API UScopeDisplayComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScopeDisplayComponent();

	/** Custom stencil value that reads as hot on the screen. */
	static constexpr int32 ThermalStencilValue = 1;

	/** The rifle mesh whose Screen slot shows the feed, and what the capture follows (the view, so it shows the aim). */
	void Setup(UMeshComponent* InScreenMesh, USceneComponent* InViewpoint);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Material slot on the rifle mesh that shows the feed. */
	static const FName ScreenSlotName;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Makes the render target, capture and screen material, the first time the local player holds the rifle. */
	bool EnsureFeed();

	UPROPERTY(Transient)
	TObjectPtr<UMeshComponent> ScreenMesh;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Viewpoint;

	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> Capture;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> Feed;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ScreenMaterial;

	float SecondsSinceCapture = 0.f;
	bool bFeedFailed = false;
};
