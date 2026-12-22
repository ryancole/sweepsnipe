// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LensReflectionComponent.generated.h"

class UMaterialInstanceDynamic;
class UMeshComponent;
class USceneCaptureComponent2D;
class USceneComponent;
class UTextureRenderTarget2D;

/**
 * What the scope's glass reflects for the player holding the rifle (and only them): a small scene capture looking
 * backward from the eye, handed to the rifle's "Lens" material slot, which mirrors and bends it over the curved glass.
 * The holder is left out, or they'd block most of the picture. Everyone else's rifles, and dropped ones, keep the lens
 * material's plain glass, which reflects through the renderer. Nothing runs on a dedicated server.
 *
 * The material (M_RifleLens, scripts/editor/create_rifle.py) takes a texture "Reflection", a scalar "ReflectionTan"
 * (tangent of half the capture's field of view) and a scalar "HasReflection".
 */
UCLASS(ClassGroup = (SweepSnipe))
class SWEEPSNIPE_API ULensReflectionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULensReflectionComponent();

	/** The rifle mesh whose Lens slot shows the reflection, and the view it's seen from. */
	void Setup(UMeshComponent* InLensMesh, USceneComponent* InViewpoint);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Material slot on the rifle mesh for the scope's glass. */
	static const FName LensSlotName;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Makes the render target, capture and lens material, the first time the local player holds the rifle. */
	bool EnsureCapture();

	UPROPERTY(Transient)
	TObjectPtr<UMeshComponent> LensMesh;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Viewpoint;

	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> Capture;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> Picture;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LensMaterial;

	float SecondsSinceCapture = 0.f;
	bool bFailed = false;
};
