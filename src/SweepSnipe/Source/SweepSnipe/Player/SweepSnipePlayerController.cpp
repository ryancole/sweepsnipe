// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/SweepSnipePlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Effects/ShotAudio.h"
#include "EnhancedInputComponent.h"
#include "Game/SweepSnipeGameState.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "GenericPlatform/GenericWindow.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Player/PlayerVoiceComponent.h"
#include "Player/SweepSnipeCameraManager.h"
#include "Player/SweepSnipeInput.h"
#include "Settings/PlayerSettings.h"
#include "TimerManager.h"
#include "UI/SLobby.h"
#include "UI/SPauseMenu.h"
#include "Widgets/SWindow.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeAnnouncer, Log, All);

namespace
{
	FAutoConsoleCommandWithWorldAndArgs AnnounceCommand(
		TEXT("ss.Announce"),
		TEXT("Hear one of the announcer's lines: ss.Announce Headshot. The names are those of EAnnouncement."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic([](const TArray<FString>& Args, UWorld* World)
		{
			ASweepSnipePlayerController* Player = World ? Cast<ASweepSnipePlayerController>(World->GetFirstPlayerController()) : nullptr;
			const int64 What = Args.IsEmpty() ? INDEX_NONE : StaticEnum<EAnnouncement>()->GetValueByNameString(Args[0]);
			if (Player && What != INDEX_NONE)
			{
				Player->Announce(EAnnouncement(What));
			}
			else
			{
				UE_LOG(LogSweepSnipeAnnouncer, Warning, TEXT("Nobody to hear it, or no such line"));
			}
		}));
}

ASweepSnipePlayerController::ASweepSnipePlayerController()
{
	PlayerCameraManagerClass = ASweepSnipeCameraManager::StaticClass();
}

void ASweepSnipePlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalController())
	{
		return;
	}
	for (TActorIterator<ASweepSnipePlayerController> It(GetWorld()); It; ++It)
	{
		if (*It != this && !It->HasAuthority())
		{
			TakeOverFrom(**It); // A client only has its own.
		}
	}
	if (!Lobby.IsValid())
	{
		FocusGame();
	}
}

void ASweepSnipePlayerController::TakeOverFrom(ASweepSnipePlayerController& Old)
{
	Old.bReplaced = true;
	OthersInLobby = MoveTemp(Old.OthersInLobby);
	OthersReady = Old.OthersReady;
	UnfocusedVolume = Old.UnfocusedVolume;
	Old.UnfocusedVolume.Reset();
	if (Old.Lobby.IsValid())
	{
		Lobby = MoveTemp(Old.Lobby);
		Lobby->SetPlayerController(this);
		// The lobby has the focus already, wherever the player is in it.
		SetShowMouseCursor(true);
		SetInputMode(FInputModeUIOnly().SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
	}
}

void ASweepSnipePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	VoiceChat.Stop(*this);
	RemoveWidget(Menu);
	Menu.Reset();
	RemoveWidget(Lobby);
	Lobby.Reset();
	if (UnfocusedVolume)
	{
		FApp::SetUnfocusedVolumeMultiplier(*UnfocusedVolume);
		UnfocusedVolume.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void ASweepSnipePlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent))
	{
		Input->BindAction(GetInputConfig()->Menu, ETriggerEvent::Started, this, &ASweepSnipePlayerController::OpenMenu);
		Input->BindAction(GetInputConfig()->Scores, ETriggerEvent::Started, this, &ASweepSnipePlayerController::ShowScores);
		Input->BindAction(GetInputConfig()->Scores, ETriggerEvent::Completed, this, &ASweepSnipePlayerController::HideScores);
		Input->BindAction(GetInputConfig()->Scores, ETriggerEvent::Canceled, this, &ASweepSnipePlayerController::HideScores);
		Input->BindAction(GetInputConfig()->Talk, ETriggerEvent::Started, this, &ASweepSnipePlayerController::StartTalkKey);
		Input->BindAction(GetInputConfig()->Talk, ETriggerEvent::Completed, this, &ASweepSnipePlayerController::StopTalkKey);
		Input->BindAction(GetInputConfig()->Talk, ETriggerEvent::Canceled, this, &ASweepSnipePlayerController::StopTalkKey);
	}
}

void ASweepSnipePlayerController::OpenMenu()
{
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	USweepSnipeTravelSubsystem* Travel = UGameInstance::GetSubsystem<USweepSnipeTravelSubsystem>(GetGameInstance());
	if (Menu.IsValid() || Lobby.IsValid() || !Viewport || !Travel || Travel->IsLoading())
	{
		return;
	}
	Menu = SNew(SPauseMenu)
		.Travel(Travel)
		.OnResume(FSimpleDelegate::CreateUObject(this, &ASweepSnipePlayerController::CloseMenu))
		.OnLeave(FSimpleDelegate::CreateUObject(this, &ASweepSnipePlayerController::Leave))
		.OnQuit(FSimpleDelegate::CreateUObject(this, &ASweepSnipePlayerController::Quit));
	Viewport->AddViewportWidgetContent(Menu.ToSharedRef(), 20); // Over the HUD, under the loading screen.

	FocusMenu(Menu.ToSharedRef());
	if (GetNetMode() == NM_Standalone)
	{
		SetPause(true);
	}
}

void ASweepSnipePlayerController::CloseMenu()
{
	if (!Menu.IsValid())
	{
		return;
	}
	RemoveWidget(Menu);
	Menu.Reset();
	if (GetNetMode() == NM_Standalone)
	{
		SetPause(false);
	}
	FocusGame();
}

void ASweepSnipePlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (bReplaced)
	{
		return;
	}
	AlertInLobby();
	UpdateLobby();
	if (!bLeavingMap)
	{
		VoiceChat.Update(*this);
	}
}

void ASweepSnipePlayerController::UpdateLobby()
{
	const ASweepSnipeGameState* State = GetWorld()->GetGameState<ASweepSnipeGameState>();
	if (!State)
	{
		return; // Joining, or the map is changing: the lobby stays up until the new match state says otherwise.
	}
	const bool bInLobby = State->IsInLobby();
	if (bInLobby == Lobby.IsValid())
	{
		return;
	}
	if (!bInLobby)
	{
		RemoveWidget(Lobby);
		Lobby.Reset();
		FocusGame();
		return;
	}
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	USweepSnipeTravelSubsystem* Travel = UGameInstance::GetSubsystem<USweepSnipeTravelSubsystem>(GetGameInstance());
	if (!Viewport || !Travel)
	{
		return;
	}
	CloseMenu();
	Lobby = SNew(SLobby)
		.PlayerController(this)
		.Travel(Travel);
	Viewport->AddViewportWidgetContent(Lobby.ToSharedRef(), 20); // Where the pause menu goes.
	FocusMenu(Lobby.ToSharedRef());
}

void ASweepSnipePlayerController::Server_SetReady_Implementation(bool bReady)
{
	const ASweepSnipeGameState* State = GetWorld()->GetGameState<ASweepSnipeGameState>();
	ASweepSnipePlayerState* Mine = GetPlayerState<ASweepSnipePlayerState>();
	if (Mine && !Mine->IsChangingMap() && State && State->IsInLobby())
	{
		Mine->SetReady(bReady); // The game mode looks at everyone's.
	}
}

ASweepSnipeGameState* ASweepSnipePlayerController::GetStateToChange() const
{
	ASweepSnipeGameState* State = GetWorld()->GetGameState<ASweepSnipeGameState>();
	const ASweepSnipePlayerState* Mine = GetPlayerState<ASweepSnipePlayerState>();
	return State && State->IsInLobby() && Mine && Mine->IsHost() && !Mine->IsChangingMap() ? State : nullptr;
}

void ASweepSnipePlayerController::Server_ChangeMap_Implementation(const FString& Map)
{
	const FPlayableMap* Playable = USweepSnipeSettings::Get().FindMap(Map);
	const ASweepSnipeGameState* State = GetStateToChange();
	if (State && Playable && Playable != USweepSnipeSettings::Get().FindMap(GetWorld()->GetOutermost()->GetName()))
	{
		State->OnMapRequested.ExecuteIfBound(*Playable);
	}
}

void ASweepSnipePlayerController::Server_SetBot_Implementation(bool bBot, EBotDifficulty Difficulty)
{
	const ASweepSnipeGameState* State = GetStateToChange();
	if (State && Difficulty <= EBotDifficulty::Hard)
	{
		State->OnBotsRequested.ExecuteIfBound(bBot ? 1 : 0, Difficulty);
	}
}

void ASweepSnipePlayerController::Server_SetHearsVoice_Implementation(bool bHears)
{
	bHearsVoice = bHears;
}

bool ASweepSnipePlayerController::IsPlayerMuted(const FUniqueNetId& PlayerId)
{
	if (Super::IsPlayerMuted(PlayerId))
	{
		return true;
	}
	if (!HasAuthority())
	{
		return false;
	}
	const ASweepSnipeGameState* State = GetWorld()->GetGameState<ASweepSnipeGameState>();
	const APlayerState* Speaker = State ? State->GetPlayerStateFromUniqueNetId(FUniqueNetIdWrapper(PlayerId.AsShared())) : nullptr;
	return !bHearsVoice || !Speaker || !SweepSnipe::Voice::CanHear(State->IsVoiceForEveryone(), GetPawn(), Speaker->GetPawn());
}

bool ASweepSnipePlayerController::IsTalking(const ASweepSnipePlayerState& Who) const
{
	return &Who == PlayerState ? VoiceChat.IsSending() : Who.GetVoice()->IsTalking();
}

void ASweepSnipePlayerController::PreClientTravel(const FString& PendingURL, ETravelType TravelType, bool bIsSeamlessTravel)
{
	Super::PreClientTravel(PendingURL, TravelType, bIsSeamlessTravel);
	if (bIsSeamlessTravel)
	{
		bLeavingMap = true;
		VoiceChat.Stop(*this);
	}
}

void ASweepSnipePlayerController::Client_Announce_Implementation(EAnnouncement What)
{
	Announce(What);
}

void ASweepSnipePlayerController::Announce(EAnnouncement What)
{
	Announce(What, USweepSnipeSettings::Get().AnnouncerDelaySeconds);
}

void ASweepSnipePlayerController::Announce(EAnnouncement What, float DelaySeconds)
{
	LastAnnouncement = What;
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	const FAnnouncerLines* Lines = Settings.AnnouncerLines.Find(What);
	if (!Lines || Lines->Sounds.IsEmpty())
	{
		return;
	}
	const int32 Num = Lines->Sounds.Num();
	const int32* Last = LastLines.Find(What);
	// Any but the last one.
	const int32 Line = Last && Num > 1 ? (*Last + FMath::RandRange(1, Num - 1)) % Num : FMath::RandHelper(Num);
	LastLines.Add(What, Line);
	auto Play = [this, Sound = Lines->Sounds[Line]]()
	{
		const float Volume = USweepSnipeSettings::Get().AnnouncerVolume * UPlayerSettings::Get().GetAnnouncerVolume();
		UE_LOG(LogSweepSnipeAnnouncer, Log, TEXT("%s, at volume %.2f"), *Sound.GetAssetName(), Volume);
		ShotAudio::Play2D(GetWorld(), Sound, Volume);
	};
	if (DelaySeconds <= 0.f)
	{
		Play();
		return;
	}
	FTimerHandle Handle; // Each its own: when two come together, the sounds' concurrency picks.
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, Play), DelaySeconds, false);
}

void ASweepSnipePlayerController::ClientWasKicked_Implementation(const FText& KickReason)
{
	if (USweepSnipeTravelSubsystem* Travel = UGameInstance::GetSubsystem<USweepSnipeTravelSubsystem>(GetGameInstance()))
	{
		Travel->HandleKicked(KickReason);
	}
}

void ASweepSnipePlayerController::AlertInLobby()
{
	const ASweepSnipeGameState* State = GetWorld()->GetGameState<ASweepSnipeGameState>();
	if (!State)
	{
		return; // See UpdateLobby.
	}
	const bool bInLobby = State->IsInLobby();
	// Through the countdown, so the start is heard too.
	const bool bHeard = bInLobby || (State->IsDuel() && State->GetDuelPhase() == SweepSnipe::EDuelPhase::Countdown);
	if (bHeard && !UnfocusedVolume)
	{
		UnfocusedVolume = FApp::GetUnfocusedVolumeMultiplier();
		FApp::SetUnfocusedVolumeMultiplier(1.f);
	}
	else if (!bHeard && UnfocusedVolume)
	{
		FApp::SetUnfocusedVolumeMultiplier(*UnfocusedVolume);
		UnfocusedVolume.Reset();
	}

	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	if (!bInLobby)
	{
		if (OthersInLobby && bHeard)
		{
			Alert(Settings.LobbyReadySound); // The match starts.
		}
		OthersInLobby.Reset();
		return;
	}
	const bool bFirstLook = !OthersInLobby;
	if (bFirstLook)
	{
		OthersInLobby.Emplace();
	}
	bool bNewcomer = false;
	int32 Ready = 0;
	for (const APlayerState* Someone : State->PlayerArray)
	{
		const ASweepSnipePlayerState* Other = Cast<ASweepSnipePlayerState>(Someone);
		if (Other && Other != PlayerState && !Other->IsABot() && Other->GetDuelSlot() != INDEX_NONE)
		{
			// By ID, which stays the same through a map change, when their player state is replaced.
			bool bKnown = false;
			OthersInLobby->Add(Other->GetPlayerId(), &bKnown);
			bNewcomer |= !bKnown;
			Ready += Other->IsReady() ? 1 : 0;
		}
	}
	if (!bFirstLook && bNewcomer)
	{
		Alert(Settings.LobbyJoinSound);
	}
	else if (!bFirstLook && Ready > OthersReady)
	{
		Alert(Settings.LobbyReadySound);
	}
	OthersReady = Ready;
}

void ASweepSnipePlayerController::Alert(const FSoftObjectPath& Sound)
{
	ShotAudio::Play2D(GetWorld(), Sound);
	const UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	const TSharedPtr<SWindow> Window = Viewport ? Viewport->GetWindow() : nullptr;
	const TSharedPtr<FGenericWindow> Native = Window.IsValid() ? Window->GetNativeWindow() : nullptr;
	if (Native.IsValid() && !Native->IsForegroundWindow())
	{
		Window->DrawAttention(FWindowDrawAttentionParameters(EWindowDrawAttentionRequestType::UntilActivated));
	}
}

void ASweepSnipePlayerController::Leave()
{
	CloseMenu();
	UGameInstance::GetSubsystem<USweepSnipeTravelSubsystem>(GetGameInstance())->ReturnToMainMenu();
}

void ASweepSnipePlayerController::Quit()
{
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

void ASweepSnipePlayerController::FocusMenu(const TSharedRef<SWidget>& Widget)
{
	SetTalkKey(false); // Whoever has the focus next won't see it go up.
	HideScores();
	FlushPressedKeys(); // Or held keys would keep the player walking.
	SetShowMouseCursor(true);
	SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Widget).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
}

void ASweepSnipePlayerController::FocusGame()
{
	SetTalkKey(false);
	// Mouse look: hide the cursor and keep it captured and locked to the game window.
	SetShowMouseCursor(false);
	SetInputMode(FInputModeGameOnly());
}

void ASweepSnipePlayerController::RemoveWidget(const TSharedPtr<SWidget>& Widget) const
{
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (Widget.IsValid() && Viewport)
	{
		Viewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
	}
}

void ASweepSnipePlayerController::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (PlayerCameraManager && PlayerCameraManager->GetCameraCacheTime() > 0.f)
	{
		OutResult.Location = PlayerCameraManager->GetCameraLocation();
		OutResult.Rotation = PlayerCameraManager->GetCameraRotation();
	}
}

USweepSnipeInput* ASweepSnipePlayerController::GetInputConfig() const
{
	if (!InputConfig)
	{
		InputConfig = NewObject<USweepSnipeInput>(const_cast<ASweepSnipePlayerController*>(this));
		InputConfig->Build();
	}
	return InputConfig;
}
