// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeTravelSubsystem.h"
#include "Misc/AutomationTest.h"
#include "Online/JoinCode.h"
#include "Online/MatchService.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SweepSnipeJoinTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

using namespace SweepSnipeJoinTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeJoinAddressTest, "SweepSnipe.Game.JoinAddress", TestFlags)
bool FSweepSnipeJoinAddressTest::RunTest(const FString& Parameters)
{
	auto Normalized = [](const TCHAR* Input)
	{
		FString Address;
		return USweepSnipeTravelSubsystem::NormalizeAddress(Input, Address) ? Address : FString(TEXT("invalid"));
	};
	TestEqual(TEXT("Default port, spaces trimmed"), Normalized(TEXT(" 192.168.1.20 ")), FString(TEXT("192.168.1.20:7777")));
	TestEqual(TEXT("Own port"), Normalized(TEXT("localhost:7778")), FString(TEXT("localhost:7778")));
	for (const TCHAR* Bad : { TEXT(""), TEXT(":7777"), TEXT("host:"), TEXT("host:0"), TEXT("host:99999"), TEXT("a:1:2"), TEXT("/Game/Maps/Drydock"), TEXT("host?listen"), TEXT("two words") })
	{
		TestEqual(FString::Printf(TEXT("Rejects '%s'"), Bad), Normalized(Bad), FString(TEXT("invalid")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeJoinCodeTest, "SweepSnipe.Game.JoinCode", TestFlags)
bool FSweepSnipeJoinCodeTest::RunTest(const FString& Parameters)
{
	FString Code;
	for (const TCHAR* Good : { TEXT("7K3M-Q2XP"), TEXT("7k3mq2xp"), TEXT(" 7K3M q2xp ") })
	{
		Code.Reset();
		TestTrue(FString::Printf(TEXT("Reads '%s'"), Good), SweepSnipe::JoinCode::Normalize(Good, Code) && Code == TEXT("7K3M-Q2XP"));
	}
	for (const TCHAR* Bad : { TEXT(""), TEXT("ABCD"), TEXT("192.168.1.20"), TEXT("localhost"), TEXT("gameserv:7777"), TEXT("7K3M-Q2XP-7K3M"), TEXT("0OI1-0OI1") })
	{
		TestFalse(FString::Printf(TEXT("'%s' isn't a code"), Bad), SweepSnipe::JoinCode::Normalize(Bad, Code));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMatchAnswerTest, "SweepSnipe.Game.MatchServiceAnswer", TestFlags)
bool FSweepSnipeMatchAnswerTest::RunTest(const FString& Parameters)
{
	FMatchInfo Match;
	TestTrue(TEXT("Reads a match"), FMatchService::ParseMatch(TEXT("{\"code\":\"7K3M-Q2XP\",\"address\":\"play.example.com:32768\"}"), Match));
	TestEqual(TEXT("Code"), Match.Code, FString(TEXT("7K3M-Q2XP")));
	TestEqual(TEXT("Address"), Match.Address, FString(TEXT("play.example.com:32768")));
	for (const TCHAR* Bad : { TEXT(""), TEXT("[]"), TEXT("{\"code\":\"7K3M-Q2XP\"}"), TEXT("{\"code\":\"7K3M-Q2XP\",\"address\":\"/Game/Maps/Drydock?listen\"}"), TEXT("<html>") })
	{
		TestFalse(FString::Printf(TEXT("Rejects '%s'"), Bad), FMatchService::ParseMatch(Bad, Match));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
