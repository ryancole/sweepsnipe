// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/DemoNetConnection.h"
#include "Engine/NetConnection.h"
#include "Engine/NetworkDelegates.h"
#include "Game/PlayerPass.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Online/MatchEncryption.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchEncryptionTest, "SweepSnipe.Game.MatchEncryption", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FMatchEncryptionTest::RunTest(const FString& Parameters)
{
	using namespace SweepSnipe;
	const TCHAR* Variable = TEXT("SWEEPSNIPE_PASS_KEY");
	const FString OldKey = FPlatformMisc::GetEnvironmentVariable(Variable);
	const auto OldToken = FNetDelegates::OnReceivedNetworkEncryptionToken;
	const auto OldFailure = FNetDelegates::OnReceivedNetworkEncryptionFailure;
	ON_SCOPE_EXIT
	{
		FPlatformMisc::SetEnvironmentVar(Variable, *OldKey);
		FNetDelegates::OnReceivedNetworkEncryptionToken = OldToken;
		FNetDelegates::OnReceivedNetworkEncryptionFailure = OldFailure;
	};
	MatchEncryption::Start();

	// What the engine does when a player says whose key to use, but for the answer going to the connection.
	FEncryptionKeyResponse Answer;
	auto Ask = [&Answer](UNetConnection* Connection, const TCHAR* Token)
	{
		Answer = FEncryptionKeyResponse();
		FNetDelegates::OnReceivedNetworkEncryptionToken.Execute(Token, FOnEncryptionKeyResponse::CreateWeakLambda(Connection, [&Answer](const FEncryptionKeyResponse& Response) { Answer = Response; }));
		return Answer.Response == EEncryptionResponse::Success;
	};
	// Classes' defaults, as the engine crashes when it cleans up a connection that was never opened.
	UNetConnection* Player = GetMutableDefault<UDemoNetConnection>();
	UNetConnection* Other = GetMutableDefault<USimulatedClientNetConnection>();

	FPlatformMisc::SetEnvironmentVar(Variable, TEXT(""));
	TestFalse(TEXT("No keys without the match's"), Ask(Player, TEXT("11")));
	TestTrue(TEXT("A server for testing takes players who don't encrypt"), FNetDelegates::OnReceivedNetworkEncryptionFailure.Execute(Player) == EEncryptionFailureAction::AllowConnection);

	FPlatformMisc::SetEnvironmentVar(Variable, TEXT("k"));
	TestFalse(TEXT("Others refuse them"), FNetDelegates::OnReceivedNetworkEncryptionFailure.Execute(Player) == EEncryptionFailureAction::AllowConnection);
	TestFalse(TEXT("Not a player"), Ask(Player, TEXT("someone")));
	TestFalse(TEXT("Nobody's yet"), MatchEncryption::IsFrom(Player, TEXT("11")));
	TestTrue(TEXT("A player"), Ask(Player, TEXT("11")));
	TestTrue(TEXT("Gets their own key"), Answer.EncryptionData.Key == PlayerPass::GetTrafficKey(TEXT("11"), TEXT("k")));
	TestTrue(TEXT("Theirs"), MatchEncryption::IsFrom(Player, TEXT("11")));
	TestFalse(TEXT("Someone else's pass"), MatchEncryption::IsFrom(Player, TEXT("22")));
	TestFalse(TEXT("No pass"), MatchEncryption::IsFrom(Player, FString()));
	TestFalse(TEXT("Another connection"), MatchEncryption::IsFrom(Other, TEXT("11")));
	return true;
}

#endif
