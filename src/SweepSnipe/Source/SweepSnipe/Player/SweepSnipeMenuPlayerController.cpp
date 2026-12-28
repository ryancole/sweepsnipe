// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/SweepSnipeMenuPlayerController.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Game/MenuSkirmish.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Settings/SweepSnipeSettings.h"
#include "Sound/SoundBase.h"
#include "UI/SMainMenu.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	constexpr float MusicFadeInSeconds = 2.f;
	constexpr float MusicFadeOutSeconds = 1.5f;
}

void ASweepSnipeMenuPlayerController::BeginPlay()
{
	Super::BeginPlay();

	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	USweepSnipeTravelSubsystem* Travel = UGameInstance::GetSubsystem<USweepSnipeTravelSubsystem>(GetGameInstance());
	if (!IsLocalController() || !Viewport || !Travel)
	{
		return;
	}
	// The fight behind the menu. It has the camera.
	GetWorld()->SpawnActor<AMenuSkirmish>()->Start(*this);

	Menu = SNew(SMainMenu).PlayerController(this).Travel(Travel);
	Viewport->AddViewportWidgetContent(Menu.ToSharedRef(), 10);
	SetShowMouseCursor(true);
	SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Menu).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
	StartMusic();
}

void ASweepSnipeMenuPlayerController::StartMusic()
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	USoundBase* Sound = Settings.MenuMusicVolume > 0.f ? Cast<USoundBase>(Settings.MenuMusic.TryLoad()) : nullptr;
	if (!Sound)
	{
		return;
	}
	// Outlives the level, to fade out over the change of map instead of stopping dead.
	Music = UGameplayStatics::CreateSound2D(this, Sound, 1.f, 1.f, 0.f, nullptr, /*bPersistAcrossLevelTransition*/ true);
	if (Music) // Null without an audio device.
	{
		Music->FadeIn(MusicFadeInSeconds, Settings.MenuMusicVolume);
	}
}

void ASweepSnipeMenuPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Menu.IsValid())
	{
		if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
		{
			Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
		}
		Menu.Reset();
	}
	if (Music && Music->IsPlaying())
	{
		// Nothing else refers to it once the level is gone, and it would be collected before it has faded.
		Music->OnAudioFinishedNative.AddLambda([Keep = TStrongObjectPtr<UAudioComponent>(Music)](UAudioComponent*) mutable { Keep.Reset(); });
		Music->FadeOut(MusicFadeOutSeconds, 0.f);
	}
	Music = nullptr;
	Super::EndPlay(EndPlayReason);
}
