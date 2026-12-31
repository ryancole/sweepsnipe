// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/SteamLobby.h"

#define LOCTEXT_NAMESPACE "SweepSnipeSteam"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeSteam, Log, All);

#if WITH_SWEEPSNIPE_STEAM

#include "Game/DuelPhase.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "Misc/CommandLine.h"
#include "Misc/NetworkVersion.h"
#include "Misc/Parse.h"
#include "Online/JoinCode.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemNames.h"
#include <atomic>

THIRD_PARTY_INCLUDES_START
#include <steam/steam_api.h>
THIRD_PARTY_INCLUDES_END

namespace
{
	// Lobby data. GameKey tells our lobbies apart from others under a shared app id (480, Valve's test app).
	const char* GameKey = "sweepsnipe";
	const char* VersionKey = "version";
	const char* CodeKey = "code";
	const char* AddressKey = "address";

	/** Above the most players a match takes, so someone turned away by the game doesn't keep an invited player out of the lobby. */
	constexpr int32 MaxLobbyMembers = SweepSnipe::NumTeams * SweepSnipe::MaxTeamSize + 2;

	FString LocalVersion()
	{
		return FString::Printf(TEXT("%u"), FNetworkVersion::GetLocalNetworkVersion());
	}

	FString GetData(CSteamID Lobby, const char* Key)
	{
		return UTF8_TO_TCHAR(SteamMatchmaking()->GetLobbyData(Lobby, Key));
	}

	FText JoinError(uint32 Response)
	{
		switch (Response)
		{
		case k_EChatRoomEnterResponseDoesntExist: return LOCTEXT("NoSuchMatch", "That match doesn't exist any more.");
		case k_EChatRoomEnterResponseFull: return LOCTEXT("MatchFull", "That match is full.");
		case k_EChatRoomEnterResponseNotAllowed: return LOCTEXT("NotAllowed", "That match isn't open to join.");
		default: return LOCTEXT("JoinFailed", "Steam couldn't join that match.");
		}
	}
}

struct FSteamLobby::FImpl
{
	/** A create or join Steam hasn't answered yet. With neither callback set it was abandoned: leave the lobby at once. */
	struct FCall
	{
		SteamAPICall_t Handle = k_uAPICallInvalid;
		bool bCreate = false;
		FOnCreated OnCreated;
		FOnJoined OnJoined;
	};

	FImpl() : JoinRequested(this, &FImpl::OnJoinRequested)
	{
		// Accepting an invite with the game closed starts it with the lobby on the command line.
		uint64 LobbyId = 0;
		FString Value;
		const TCHAR* Option = TEXT("+connect_lobby");
		if (const TCHAR* Found = FCString::Stristr(FCommandLine::Get(), Option))
		{
			Found += FCString::Strlen(Option);
			if (FParse::Token(Found, Value, false))
			{
				LobbyId = FCString::Strtoui64(*Value, nullptr, 10);
			}
		}
		AcceptedInvite = LobbyId;
	}

	/** Called on the online subsystem's thread. */
	void OnJoinRequested(GameLobbyJoinRequested_t* Request);
	CCallback<FImpl, GameLobbyJoinRequested_t> JoinRequested;

	TArray<FCall> Calls;
	std::atomic<uint64> AcceptedInvite = 0;
};

void FSteamLobby::FImpl::OnJoinRequested(GameLobbyJoinRequested_t* Request)
{
	AcceptedInvite = Request->m_steamIDLobby.ConvertToUint64();
}

FSteamLobby::FSteamLobby()
{
	// Starts Steam the first time; null if that fails.
	if (IOnlineSubsystem::Get(STEAM_SUBSYSTEM) && SteamUser() && SteamMatchmaking())
	{
		Impl = MakeUnique<FImpl>();
		UE_LOG(LogSweepSnipeSteam, Log, TEXT("Steam is available"));
	}
	else
	{
		UE_LOG(LogSweepSnipeSteam, Log, TEXT("Steam isn't available; no invites"));
	}
}

FSteamLobby::~FSteamLobby()
{
	Leave();
}

FString FSteamLobby::GetPlayerName()
{
	return IOnlineSubsystem::Get(STEAM_SUBSYSTEM) && SteamFriends() ? FString(UTF8_TO_TCHAR(SteamFriends()->GetPersonaName())) : FString();
}

bool FSteamLobby::IsAvailable() const
{
	return Impl.IsValid() && SteamUser()->BLoggedOn();
}

void FSteamLobby::Create(FOnCreated OnDone)
{
	if (!IsAvailable())
	{
		OnDone(LOCTEXT("NoSteam", "Steam isn't running or isn't signed in."));
		return;
	}
	Leave();
	FImpl::FCall& Call = Impl->Calls.AddDefaulted_GetRef();
	Call.bCreate = true;
	Call.OnCreated = MoveTemp(OnDone);
	Call.Handle = SteamMatchmaking()->CreateLobby(k_ELobbyTypePublic, MaxLobbyMembers);
}

void FSteamLobby::Open(const FMatchInfo& Match)
{
	if (!CurrentLobby || !IsAvailable())
	{
		return;
	}
	ISteamMatchmaking* Matchmaking = SteamMatchmaking();
	const CSteamID Lobby(CurrentLobby);
	auto SetData = [Matchmaking, Lobby](const char* Key, const FString& Value)
	{
		return Matchmaking->SetLobbyData(Lobby, Key, TCHAR_TO_UTF8(*Value));
	};
	const bool bOpened = SetData(GameKey, TEXT("1")) && SetData(VersionKey, LocalVersion()) && SetData(CodeKey, Match.Code)
		&& SetData(AddressKey, Match.Address) && Matchmaking->SetLobbyJoinable(Lobby, true);
	UE_CLOG(!bOpened, LogSweepSnipeSteam, Warning, TEXT("Couldn't open lobby %llu"), CurrentLobby);
	UE_CLOG(bOpened, LogSweepSnipeSteam, Log, TEXT("Lobby %llu is open"), CurrentLobby);
}

void FSteamLobby::Join(uint64 LobbyId, FOnJoined OnDone)
{
	if (!IsAvailable())
	{
		OnDone(LOCTEXT("NoSteam", "Steam isn't running or isn't signed in."), FMatchInfo());
		return;
	}
	FImpl::FCall& Call = Impl->Calls.AddDefaulted_GetRef();
	Call.OnJoined = MoveTemp(OnDone);
	Call.Handle = SteamMatchmaking()->JoinLobby(CSteamID(LobbyId));
}

void FSteamLobby::Leave()
{
	if (!Impl.IsValid())
	{
		return;
	}
	for (FImpl::FCall& Call : Impl->Calls)
	{
		Call.OnCreated = nullptr;
		Call.OnJoined = nullptr;
	}
	LeaveCurrent();
}

void FSteamLobby::LeaveCurrent()
{
	if (CurrentLobby)
	{
		UE_LOG(LogSweepSnipeSteam, Log, TEXT("Leaving lobby %llu"), CurrentLobby);
		SteamMatchmaking()->LeaveLobby(CSteamID(CurrentLobby));
		CurrentLobby = 0;
	}
}

TArray<FSteamFriend> FSteamLobby::GetOnlineFriends() const
{
	TArray<FSteamFriend> Friends;
	if (!IsAvailable())
	{
		return Friends;
	}
	ISteamFriends* Steam = SteamFriends();
	const int32 Count = Steam->GetFriendCount(k_EFriendFlagImmediate);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const CSteamID Id = Steam->GetFriendByIndex(Index, k_EFriendFlagImmediate);
		const EPersonaState State = Steam->GetFriendPersonaState(Id);
		if (State == k_EPersonaStateOffline || State == k_EPersonaStateInvisible)
		{
			continue;
		}
		FSteamFriend& Friend = Friends.AddDefaulted_GetRef();
		Friend.Id = Id.ConvertToUint64();
		Friend.Name = UTF8_TO_TCHAR(Steam->GetFriendPersonaName(Id));
		FriendGameInfo_t Game;
		Friend.bInThisGame = Steam->GetFriendGamePlayed(Id, &Game) && Game.m_gameID.AppID() == SteamUtils()->GetAppID();
	}
	Friends.Sort([](const FSteamFriend& A, const FSteamFriend& B)
	{
		return A.bInThisGame != B.bInThisGame ? A.bInThisGame : A.Name.Compare(B.Name, ESearchCase::IgnoreCase) < 0;
	});
	UE_LOG(LogSweepSnipeSteam, Log, TEXT("%d of %d friends are online"), Friends.Num(), Count);
	return Friends;
}

bool FSteamLobby::Invite(uint64 FriendId) const
{
	return CurrentLobby && IsAvailable() && SteamMatchmaking()->InviteUserToLobby(CSteamID(CurrentLobby), CSteamID(FriendId));
}

uint64 FSteamLobby::TakeAcceptedInvite()
{
	return Impl.IsValid() ? Impl->AcceptedInvite.exchange(0) : 0;
}

void FSteamLobby::Tick()
{
	if (!Impl.IsValid())
	{
		return;
	}
	for (int32 Index = 0; Index < Impl->Calls.Num(); )
	{
		const SteamAPICall_t Handle = Impl->Calls[Index].Handle;
		bool bFailed = Handle == k_uAPICallInvalid;
		if (!bFailed && !SteamUtils()->IsAPICallCompleted(Handle, &bFailed))
		{
			++Index;
			continue;
		}
		// Off the list first: the callbacks below can start or abandon calls.
		const FImpl::FCall Call = MoveTemp(Impl->Calls[Index]);
		Impl->Calls.RemoveAt(Index);

		bool bIoFailure = false;
		if (Call.bCreate)
		{
			LobbyCreated_t Result = {};
			const bool bOk = !bFailed && SteamUtils()->GetAPICallResult(Handle, &Result, sizeof(Result), LobbyCreated_t::k_iCallback, &bIoFailure)
				&& !bIoFailure && Result.m_eResult == k_EResultOK;
			UE_LOG(LogSweepSnipeSteam, Log, TEXT("Create lobby: result %d, lobby %llu"), int32(Result.m_eResult), Result.m_ulSteamIDLobby);
			if (bOk && !Call.OnCreated)
			{
				SteamMatchmaking()->LeaveLobby(CSteamID(Result.m_ulSteamIDLobby));
			}
			else if (bOk)
			{
				CurrentLobby = Result.m_ulSteamIDLobby;
				SteamMatchmaking()->SetLobbyJoinable(CSteamID(CurrentLobby), false);
				Call.OnCreated(FText::GetEmpty());
			}
			else if (Call.OnCreated)
			{
				Call.OnCreated(LOCTEXT("CreateFailed", "Steam couldn't create the match. Check your connection to Steam."));
			}
			continue;
		}

		LobbyEnter_t Result = {};
		const bool bAnswered = !bFailed && SteamUtils()->GetAPICallResult(Handle, &Result, sizeof(Result), LobbyEnter_t::k_iCallback, &bIoFailure) && !bIoFailure;
		const bool bEntered = bAnswered && Result.m_EChatRoomEnterResponse == k_EChatRoomEnterResponseSuccess;
		UE_LOG(LogSweepSnipeSteam, Log, TEXT("Join lobby %llu: answered %d, response %u"), Result.m_ulSteamIDLobby, bAnswered, Result.m_EChatRoomEnterResponse);
		if (!bEntered)
		{
			if (Call.OnJoined)
			{
				Call.OnJoined(JoinError(bAnswered ? Result.m_EChatRoomEnterResponse : uint32(k_EChatRoomEnterResponseError)), FMatchInfo());
			}
			continue;
		}

		const CSteamID Lobby(Result.m_ulSteamIDLobby);
		FMatchInfo Match;
		// Anyone can write lobby data, so it's checked like something that was typed.
		SweepSnipe::JoinCode::Normalize(GetData(Lobby, CodeKey), Match.Code);
		const bool bOurs = !GetData(Lobby, GameKey).IsEmpty() && USweepSnipeTravelSubsystem::NormalizeAddress(GetData(Lobby, AddressKey), Match.Address);
		FText Error;
		if (!bOurs)
		{
			Error = LOCTEXT("NotOurs", "That isn't a Sweep Snipe match, or it has ended.");
		}
		else if (GetData(Lobby, VersionKey) != LocalVersion())
		{
			Error = LOCTEXT("OtherVersion", "That match is running a different version of the game.");
		}
		if (!Call.OnJoined || !Error.IsEmpty())
		{
			if (Lobby.ConvertToUint64() != CurrentLobby)
			{
				SteamMatchmaking()->LeaveLobby(Lobby);
			}
			if (Call.OnJoined)
			{
				Call.OnJoined(Error, FMatchInfo());
			}
			continue;
		}
		if (CurrentLobby != Lobby.ConvertToUint64())
		{
			LeaveCurrent();
		}
		CurrentLobby = Lobby.ConvertToUint64();
		Call.OnJoined(FText::GetEmpty(), Match);
	}
}

#else // Platforms without Steam.

struct FSteamLobby::FImpl {};

FSteamLobby::FSteamLobby() = default;
FSteamLobby::~FSteamLobby() = default;
FString FSteamLobby::GetPlayerName() { return FString(); }
bool FSteamLobby::IsAvailable() const { return false; }
void FSteamLobby::Create(FOnCreated OnDone) { OnDone(LOCTEXT("Unsupported", "Steam isn't supported here.")); }
void FSteamLobby::Open(const FMatchInfo& Match) {}
void FSteamLobby::Join(uint64 LobbyId, FOnJoined OnDone) { OnDone(LOCTEXT("Unsupported", "Steam isn't supported here."), FMatchInfo()); }
void FSteamLobby::Leave() {}
void FSteamLobby::LeaveCurrent() {}
TArray<FSteamFriend> FSteamLobby::GetOnlineFriends() const { return {}; }
bool FSteamLobby::Invite(uint64 FriendId) const { return false; }
uint64 FSteamLobby::TakeAcceptedInvite() { return 0; }
void FSteamLobby::Tick() {}

#endif

#undef LOCTEXT_NAMESPACE
