// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/SweepSnipePlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Effects/ShotAudio.h"
#include "EnhancedInputComponent.h"
#include "Game/SweepSnipeGameState.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "GenericPlatform/GenericWindow.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Player/PlayerVoiceComponent.h"
#include "Player/SweepSnipeCameraManager.h"
#include "Player/SweepSnipeInput.h"
#include "UI/SLobby.h"
#include "UI/SPauseMenu.h"
#include "Widgets/SWindow.h"

ASweepSnipePlayerController::ASweepSnipePlayerController()
{
	PlayerCameraManagerClass = ASweepSnipeCameraManager::StaticClass();
}

void ASweepSnipePlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		FocusGame();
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
	AlertInLobby();
	UpdateLobby();
	VoiceChat.Update(*this);
}

void ASweepSnipePlayerController::UpdateLobby()
{
	const ASweepSnipeGameState* State = GetWorld()->GetGameState<ASweepSnipeGameState>();
	const bool bInLobby = State && State->IsInLobby();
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
		.Travel(Travel)
		.OnLeave(FSimpleDelegate::CreateUObject(this, &ASweepSnipePlayerController::Leave))
		.OnQuit(FSimpleDelegate::CreateUObject(this, &ASweepSnipePlayerController::Quit));
	Viewport->AddViewportWidgetContent(Lobby.ToSharedRef(), 20); // Where the pause menu goes.
	FocusMenu(Lobby.ToSharedRef());
}

void ASweepSnipePlayerController::Server_SetReady_Implementation(bool bReady)
{
	const ASweepSnipeGameState* State = GetWorld()->GetGameState<ASweepSnipeGameState>();
	ASweepSnipePlayerState* Mine = GetPlayerState<ASweepSnipePlayerState>();
	if (Mine && State && State->IsInLobby())
	{
		Mine->SetReady(bReady); // The game mode looks at everyone's.
	}
}

ASweepSnipeGameState* ASweepSnipePlayerController::GetStateToChange() const
{
	ASweepSnipeGameState* State = GetWorld()->GetGameState<ASweepSnipeGameState>();
	const ASweepSnipePlayerState* Mine = GetPlayerState<ASweepSnipePlayerState>();
	return State && State->IsInLobby() && Mine && Mine->IsHost() ? State : nullptr;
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
	const bool bInLobby = State && State->IsInLobby();
	// Through the countdown, so the start is heard too.
	const bool bHeard = bInLobby || (State && State->IsDuel() && State->GetDuelPhase() == SweepSnipe::EDuelPhase::Countdown);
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
		if (OthersInLobby >= 0 && bHeard)
		{
			Alert(Settings.LobbyReadySound); // The match starts.
		}
		OthersInLobby = -1;
		return;
	}
	int32 Others = 0;
	int32 Ready = 0;
	for (const APlayerState* Someone : State->PlayerArray)
	{
		const ASweepSnipePlayerState* Other = Cast<ASweepSnipePlayerState>(Someone);
		if (Other && Other != PlayerState && !Other->IsABot() && Other->GetDuelSlot() != INDEX_NONE)
		{
			++Others;
			Ready += Other->IsReady() ? 1 : 0;
		}
	}
	if (OthersInLobby >= 0 && Others > OthersInLobby)
	{
		Alert(Settings.LobbyJoinSound);
	}
	else if (OthersInLobby >= 0 && Ready > OthersReady)
	{
		Alert(Settings.LobbyReadySound);
	}
	OthersInLobby = Others;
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
