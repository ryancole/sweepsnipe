// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeTravelSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/NetDriver.h"
#include "Engine/PendingNetGame.h"
#include "Engine/UserInterfaceSettings.h"
#include "Engine/World.h"
#include "Game/SweepSnipeGameInstance.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/PackageName.h"
#include "MoviePlayer.h"
#include "Online/JoinCode.h"
#include "Online/SteamLobby.h"
#include "PipelineStateCache.h"
#include "Player/SweepSnipePlayerController.h"
#include "Settings/SweepSnipeSettings.h"
#include "UI/SLoadingScreen.h"
#include "Widgets/SWindow.h"

#define LOCTEXT_NAMESPACE "SweepSnipeTravel"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeTravel, Log, All);

namespace
{
	/** Above the HUD and the menus. */
	constexpr int32 LoadingScreenZOrder = 1000;
	/** Frames to render behind the screen once the level is ready, so its first hitches stay hidden. */
	constexpr int32 WarmUpFrames = 5;
	/** A match that hasn't given the player a pawn by now is shown anyway, rather than loading forever. */
	constexpr double SpawnTimeoutSeconds = 20.0;

	FAutoConsoleCommandWithWorldAndArgs JoinCommand(
		TEXT("ss.Join"),
		TEXT("ss.Join <code or address>: join a match, as the menu does."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			USweepSnipeTravelSubsystem* Travel = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<USweepSnipeTravelSubsystem>() : nullptr;
			if (FText Error; Travel && !Travel->Join(Args.IsEmpty() ? FString() : Args[0], Error))
			{
				UE_LOG(LogSweepSnipeTravel, Display, TEXT("%s"), *Error.ToString());
			}
		}));
}

FText USweepSnipeTravelSubsystem::GetMapTitle(const FString& MapName)
{
	const FString Package = UWorld::RemovePIEPrefix(FPackageName::ObjectPathToPackageName(MapName));
	if (Package == UWorld::RemovePIEPrefix(FPackageName::ObjectPathToPackageName(GetDefault<USweepSnipeSettings>()->MainMenuMap.ToString())))
	{
		return LOCTEXT("MainMenu", "Main menu");
	}
	const FPlayableMap* Map = USweepSnipeSettings::Get().FindMap(MapName);
	return Map ? Map->DisplayName : FText::FromString(FPackageName::GetShortName(Package));
}

bool USweepSnipeTravelSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UGameInstance* GameInstance = Cast<UGameInstance>(Outer);
	return GameInstance && !GameInstance->IsDedicatedServerInstance() && !IsRunningDedicatedServer();
}

void USweepSnipeTravelSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FWorldDelegates::OnSeamlessTravelStart.AddUObject(this, &USweepSnipeTravelSubsystem::HandleSeamlessTravel);
	FCoreUObjectDelegates::PreLoadMapWithContext.AddUObject(this, &USweepSnipeTravelSubsystem::HandlePreLoadMap);
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &USweepSnipeTravelSubsystem::HandlePostLoadMap);
	GEngine->OnNetworkFailure().AddUObject(this, &USweepSnipeTravelSubsystem::HandleNetworkFailure);
	GEngine->OnTravelFailure().AddUObject(this, &USweepSnipeTravelSubsystem::HandleTravelFailure);
	if (IsMoviePlayerEnabled() && GetMoviePlayer())
	{
		GetMoviePlayer()->OnPrepareLoadingScreen().AddUObject(this, &USweepSnipeTravelSubsystem::HandlePrepareMovie);
	}
	Steam = MakeShared<FSteamLobby>();
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &USweepSnipeTravelSubsystem::Tick));
}

void USweepSnipeTravelSubsystem::Deinitialize()
{
	EndLoading();
	FTSTicker::RemoveTicker(TickHandle);
	MatchService.Cancel();
	Search.Cancel();
	Steam.Reset();
	FWorldDelegates::OnSeamlessTravelStart.RemoveAll(this);
	FCoreUObjectDelegates::PreLoadMapWithContext.RemoveAll(this);
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
	if (GEngine)
	{
		GEngine->OnNetworkFailure().RemoveAll(this);
		GEngine->OnTravelFailure().RemoveAll(this);
	}
	if (IsMoviePlayerEnabled() && GetMoviePlayer())
	{
		GetMoviePlayer()->OnPrepareLoadingScreen().RemoveAll(this);
	}
	Super::Deinitialize();
}

// ---------------------------------------------------------------------------------------------------------------------
// Travel

void USweepSnipeTravelSubsystem::Host(const FSoftObjectPath& Map)
{
	JoinCode.Reset();
	Steam->Leave();
	bAwaitingMap = true;
	BeginLoading(GetMapTitle(Map.ToString()), LOCTEXT("StartingServer", "Starting a server. This can take a minute."));
	MatchService.Create(Map, [this](const FText& Error, const FMatchInfo& Match) { HandleMatch(Error, Match, true); });
}

void USweepSnipeTravelSubsystem::FindOpponent()
{
	if (bLoading)
	{
		return;
	}
	Search.Start([this](const FText& Error, const FMatchInfo& Match)
	{
		if (!Error.IsEmpty())
		{
			FailureMessage = Error; // The menu shows it.
			return;
		}
		JoinCode.Reset();
		Steam->Leave();
		bAwaitingMap = true;
		BeginLoading(LOCTEXT("Joining", "Joining match"), LOCTEXT("FoundOpponent", "Opponent found"));
		FlashWindow();
		Enter(Match, false);
	});
}

void USweepSnipeTravelSubsystem::FlashWindow() const
{
	const UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
	const TSharedPtr<SWindow> Window = Viewport ? Viewport->GetWindow() : nullptr;
	const TSharedPtr<FGenericWindow> Native = Window.IsValid() ? Window->GetNativeWindow() : nullptr;
	if (Native.IsValid() && !Native->IsForegroundWindow())
	{
		Window->DrawAttention(FWindowDrawAttentionParameters(EWindowDrawAttentionRequestType::UntilActivated));
	}
}

bool USweepSnipeTravelSubsystem::Join(const FString& CodeOrAddress, FText& OutError)
{
	FString Code;
	FMatchInfo Match;
	const bool bCode = SweepSnipe::JoinCode::Normalize(CodeOrAddress, Code);
	if (!bCode && !NormalizeAddress(CodeOrAddress, Match.Address))
	{
		OutError = LOCTEXT("BadAddress", "Enter a join code such as 7K3M-Q2XP.");
		return false;
	}
	JoinCode.Reset();
	Steam->Leave();
	bAwaitingMap = true;
	BeginLoading(LOCTEXT("Joining", "Joining match"), LOCTEXT("FindingMatch", "Finding the match"));
	if (bCode)
	{
		MatchService.Find(Code, [this](const FText& Error, const FMatchInfo& Found) { HandleMatch(Error, Found, false); });
	}
	else
	{
		ConnectTo(Match);
	}
	return true;
}

void USweepSnipeTravelSubsystem::HandleMatch(const FText& Error, const FMatchInfo& Match, bool bHosting)
{
	if (!Error.IsEmpty())
	{
		Abort(Error);
		return;
	}
	Enter(Match, bHosting);
}

void USweepSnipeTravelSubsystem::JoinSteamLobby(uint64 LobbyId)
{
	MatchService.Cancel();
	BeginLoading(LOCTEXT("Joining", "Joining match"), LOCTEXT("FindingOnSteam", "Finding the match on Steam"));
	bAwaitingMap = true;
	bSteamPending = true;
	Steam->Join(LobbyId, [WeakThis = TWeakObjectPtr<USweepSnipeTravelSubsystem>(this)](const FText& Error, const FMatchInfo& Match)
	{
		if (!WeakThis.IsValid())
		{
			return;
		}
		WeakThis->bSteamPending = false;
		if (Error.IsEmpty())
		{
			WeakThis->Enter(Match, false);
		}
		else
		{
			WeakThis->Abort(Error);
		}
	});
}

void USweepSnipeTravelSubsystem::Enter(const FMatchInfo& Match, bool bHosting)
{
	MatchService.GetPass(Match, [this, bHosting](const FText& Error, const FMatchInfo& WithPass)
	{
		if (!Error.IsEmpty())
		{
			Steam->Leave();
			Abort(Error);
			return;
		}
		if (bHosting && Steam->IsAvailable())
		{
			// For invites. The match doesn't wait for it, or need it.
			Steam->Create([WeakThis = TWeakObjectPtr<USweepSnipeTravelSubsystem>(this), WithPass](const FText& LobbyError)
			{
				if (WeakThis.IsValid() && LobbyError.IsEmpty())
				{
					WeakThis->Steam->Open(WithPass);
				}
			});
		}
		ConnectTo(WithPass);
	});
}

void USweepSnipeTravelSubsystem::ConnectTo(const FMatchInfo& Match)
{
	JoinCode = Match.bMatchmade ? FString() : Match.Code;
	bAwaitingMap = true;
	LoadingStatus = FText::Format(LOCTEXT("Connecting", "Connecting to {0}"), FText::FromString(Match.Address));
	UE_LOG(LogSweepSnipeTravel, Log, TEXT("Connecting to %s, join code %s"), *Match.Address, Match.Code.IsEmpty() ? TEXT("unknown") : *Match.Code);
	if (APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController())
	{
		if (USweepSnipeGameInstance* GameInstance = Cast<USweepSnipeGameInstance>(GetGameInstance()))
		{
			GameInstance->SetTrafficKey(Match.TrafficKey);
		}
		// The engine keeps the options for when the server changes maps and everyone has to reconnect. With the token, which others can
		// read, the server works out the key before it gets the pass, which they can't.
		PC->ClientTravel(Match.Pass.IsEmpty() ? Match.Address : FString::Printf(TEXT("%s?Pass=%s?EncryptionToken=%s"),
			*Match.Address, *Match.Pass, *FMatchService::GetPassOwner(Match.Pass)), TRAVEL_Absolute);
	}
}

void USweepSnipeTravelSubsystem::Abort(const FText& Error)
{
	UE_LOG(LogSweepSnipeTravel, Log, TEXT("No match: %s"), *Error.ToString());
	bSteamPending = false;
	bAwaitingMap = false;
	EndLoading();
	FailureMessage = Error; // The menu shows it. From an invite accepted during a match, it's there when the player leaves.
}

bool USweepSnipeTravelSubsystem::CanInvite() const
{
	return Steam.IsValid() && Steam->IsAvailable() && Steam->GetLobbyId() != 0;
}

TArray<FSteamFriend> USweepSnipeTravelSubsystem::GetOnlineSteamFriends() const
{
	return Steam.IsValid() ? Steam->GetOnlineFriends() : TArray<FSteamFriend>();
}

bool USweepSnipeTravelSubsystem::InviteSteamFriend(uint64 FriendId) const
{
	return CanInvite() && Steam->Invite(FriendId);
}

void USweepSnipeTravelSubsystem::CancelJoin()
{
	if (!IsConnecting())
	{
		return;
	}
	UE_LOG(LogSweepSnipeTravel, Log, TEXT("Join cancelled"));
	MatchService.Cancel();
	GEngine->CancelPending(GetWorld());
	Steam->Leave();
	JoinCode.Reset();
	bSteamPending = false;
	bAwaitingMap = false;
	EndLoading();
}

void USweepSnipeTravelSubsystem::ReturnToMainMenu()
{
	BeginLoading(LOCTEXT("MainMenu", "Main menu"), LOCTEXT("Leaving", "Leaving match"));
	bAwaitingMap = true;
	GetGameInstance()->ReturnToMainMenu();
}

bool USweepSnipeTravelSubsystem::NormalizeAddress(const FString& Input, FString& OutAddress)
{
	const FString Address = Input.TrimStartAndEnd();
	FString Host = Address;
	FString Port;
	if (Address.Split(TEXT(":"), &Host, &Port))
	{
		const int32 PortNumber = Port.IsNumeric() && Port.Len() <= 5 ? FCString::Atoi(*Port) : 0;
		if (PortNumber < 1 || PortNumber > 65535)
		{
			return false;
		}
		Port = FString::FromInt(PortNumber);
	}
	else
	{
		Port = FString::FromInt(FURL::UrlConfig.DefaultPort);
	}
	// Letters, digits, dots and dashes only: anything else could be read as a map name or a travel option.
	if (Host.IsEmpty())
	{
		return false;
	}
	for (const TCHAR Char : Host)
	{
		if (!FChar::IsAlnum(Char) && Char != TEXT('.') && Char != TEXT('-'))
		{
			return false;
		}
	}
	OutAddress = Host + TEXT(":") + Port;
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Engine events

void USweepSnipeTravelSubsystem::HandleSeamlessTravel(UWorld* World, const FString& MapName)
{
	if (!World || World->GetGameInstance() != GetGameInstance())
	{
		return;
	}
	const ASweepSnipeGameState* State = World->GetGameState<ASweepSnipeGameState>();
	if (!bLoading && State && State->IsInLobby())
	{
		return; // SLobby covers it.
	}
	bAwaitingMap = true;
	BeginLoading(GetMapTitle(MapName), LOCTEXT("Loading", "Loading"));
}

void USweepSnipeTravelSubsystem::HandlePreLoadMap(const FWorldContext& Context, const FString& MapName)
{
	if (Context.OwningGameInstance != GetGameInstance())
	{
		return;
	}
	bAwaitingMap = true;
	BeginLoading(GetMapTitle(MapName), LOCTEXT("Loading", "Loading"));
}

void USweepSnipeTravelSubsystem::HandlePostLoadMap(UWorld* World)
{
	if (!World || World->GetGameInstance() != GetGameInstance())
	{
		return;
	}
	bAwaitingMap = false;
	MapLoadedTime = FPlatformTime::Seconds();
	ReadyFrames = 0;
	LoadingStatus = World->GetNetMode() == NM_Client ? LOCTEXT("EnteringMatch", "Entering match") : LOCTEXT("Starting", "Starting");
	if (World->GetNetMode() != NM_Client)
	{
		JoinCode.Reset(); // Back in the menu.
		Steam->Leave();
	}
}

void USweepSnipeTravelSubsystem::HandlePrepareMovie()
{
	if (!bLoading)
	{
		return;
	}
	// Runs on the movie player's thread: a widget of its own, with fixed text and no UObjects.
	FLoadingScreenAttributes Attributes;
	Attributes.bAutoCompleteWhenLoadingCompletes = true;
	Attributes.bMoviesAreSkippable = false;
	Attributes.WidgetLoadingScreen = SNew(SLoadingScreen).Title(LoadingTitle).Status(LoadingStatus);
	GetMoviePlayer()->SetupLoadingScreen(Attributes);

	// The same scale as the viewport's widgets, so nothing jumps when one screen hands over to the other.
	FVector2D Size = FVector2D::ZeroVector;
	if (const UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient())
	{
		Viewport->GetViewportSize(Size);
	}
	if (Size.X > 0.0 && Size.Y > 0.0)
	{
		GetMoviePlayer()->SetViewportDPIScale(GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(int32(Size.X), int32(Size.Y))));
	}
}

void USweepSnipeTravelSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type Type, const FString& Error)
{
	// While connecting there's no world yet, only the pending game's driver.
	const FWorldContext* Context = GetGameInstance()->GetWorldContext();
	const bool bPending = Context && Context->PendingNetGame && NetDriver && Context->PendingNetGame->NetDriver == NetDriver;
	if (!bPending && (!World || World != GetWorld()))
	{
		return;
	}
	UE_LOG(LogSweepSnipeTravel, Log, TEXT("Network failure %s: %s"), ENetworkFailure::ToString(Type), *Error);

	switch (Type)
	{
	case ENetworkFailure::ConnectionTimeout:
		SetFailure(bPending ? LOCTEXT("NoAnswer", "The server didn't answer.") : LOCTEXT("TimedOut", "The connection to the server timed out."));
		break;
	case ENetworkFailure::OutdatedClient:
	case ENetworkFailure::OutdatedServer:
		SetFailure(LOCTEXT("VersionMismatch", "The server is running a different version of the game."));
		break;
	case ENetworkFailure::ConnectionLost:
		SetFailure(LOCTEXT("ConnectionLost", "The connection to the match was lost."));
		break;
	default: // Refused by the server, which says why.
		SetFailure(Error.IsEmpty() ? LOCTEXT("JoinFailed", "Couldn't join the match.") : FText::FromString(Error));
		break;
	}
}

void USweepSnipeTravelSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error)
{
	if (!World || World->GetGameInstance() != GetGameInstance())
	{
		return;
	}
	UE_LOG(LogSweepSnipeTravel, Warning, TEXT("Travel failure %s: %s"), ETravelFailure::ToString(Type), *Error);
	SetFailure(Error.IsEmpty() ? LOCTEXT("LoadFailed", "Couldn't load the level.") : FText::FromString(Error));
}

void USweepSnipeTravelSubsystem::SetFailure(const FText& Message)
{
	// One failure often sets off others; the first is the reason. The engine now travels to the default map, the menu.
	if (FailureMessage.IsEmpty())
	{
		FailureMessage = Message;
	}
	BeginLoading(LOCTEXT("MainMenu", "Main menu"), LOCTEXT("Returning", "Returning to the menu"));
}

FText USweepSnipeTravelSubsystem::TakeFailureMessage()
{
	const FText Message = FailureMessage;
	FailureMessage = FText::GetEmpty();
	return Message;
}

// ---------------------------------------------------------------------------------------------------------------------
// Loading screen

void USweepSnipeTravelSubsystem::BeginLoading(const FText& Title, const FText& Status)
{
	Search.Cancel(); // Wherever the player is going, it isn't there.
	LoadingTitle = Title;
	LoadingStatus = Status;
	bFading = false;
	ReadyFrames = 0;
	ShaderWaitStartTime = 0.0;
	if (!bLoading)
	{
		bLoading = true;
		LoadingStartTime = FPlatformTime::Seconds();
		MapLoadedTime = LoadingStartTime;
		UE_LOG(LogSweepSnipeTravel, Log, TEXT("Loading screen up: %s"), *Title.ToString());
	}

	UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
	if (!Screen.IsValid() && Viewport)
	{
		TWeakObjectPtr<USweepSnipeTravelSubsystem> WeakThis(this);
		Screen = SNew(SLoadingScreen)
			.Title_Lambda([WeakThis]() { return WeakThis.IsValid() ? WeakThis->LoadingTitle : FText::GetEmpty(); })
			.Status_Lambda([WeakThis]() { return WeakThis.IsValid() ? WeakThis->LoadingStatus : FText::GetEmpty(); })
			.CancelVisibility_Lambda([WeakThis]() { return WeakThis.IsValid() && WeakThis->IsConnecting() ? EVisibility::Visible : EVisibility::Collapsed; })
			.OnCancel_Lambda([WeakThis]()
			{
				if (WeakThis.IsValid())
				{
					WeakThis->CancelJoin();
				}
			});
		Viewport->AddViewportWidgetContent(Screen.ToSharedRef(), LoadingScreenZOrder);
	}
	if (Screen.IsValid())
	{
		Screen->SetRenderOpacity(1.f);
		Screen->SetVisibility(EVisibility::Visible);
	}
}

void USweepSnipeTravelSubsystem::EndLoading()
{
	if (Screen.IsValid())
	{
		if (UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient())
		{
			Viewport->RemoveViewportWidgetContent(Screen.ToSharedRef());
		}
		Screen.Reset();
	}
	if (bLoading)
	{
		UE_LOG(LogSweepSnipeTravel, Log, TEXT("Loading screen down after %.2f s"), FPlatformTime::Seconds() - LoadingStartTime);
	}
	bLoading = false;
	bFading = false;
}

bool USweepSnipeTravelSubsystem::IsConnecting() const
{
	return bSteamPending || MatchService.IsBusy() || HasPendingNetGame();
}

bool USweepSnipeTravelSubsystem::HasPendingNetGame() const
{
	const FWorldContext* Context = GetGameInstance()->GetWorldContext();
	return Context && Context->PendingNetGame;
}

bool USweepSnipeTravelSubsystem::IsWorldReady() const
{
	const UWorld* World = GetWorld();
	const FWorldContext* Context = GetGameInstance()->GetWorldContext();
	if (bAwaitingMap || !World || !Context || Context->PendingNetGame || !Context->TravelURL.IsEmpty() || !World->HasBegunPlay())
	{
		return false;
	}
	const APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController();
	if (!World->GetGameState() || !PC || !PC->HasActorBegunPlay())
	{
		return false;
	}
	// Matches need a pawn; the menu and the lobby have none.
	const ASweepSnipeGameState* State = World->GetGameState<ASweepSnipeGameState>();
	return !PC->IsA<ASweepSnipePlayerController>() || (PC->PlayerState && (PC->GetPawn() || (State && State->IsInLobby())));
}

bool USweepSnipeTravelSubsystem::ShouldWaitForShaders(uint32 NumCompiling, double WaitedSeconds, double MaxSeconds, bool bPlaying)
{
	return NumCompiling > 0 && !bPlaying && WaitedSeconds < MaxSeconds;
}

bool USweepSnipeTravelSubsystem::WaitForShaders(double Now)
{
	const uint32 NumCompiling = PipelineStateCache::NumActivePrecacheRequests();
	if (ShaderWaitStartTime == 0.0)
	{
		ShaderWaitStartTime = Now;
		UE_LOG(LogSweepSnipeTravel, Log, TEXT("The level is ready, with %u shaders left to compile"), NumCompiling);
	}
	const APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController();
	const double Waited = Now - ShaderWaitStartTime;
	const double MaxSeconds = USweepSnipeSettings::Get().LoadingScreenMaxShaderSeconds;
	if (ShouldWaitForShaders(NumCompiling, Waited, MaxSeconds, PC && PC->GetPawn()))
	{
		LoadingStatus = LOCTEXT("Shaders", "Preparing shaders");
		return true;
	}
	if (ReadyFrames == 0 && NumCompiling > 0)
	{
		UE_LOG(LogSweepSnipeTravel, Log, TEXT("Not waiting for the last %u shaders, after %.1f s"), NumCompiling, Waited);
	}
	return false;
}

bool USweepSnipeTravelSubsystem::Tick(float DeltaSeconds)
{
	const double Now = FPlatformTime::Seconds();
	Steam->Tick();
	if (!bLoading)
	{
		// Invites wait for any travel in progress; one that started the game waits for the menu.
		const uint64 Invite = Steam->TakeAcceptedInvite();
		if (Invite != 0 && Invite != Steam->GetLobbyId())
		{
			JoinSteamLobby(Invite);
			return true;
		}
		if (IsConnecting()) // A join that didn't come from the menu (command line or console).
		{
			BeginLoading(LOCTEXT("Joining", "Joining match"), LOCTEXT("ConnectingToServer", "Connecting to the server"));
			bAwaitingMap = true;
		}
		return true;
	}

	if (bFading)
	{
		const float FadeSeconds = USweepSnipeSettings::Get().LoadingScreenFadeSeconds;
		const float Alpha = FadeSeconds > 0.f ? float((Now - FadeStartTime) / FadeSeconds) : 1.f;
		if (Alpha >= 1.f || !Screen.IsValid())
		{
			EndLoading();
		}
		else
		{
			Screen->SetRenderOpacity(1.f - Alpha);
		}
		return true;
	}

	bool bReady = IsWorldReady();
	const UWorld* World = GetWorld();
	if (!bReady && !bAwaitingMap && !IsConnecting() && World && World->HasBegunPlay() && Now - MapLoadedTime > SpawnTimeoutSeconds)
	{
		UE_LOG(LogSweepSnipeTravel, Warning, TEXT("The player still hasn't spawned after %.0f s; showing the level anyway"), SpawnTimeoutSeconds);
		bReady = true;
	}
	else if (bReady && WaitForShaders(Now))
	{
		bReady = false;
	}
	ReadyFrames = bReady ? ReadyFrames + 1 : 0;
	if (ReadyFrames > WarmUpFrames && Now - LoadingStartTime >= USweepSnipeSettings::Get().LoadingScreenMinSeconds)
	{
		bFading = true;
		FadeStartTime = Now;
		if (Screen.IsValid())
		{
			Screen->SetVisibility(EVisibility::HitTestInvisible); // The menu underneath is live from here.
		}
	}
	return true;
}

#undef LOCTEXT_NAMESPACE
