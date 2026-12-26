// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeTravelSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/NetDriver.h"
#include "Engine/PendingNetGame.h"
#include "Engine/UserInterfaceSettings.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "IPAddress.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "MoviePlayer.h"
#include "Online/JoinCode.h"
#include "Online/SteamLobby.h"
#include "Player/SweepSnipePlayerController.h"
#include "Settings/SweepSnipeSettings.h"
#include "SocketSubsystem.h"
#include "UI/SLoadingScreen.h"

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

	const FName SteamNetDriver(TEXT("/Script/SteamSockets.SteamSocketsNetDriver"));

	FNetDriverDefinition* GameNetDriverDefinition()
	{
		return GEngine->NetDriverDefinitions.FindByPredicate([](const FNetDriverDefinition& Definition) { return Definition.DefName == NAME_GameNetDriver; });
	}

	FText MapTitle(const FString& MapName)
	{
		const FString Package = UWorld::RemovePIEPrefix(FPackageName::ObjectPathToPackageName(MapName));
		if (Package == UWorld::RemovePIEPrefix(FPackageName::ObjectPathToPackageName(GetDefault<USweepSnipeSettings>()->MainMenuMap.ToString())))
		{
			return LOCTEXT("MainMenu", "Main menu");
		}
		for (const FPlayableMap& Map : USweepSnipeSettings::Get().Maps)
		{
			if (Map.Map.GetLongPackageName() == Package)
			{
				return Map.DisplayName;
			}
		}
		return FText::FromString(FPackageName::GetShortName(Package));
	}
}

FString FBotOptions::ToUrlOptions() const
{
	return Count > 0 ? FString::Printf(TEXT("Bots=%d?BotDifficulty=%s"), Count, *StaticEnum<EBotDifficulty>()->GetNameStringByValue(int64(Difficulty))) : FString();
}

bool USweepSnipeTravelSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UGameInstance* GameInstance = Cast<UGameInstance>(Outer);
	return GameInstance && !GameInstance->IsDedicatedServerInstance() && !IsRunningDedicatedServer();
}

void USweepSnipeTravelSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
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
	Steam.Reset();
	UseSteamNetDriver(false);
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

void USweepSnipeTravelSubsystem::PlayOffline(const FSoftObjectPath& Map, const FBotOptions& Bots)
{
	BeginLoading(MapTitle(Map.ToString()), LOCTEXT("Loading", "Loading"));
	bAwaitingMap = true;
	UGameplayStatics::OpenLevel(GetWorld(), Map.GetLongPackageFName(), true, Bots.ToUrlOptions());
}

void USweepSnipeTravelSubsystem::Host(const FSoftObjectPath& Map, bool bThroughSteam, const FBotOptions& Bots)
{
	bAwaitingMap = true;
	if (!bThroughSteam)
	{
		OpenListenServer(Map, Bots);
		return;
	}
	// The lobby comes first; it opens to others once the level is up (UpdateHostInfo).
	BeginLoading(MapTitle(Map.ToString()), LOCTEXT("CreatingMatch", "Creating a Steam match"));
	bSteamPending = true;
	TWeakObjectPtr<USweepSnipeTravelSubsystem> WeakThis(this);
	Steam->Create([WeakThis, Map, Bots](const FText& Error)
	{
		if (!WeakThis.IsValid())
		{
			return;
		}
		if (!Error.IsEmpty())
		{
			WeakThis->AbortSteam(Error);
			return;
		}
		WeakThis->bSteamPending = false;
		WeakThis->UseSteamNetDriver(true);
		WeakThis->OpenListenServer(Map, Bots);
	});
}

void USweepSnipeTravelSubsystem::OpenListenServer(const FSoftObjectPath& Map, const FBotOptions& Bots)
{
	BeginLoading(MapTitle(Map.ToString()), LOCTEXT("Loading", "Loading"));
	UGameplayStatics::OpenLevel(GetWorld(), Map.GetLongPackageFName(), true, Bots.Count > 0 ? TEXT("listen?") + Bots.ToUrlOptions() : FString(TEXT("listen")));
}

bool USweepSnipeTravelSubsystem::Join(const FString& CodeOrAddress, FText& OutError)
{
	uint64 LobbyId = 0;
	if (SweepSnipe::JoinCode::ToLobby(CodeOrAddress, LobbyId))
	{
		if (!IsSteamAvailable())
		{
			OutError = LOCTEXT("CodeNeedsSteam", "Joining with a code needs Steam running and signed in.");
			return false;
		}
		JoinSteamLobby(LobbyId);
		return true;
	}
	FString Url;
	if (!NormalizeAddress(CodeOrAddress, Url))
	{
		OutError = LOCTEXT("BadAddress", "Enter a join code such as 7K3M-Q2XP, or an address such as 192.168.1.20.");
		return false;
	}
	BeginLoading(LOCTEXT("Joining", "Joining match"), FText::Format(LOCTEXT("Connecting", "Connecting to {0}"), FText::FromString(Url)));
	ConnectTo(Url);
	return true;
}

void USweepSnipeTravelSubsystem::JoinSteamLobby(uint64 LobbyId)
{
	BeginLoading(LOCTEXT("Joining", "Joining match"), LOCTEXT("FindingMatch", "Finding the match on Steam"));
	bAwaitingMap = true;
	bSteamPending = true;
	TWeakObjectPtr<USweepSnipeTravelSubsystem> WeakThis(this);
	Steam->Join(LobbyId, [WeakThis](const FText& Error, const FString& Url)
	{
		if (!WeakThis.IsValid())
		{
			return;
		}
		if (!Error.IsEmpty())
		{
			WeakThis->AbortSteam(Error);
			return;
		}
		WeakThis->bSteamPending = false;
		WeakThis->UseSteamNetDriver(true);
		WeakThis->LoadingStatus = LOCTEXT("ConnectingToHost", "Connecting to the host");
		WeakThis->ConnectTo(Url);
	});
}

void USweepSnipeTravelSubsystem::ConnectTo(const FString& Url)
{
	bAwaitingMap = true;
	if (APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController())
	{
		PC->ClientTravel(Url, TRAVEL_Absolute);
	}
}

void USweepSnipeTravelSubsystem::AbortSteam(const FText& Error)
{
	UE_LOG(LogSweepSnipeTravel, Log, TEXT("Steam: %s"), *Error.ToString());
	bSteamPending = false;
	bAwaitingMap = false;
	EndLoading();
	FailureMessage = Error; // The menu shows it. From an invite accepted during a match, it's there when the player leaves.
}

bool USweepSnipeTravelSubsystem::IsSteamAvailable() const
{
	return Steam.IsValid() && Steam->IsAvailable();
}

void USweepSnipeTravelSubsystem::UseSteamNetDriver(bool bSteam)
{
	FNetDriverDefinition* Definition = GEngine ? GameNetDriverDefinition() : nullptr;
	if (!Definition)
	{
		return;
	}
	if (DefaultNetDriver.IsNone())
	{
		DefaultNetDriver = Definition->DriverClassName;
	}
	Definition->DriverClassName = bSteam ? SteamNetDriver : DefaultNetDriver;
}

FText USweepSnipeTravelSubsystem::GetHostInfo() const
{
	if (!JoinCode.IsEmpty())
	{
		return FText::Format(LOCTEXT("HostCode", "Join code {0}"), FText::FromString(JoinCode));
	}
	return HostAddress.IsEmpty() ? FText::GetEmpty() : FText::Format(LOCTEXT("HostAddress", "Opponents join at {0}"), FText::FromString(HostAddress));
}

TArray<FSteamFriend> USweepSnipeTravelSubsystem::GetOnlineSteamFriends() const
{
	return Steam.IsValid() ? Steam->GetOnlineFriends() : TArray<FSteamFriend>();
}

bool USweepSnipeTravelSubsystem::InviteSteamFriend(uint64 FriendId) const
{
	return !JoinCode.IsEmpty() && Steam.IsValid() && Steam->Invite(FriendId);
}

void USweepSnipeTravelSubsystem::CancelJoin()
{
	if (!IsConnecting())
	{
		return;
	}
	UE_LOG(LogSweepSnipeTravel, Log, TEXT("Join cancelled"));
	GEngine->CancelPending(GetWorld());
	Steam->Leave();
	UseSteamNetDriver(false);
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

void USweepSnipeTravelSubsystem::HandlePreLoadMap(const FWorldContext& Context, const FString& MapName)
{
	if (Context.OwningGameInstance != GetGameInstance())
	{
		return;
	}
	HostAddress.Reset();
	JoinCode.Reset();
	bAwaitingMap = true;
	BeginLoading(MapTitle(MapName), LOCTEXT("Loading", "Loading"));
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
	UpdateHostInfo(*World);
	UseSteamNetDriver(false); // It was only for the travel that just finished.
	if (World->GetNetMode() == NM_Standalone)
	{
		Steam->Leave(); // Back in the menu, or playing alone.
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
	case ENetworkFailure::NetDriverAlreadyExists:
	case ENetworkFailure::NetDriverCreateFailure:
	case ENetworkFailure::NetDriverListenFailure:
		SetFailure(LOCTEXT("HostFailed", "Couldn't start hosting. The network port may be in use."));
		return;
	default:
		break;
	}
	if (!bPending && World->GetNetMode() != NM_Client)
	{
		return; // Someone left the match this machine is hosting.
	}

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

void USweepSnipeTravelSubsystem::UpdateHostInfo(const UWorld& World)
{
	HostAddress.Reset();
	JoinCode.Reset();
	UNetDriver* Driver = World.GetNetDriver();
	if (World.GetNetMode() == NM_ListenServer && Driver && Driver->GetClass()->GetClassPathName().ToString() == SteamNetDriver.ToString())
	{
		Steam->Open(World.URL.Port, World.GetMapName());
		JoinCode = SweepSnipe::JoinCode::FromLobby(Steam->GetLobbyId());
		UE_LOG(LogSweepSnipeTravel, Log, TEXT("Hosting %s on Steam, join code %s"), *World.GetMapName(), *JoinCode);
		return;
	}
	if (World.GetNetMode() == NM_ListenServer)
	{
		Steam->Leave(); // If this was meant to be a Steam match, the engine fell back to plain IP.
	}
	ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (World.GetNetMode() != NM_ListenServer || !Sockets)
	{
		return;
	}
	bool bCanBindAll = false;
	const TSharedRef<FInternetAddr> Local = Sockets->GetLocalHostAddr(*GLog, bCanBindAll);
	const TSharedPtr<const FInternetAddr> Bound = Driver ? Driver->GetLocalAddr() : nullptr;
	const int32 Port = Bound.IsValid() && Bound->GetPort() != 0 ? Bound->GetPort() : World.URL.Port;
	HostAddress = FString::Printf(TEXT("%s:%d"), *Local->ToString(false), Port);
	UE_LOG(LogSweepSnipeTravel, Log, TEXT("Hosting %s at %s"), *World.GetMapName(), *HostAddress);
}

// ---------------------------------------------------------------------------------------------------------------------
// Loading screen

void USweepSnipeTravelSubsystem::BeginLoading(const FText& Title, const FText& Status)
{
	LoadingTitle = Title;
	LoadingStatus = Status;
	bFading = false;
	ReadyFrames = 0;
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
	return bSteamPending || HasPendingNetGame();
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
	// Matches need a pawn; the menu has none.
	return !PC->IsA<ASweepSnipePlayerController>() || (PC->GetPawn() && PC->PlayerState);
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
