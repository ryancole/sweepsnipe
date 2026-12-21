// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapons/ScopeDisplayComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Settings/SweepSnipeSettings.h"

const FName UScopeDisplayComponent::ScreenSlotName(TEXT("Screen"));

namespace
{
	const FName FeedParameter(TEXT("Feed"));
}

UScopeDisplayComponent::UScopeDisplayComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// After the camera has moved this frame, so the picture matches the view.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	SetIsReplicatedByDefault(false);
}

void UScopeDisplayComponent::Setup(UMeshComponent* InScreenMesh, USceneComponent* InViewpoint)
{
	ScreenMesh = InScreenMesh;
	Viewpoint = InViewpoint;
}

void UScopeDisplayComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !Pawn->IsLocallyControlled() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	// Nobody can see the screen while scoped in or dead (the rifle is hidden), so don't pay for the capture.
	if (!ScreenMesh || !ScreenMesh->IsVisible() || !EnsureFeed())
	{
		return;
	}

	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	SecondsSinceCapture += DeltaTime;
	const float Interval = Settings.ScopeFeedRate > 0.f ? 1.f / Settings.ScopeFeedRate : 0.f;
	if (SecondsSinceCapture < Interval)
	{
		return;
	}
	SecondsSinceCapture = 0.f;
	Capture->FOVAngle = Settings.ScopeFeedFieldOfView;
	Capture->CaptureScene();
}

bool UScopeDisplayComponent::EnsureFeed()
{
	if (Capture)
	{
		return true;
	}
	if (bFeedFailed || !Viewpoint)
	{
		return false;
	}

	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	UMaterialInterface* ScreenBase = Cast<UMaterialInterface>(Settings.ScopeScreenMaterial.TryLoad());
	UMaterialInterface* Thermal = Cast<UMaterialInterface>(Settings.ScopeThermalMaterial.TryLoad());
	const int32 SlotIndex = ScreenMesh->GetMaterialIndex(ScreenSlotName);
	if (!ScreenBase || !Thermal || SlotIndex == INDEX_NONE)
	{
		UE_LOG(LogTemp, Warning, TEXT("Scope display: missing the screen material, the thermal material or the rifle's %s slot; the screen stays blank."), *ScreenSlotName.ToString());
		bFeedFailed = true;
		return false;
	}

	Feed = NewObject<UTextureRenderTarget2D>(this, TEXT("ScopeFeed"));
	Feed->RenderTargetFormat = RTF_RGBA8;
	Feed->ClearColor = FLinearColor::Black;
	Feed->Filter = TF_Nearest; // Chunky pixels: it's a small, cheap display.
	Feed->InitAutoFormat(FMath::Max(Settings.ScopeFeedResolution.X, 8), FMath::Max(Settings.ScopeFeedResolution.Y, 8));
	Feed->UpdateResourceImmediate(true);

	Capture = NewObject<USceneCaptureComponent2D>(GetOwner(), TEXT("ScopeCapture"));
	Capture->SetupAttachment(Viewpoint);
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	// Post-process materials only apply to views with a view state, which a capture that doesn't capture every frame
	// only keeps when asked to (UMaterialInterface::OverrideBlendableSettings).
	Capture->bAlwaysPersistRenderingState = true;
	Capture->CaptureSource = SCS_FinalColorLDR;
	Capture->TextureTarget = Feed;
	Capture->FOVAngle = Settings.ScopeFeedFieldOfView;
	Capture->MaxViewDistanceOverride = Settings.ScopeFeedRange;
	// The holder's own body and rifle would fill the picture.
	Capture->HiddenActors.Add(GetOwner());
	// The thermal material never reads scene color, so skip what only feeds it.
	Capture->ShowFlags.SetBloom(false);
	Capture->ShowFlags.SetFog(false);
	Capture->ShowFlags.SetVolumetricFog(false);
	Capture->ShowFlags.SetAtmosphere(false);
	Capture->ShowFlags.SetParticles(false);
	Capture->PostProcessSettings.AddBlendable(Thermal, 1.f);
	Capture->PostProcessBlendWeight = 1.f;
	Capture->RegisterComponent();

	ScreenMaterial = UMaterialInstanceDynamic::Create(ScreenBase, this);
	ScreenMaterial->SetTextureParameterValue(FeedParameter, Feed);
	ScreenMesh->SetMaterial(SlotIndex, ScreenMaterial);
	return true;
}

void UScopeDisplayComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Capture)
	{
		Capture->DestroyComponent();
		Capture = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}
