// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/MenuMusicSubsystem.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/SweepSnipeGameState.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Player/SweepSnipeMenuPlayerController.h"
#include "Settings/SweepSnipeSettings.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeMusic, Log, All);

namespace
{
	constexpr float FadeInSeconds = 2.f;
	constexpr float FadeOutSeconds = 1.5f;
}

bool UMenuMusicSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UGameInstance* GameInstance = Cast<UGameInstance>(Outer);
	return GameInstance && !GameInstance->IsDedicatedServerInstance() && !IsRunningDedicatedServer();
}

void UMenuMusicSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UMenuMusicSubsystem::Tick));
}

void UMenuMusicSubsystem::Deinitialize()
{
	FTSTicker::RemoveTicker(TickHandle);
	if (Music)
	{
		Music->Stop();
		Music = nullptr;
	}
	Super::Deinitialize();
}

TOptional<bool> UMenuMusicSubsystem::IsWanted() const
{
	const UWorld* World = GetWorld();
	const APlayerController* Player = World ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	if (!Player || !Player->HasActorBegunPlay())
	{
		return {};
	}
	if (Player->IsA<ASweepSnipeMenuPlayerController>())
	{
		return true;
	}
	const ASweepSnipeGameState* State = World->GetGameState<ASweepSnipeGameState>();
	return State ? State->IsInLobby() : TOptional<bool>();
}

bool UMenuMusicSubsystem::Tick(float DeltaSeconds)
{
	const bool bWanted = IsWanted().Get(bPlaying);
	if (bWanted != bPlaying)
	{
		bPlaying = bWanted;
		bWanted ? Start() : Stop();
	}
	if (bPlaying && Music)
	{
		// The lobby is heard without the focus, for its alerts, but nobody wants music over what they went off to do.
		Music->SetPaused(!FApp::HasFocus());
	}
	return true;
}

void UMenuMusicSubsystem::Start()
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	USoundBase* Sound = Settings.MenuMusicVolume > 0.f ? Cast<USoundBase>(Settings.MenuMusic.TryLoad()) : nullptr;
	if (!Sound)
	{
		return;
	}
	if (Music)
	{
		Music->Stop(); // Still fading out.
	}
	Music = UGameplayStatics::CreateSound2D(GetWorld(), Sound, 1.f, 1.f, 0.f, nullptr, /*bPersistAcrossLevelTransition*/ true, /*bAutoDestroy*/ false);
	if (Music) // Null without an audio device.
	{
		Music->FadeIn(FadeInSeconds, Settings.MenuMusicVolume);
		UE_LOG(LogSweepSnipeMusic, Log, TEXT("Menu music starts in %s"), *GetWorld()->GetMapName());
	}
}

void UMenuMusicSubsystem::Stop()
{
	if (!Music)
	{
		return;
	}
	if (Music->bIsPaused)
	{
		Music->Stop(); // Or the fade would wait to be heard.
	}
	else
	{
		Music->FadeOut(FadeOutSeconds, 0.f);
	}
	UE_LOG(LogSweepSnipeMusic, Log, TEXT("Menu music stops in %s"), *GetWorld()->GetMapName());
}
