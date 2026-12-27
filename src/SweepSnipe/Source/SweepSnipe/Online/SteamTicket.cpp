// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/SteamTicket.h"

#if WITH_SWEEPSNIPE_STEAM

#include "Containers/Queue.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemNames.h"

THIRD_PARTY_INCLUDES_START
#include <steam/steam_api.h>
THIRD_PARTY_INCLUDES_END

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeSteamTicket, Log, All);

struct FSteamTicket::FImpl
{
	struct FAnswer
	{
		HAuthTicket Handle = k_HAuthTicketInvalid;
		EResult Result = k_EResultFail;
		FString Hex;
	};

	FImpl() : Answered(this, &FImpl::OnAnswered) {}

	/** Called on the online subsystem's thread, maybe before Handle is set. Also hears of other tickets. */
	void OnAnswered(GetTicketForWebApiResponse_t* Answer)
	{
		const int32 Num = FMath::Clamp(Answer->m_cubTicket, 0, GetTicketForWebApiResponse_t::k_nCubTicketMaxLength);
		Answers.Enqueue({ Answer->m_hAuthTicket, Answer->m_eResult, BytesToHex(Answer->m_rgubTicket, Num) });
	}
	CCallback<FImpl, GetTicketForWebApiResponse_t> Answered;

	TQueue<FAnswer> Answers;
	HAuthTicket Handle = k_HAuthTicketInvalid;
	bool bDone = false;
};

FSteamTicket::FSteamTicket() : Impl(MakeUnique<FImpl>()) {}

FSteamTicket::~FSteamTicket()
{
	if (Impl->Handle != k_HAuthTicketInvalid && SteamUser())
	{
		SteamUser()->CancelAuthTicket(Impl->Handle);
	}
}

TSharedPtr<FSteamTicket> FSteamTicket::Request(const char* Service)
{
	if (!IOnlineSubsystem::Get(STEAM_SUBSYSTEM) || !SteamUser() || !SteamUser()->BLoggedOn())
	{
		return nullptr;
	}
	const TSharedRef<FSteamTicket> Ticket = MakeShareable(new FSteamTicket());
	Ticket->Impl->Handle = SteamUser()->GetAuthTicketForWebApi(Service);
	Ticket->Impl->bDone = Ticket->Impl->Handle == k_HAuthTicketInvalid;
	return Ticket;
}

bool FSteamTicket::IsDone()
{
	FImpl::FAnswer Answer;
	while (!Impl->bDone && Impl->Answers.Dequeue(Answer))
	{
		if (Answer.Handle == Impl->Handle)
		{
			Impl->bDone = true;
			if (Answer.Result == k_EResultOK)
			{
				Hex = MoveTemp(Answer.Hex);
			}
			UE_LOG(LogSweepSnipeSteamTicket, Log, TEXT("Steam ticket: result %d"), int32(Answer.Result));
		}
	}
	return Impl->bDone;
}

#else // Platforms without Steam.

struct FSteamTicket::FImpl {};

FSteamTicket::FSteamTicket() = default;
FSteamTicket::~FSteamTicket() = default;
TSharedPtr<FSteamTicket> FSteamTicket::Request(const char* Service) { return nullptr; }
bool FSteamTicket::IsDone() { return true; }

#endif
