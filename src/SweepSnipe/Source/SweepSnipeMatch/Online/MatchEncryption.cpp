// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/MatchEncryption.h"
#include "Engine/NetConnection.h"
#include "Engine/NetworkDelegates.h"
#include "Game/PlayerPass.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeEncryption, Log, All);

namespace
{
	/** Whose key each connection uses. Outlives the world, as connections do. */
	TMap<TWeakObjectPtr<const UObject>, FString> Accounts;

	void HandleToken(const FString& Token, const FOnEncryptionKeyResponse& Delegate)
	{
		FEncryptionKeyResponse Response(EEncryptionResponse::Failure, TEXT("No key for that player"));
		Response.EncryptionData.Key = SweepSnipe::PlayerPass::GetTrafficKey(Token, SweepSnipe::PlayerPass::GetKey());
		const UNetConnection* Connection = Cast<UNetConnection>(Delegate.GetUObject()); // The engine doesn't say otherwise.
		if (Connection && !Response.EncryptionData.Key.IsEmpty())
		{
			for (auto It = Accounts.CreateIterator(); It; ++It)
			{
				if (!It.Key().IsValid())
				{
					It.RemoveCurrent();
				}
			}
			Accounts.Add(Connection, Token);
			Response.Response = EEncryptionResponse::Success;
			UE_LOG(LogSweepSnipeEncryption, Log, TEXT("Encrypting the traffic with %s"), *Token);
		}
		Delegate.ExecuteIfBound(Response);
	}

	/** Someone who doesn't encrypt. */
	EEncryptionFailureAction HandleNoToken(UNetConnection*)
	{
		return SweepSnipe::PlayerPass::IsRequired() ? EEncryptionFailureAction::Default : EEncryptionFailureAction::AllowConnection;
	}
}

void SweepSnipe::MatchEncryption::Start()
{
	// Instead of the game instance's, which are for players.
	FNetDelegates::OnReceivedNetworkEncryptionToken.BindStatic(&HandleToken);
	FNetDelegates::OnReceivedNetworkEncryptionFailure.BindStatic(&HandleNoToken);
}

bool SweepSnipe::MatchEncryption::IsFrom(const UPlayer* Connection, const FString& Account)
{
	const FString* Found = Accounts.Find(Connection);
	return Found && !Account.IsEmpty() && *Found == Account;
}
