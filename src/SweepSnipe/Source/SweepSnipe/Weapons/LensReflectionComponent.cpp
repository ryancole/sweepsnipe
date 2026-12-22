// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapons/LensReflectionComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Settings/SweepSnipeSettings.h"

const FName ULensReflectionComponent::LensSlotName(TEXT("Lens"));

namespace
{
	const FName ReflectionParameter(TEXT("Reflection"));
	const FName ReflectionTanParameter(TEXT("ReflectionTan"));
	const FName HasReflectionParameter(TEXT("HasReflection"));
}

ULensReflectionComponent::ULensReflectionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// After the camera has moved this frame, so the picture matches the view.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	SetIsReplicatedByDefault(false);
}

void ULensReflectionComponent::Setup(UMeshComponent* InLensMesh, USceneComponent* InViewpoint)
{
	LensMesh = InLensMesh;
	Viewpoint = InViewpoint;
}

void ULensReflectionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !Pawn->IsLocallyControlled() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	// Nobody can see the glass while scoped in or dead (the rifle is hidden), so don't pay for the capture.
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	if (Settings.LensReflectionRate <= 0.f || !LensMesh || !LensMesh->IsVisible() || !EnsureCapture())
	{
		return;
	}

	SecondsSinceCapture += DeltaTime;
	if (SecondsSinceCapture < 1.f / Settings.LensReflectionRate)
	{
		return;
	}
	SecondsSinceCapture = 0.f;
	Capture->FOVAngle = Settings.LensReflectionFieldOfView;
	LensMaterial->SetScalarParameterValue(ReflectionTanParameter, FMath::Tan(FMath::DegreesToRadians(Settings.LensReflectionFieldOfView * 0.5f)));
	Capture->CaptureScene();
}

bool ULensReflectionComponent::EnsureCapture()
{
	if (Capture)
	{
		return true;
	}
	if (bFailed || !Viewpoint)
	{
		return false;
	}

	const int32 SlotIndex = LensMesh->GetMaterialIndex(LensSlotName);
	LensMaterial = SlotIndex != INDEX_NONE ? LensMesh->CreateDynamicMaterialInstance(SlotIndex) : nullptr;
	if (!LensMaterial)
	{
		UE_LOG(LogTemp, Warning, TEXT("Lens reflection: the rifle has no %s slot with a material; the glass stays plain."), *LensSlotName.ToString());
		bFailed = true;
		return false;
	}

	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const int32 Size = FMath::Max(Settings.LensReflectionResolution, 16);
	Picture = NewObject<UTextureRenderTarget2D>(this, TEXT("LensReflection"));
	Picture->RenderTargetFormat = RTF_RGBA16f; // Scene brightness, so the glass is exposed with the rest of the view.
	Picture->ClearColor = FLinearColor::Black;
	Picture->AddressX = TA_Clamp;
	Picture->AddressY = TA_Clamp;
	Picture->InitAutoFormat(Size, Size);
	Picture->UpdateResourceImmediate(true);

	Capture = NewObject<USceneCaptureComponent2D>(GetOwner(), TEXT("LensReflectionCapture"));
	Capture->SetupAttachment(Viewpoint);
	Capture->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->CaptureSource = SCS_SceneColorHDRNoAlpha;
	Capture->TextureTarget = Picture;
	Capture->HiddenActors.Add(GetOwner());
	// A tiny, tinted picture on curved glass: skip what won't be noticed in it.
	Capture->LODDistanceFactor = 3.f;
	Capture->PostProcessSettings.bOverride_DynamicGlobalIlluminationMethod = true;
	Capture->PostProcessSettings.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
	Capture->PostProcessSettings.bOverride_ReflectionMethod = true;
	Capture->PostProcessSettings.ReflectionMethod = EReflectionMethod::None;
	Capture->PostProcessBlendWeight = 1.f;
	Capture->ShowFlags.SetAmbientOcclusion(false);
	Capture->ShowFlags.SetVolumetricFog(false);
	Capture->ShowFlags.SetMotionBlur(false);
	Capture->RegisterComponent();

	LensMaterial->SetTextureParameterValue(ReflectionParameter, Picture);
	LensMaterial->SetScalarParameterValue(HasReflectionParameter, 1.f);
	return true;
}

void ULensReflectionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Capture)
	{
		Capture->DestroyComponent();
		Capture = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}
