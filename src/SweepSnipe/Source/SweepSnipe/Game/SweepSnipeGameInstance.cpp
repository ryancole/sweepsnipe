// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeGameInstance.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/PackageName.h"
#include "Online/CrashReports.h"
#include "Replay/SweepSnipeReplayController.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeStart, Log, All);

FString USweepSnipeGameInstance::FindMapProblem(const FString& Name, bool bServer)
{
	const FURL Url(nullptr, *Name, TRAVEL_Absolute);
	if (Name.IsEmpty() || !Url.Host.IsEmpty())
	{
		// The main menu, or someone else's server. Arguments such as LOG=Server.log look like an address too.
		return bServer ? TEXT("A server needs a map: name one on the command line, such as /Game/Maps/Drydock") : FString();
	}
	const FString Package = FPackageName::ObjectPathToPackageName(Url.Map);
	const bool bExists = FPackageName::IsShortPackageName(Package) ? FPackageName::SearchForPackageOnDisk(Package) : FPackageName::DoesPackageExist(Package);
	return bExists ? FString() : FString::Printf(TEXT("There's no map %s"), *Package);
}

void USweepSnipeGameInstance::SetTrafficKey(const FString& Hex)
{
	TrafficKey.SetNumZeroed(Hex.Len() / 2);
	HexToBytes(Hex, TrafficKey.GetData());
}

void USweepSnipeGameInstance::ReceivedNetworkEncryptionAck(const FOnEncryptionKeyResponse& Delegate)
{
	FEncryptionKeyResponse Response(TrafficKey.IsEmpty() ? EEncryptionResponse::Failure : EEncryptionResponse::Success, TEXT("No key for this server"));
	Response.EncryptionData.Key = TrafficKey;
	UE_LOG(LogSweepSnipeStart, Log, TEXT("Traffic with the server: %s"), TrafficKey.IsEmpty() ? TEXT("no key to encrypt it with") : TEXT("encrypted"));
	Delegate.ExecuteIfBound(Response);
}

EEncryptionFailureAction USweepSnipeGameInstance::ReceivedNetworkEncryptionFailure(UNetConnection* Connection)
{
	// Never for a server: should the match's own answer be missing, it takes nobody.
	const bool bClient = Connection && Connection->Driver && !Connection->Driver->IsServer();
	return bClient ? EEncryptionFailureAction::AllowConnection : EEncryptionFailureAction::Default;
}

void USweepSnipeGameInstance::StartGameInstance()
{
	FString Name;
#if !UE_BUILD_SHIPPING || UE_SERVER // The shipping game ignores a map on the command line.
	GetMapOverrideName(FCommandLine::Get(), Name);
#endif
	const FString Problem = FindMapProblem(Name, IsRunningDedicatedServer());
	if (!Problem.IsEmpty())
	{
		// The engine would offer to load a default map instead, or wait for someone to close its message.
		UE_LOG(LogSweepSnipeStart, Error, TEXT("%s"), *Problem);
		GLog->Flush();
		FPlatformMisc::RequestExitWithStatus(true, 1); // At once: a normal exit loses the status, and nothing has started yet.
		return;
	}
	SweepSnipe::NamePlayerInCrashReports();
	Super::StartGameInstance();
#if UE_BUILD_SHIPPING // Others do this themselves.
	if (FString Replay; FParse::Value(FCommandLine::Get(), TEXT("Replay="), Replay))
	{
		ASweepSnipeReplayController::Play(*this, Replay);
	}
#endif
}
