// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/SweepSnipeTravelSubsystem.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "Misc/AutomationTest.h"
#include "Online/JoinCode.h"
#include "Online/MatchService.h"
#include "Player/SweepSnipeLocalPlayer.h"
#include "Settings/SweepSnipeSettings.h"
#include "UI/SJoinCodeBox.h"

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShaderWaitTest, "SweepSnipe.Game.ShaderWait", TestFlags)
bool FShaderWaitTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Waits while shaders compile"), USweepSnipeTravelSubsystem::ShouldWaitForShaders(3, 5.0, 20.0, false));
	TestFalse(TEXT("Not once they're done"), USweepSnipeTravelSubsystem::ShouldWaitForShaders(0, 5.0, 20.0, false));
	TestFalse(TEXT("Not past the limit"), USweepSnipeTravelSubsystem::ShouldWaitForShaders(3, 20.0, 20.0, false));
	TestFalse(TEXT("Not with a limit of 0"), USweepSnipeTravelSubsystem::ShouldWaitForShaders(3, 0.0, 0.0, false));
	TestFalse(TEXT("Not when the player is already in a match"), USweepSnipeTravelSubsystem::ShouldWaitForShaders(3, 5.0, 20.0, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJoinCodeBoxTest, "SweepSnipe.Game.JoinCodeBox", TestFlags)
bool FJoinCodeBoxTest::RunTest(const FString& Parameters)
{
	const TSharedRef<SJoinCodeBox> Box = SNew(SJoinCodeBox);
	TFunction<TSharedPtr<SWidget>(const TSharedRef<SWidget>&)> Find = [&Find](const TSharedRef<SWidget>& Widget) -> TSharedPtr<SWidget>
	{
		if (Widget->GetType() == TEXT("SEditableText"))
		{
			return Widget;
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Index < Children->Num(); ++Index)
		{
			if (const TSharedPtr<SWidget> Found = Find(Children->GetChildAt(Index)))
			{
				return Found;
			}
		}
		return nullptr;
	};
	const TSharedPtr<SWidget> Text = Find(Box);
	if (!TestTrue(TEXT("Has a text"), Text.IsValid()))
	{
		return false;
	}
	auto Type = [&Text](const TCHAR* Typed)
	{
		for (; *Typed; ++Typed)
		{
			Text->OnKeyChar(FGeometry(), FCharacterEvent(*Typed, FModifierKeysState(), 0u, false));
		}
	};
	Type(TEXT("7k3m-xp"));
	TestTrue(TEXT("Types capitals"), Box->GetText().ToString().Equals(TEXT("7K3M-XP"), ESearchCase::CaseSensitive));
	Box->GoTo(FTextLocation(0, 5));
	Type(TEXT("q2"));
	TestTrue(TEXT("Also in the middle, where the cursor stays"), Box->GetText().ToString().Equals(TEXT("7K3M-Q2XP"), ESearchCase::CaseSensitive));
	Box->SetText(INVTEXT("abcd-efgh"));
	TestTrue(TEXT("Not only typed ones"), Box->GetText().ToString().Equals(TEXT("ABCD-EFGH"), ESearchCase::CaseSensitive));
	const TSharedRef<SJoinCodeBox> Filled = SNew(SJoinCodeBox).Code(TEXT("abcd-efgh"));
	TestTrue(TEXT("The last one joined"), Filled->GetText().ToString().Equals(TEXT("ABCD-EFGH"), ESearchCase::CaseSensitive));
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipePlayerNameTest, "SweepSnipe.Game.PlayerName", TestFlags)
bool FSweepSnipePlayerNameTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("The engine uses our local player"), GEngine && GEngine->LocalPlayerClass && GEngine->LocalPlayerClass->IsChildOf<USweepSnipeLocalPlayer>());
	TestEqual(TEXT("Without Steam, which tests run without"), GetDefault<USweepSnipeLocalPlayer>()->GetNickname(), FString(TEXT("Player")));
	auto Clean = [](const TCHAR* Name) { return USweepSnipeLocalPlayer::CleanName(Name); };
	TestEqual(TEXT("Leaves names alone"), Clean(TEXT("J\u00F6rg =[42]= \u732B")), FString(TEXT("J\u00F6rg =[42]= \u732B")));
	TestEqual(TEXT("Can't add options to the URL"), Clean(TEXT(" a?Bots=9#b\n ")), FString(TEXT("aBots=9b")));
	TestEqual(TEXT("Fits what the server keeps"), Clean(TEXT("1234567890123456789012345")), FString(TEXT("12345678901234567890")));
	TestEqual(TEXT("Doesn't cut an emoji in half"), Clean(TEXT("1234567890123456789\xD83D\xDE00")), FString(TEXT("1234567890123456789")));
	TestEqual(TEXT("Nothing left"), Clean(TEXT(" ?? ")), FString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMatchAnswerTest, "SweepSnipe.Game.MatchServiceAnswer", TestFlags)
bool FSweepSnipeMatchAnswerTest::RunTest(const FString& Parameters)
{
	FMatchInfo Match;
	TestTrue(TEXT("Reads a match"), FMatchService::ParseMatch(TEXT("{\"code\":\"7K3M-Q2XP\",\"status\":\"ready\",\"address\":\"play.example.com:32768\"}"), Match) == EMatchStatus::Ready);
	TestEqual(TEXT("Code"), Match.Code, FString(TEXT("7K3M-Q2XP")));
	TestEqual(TEXT("Address"), Match.Address, FString(TEXT("play.example.com:32768")));
	for (const TCHAR* Bad : { TEXT(""), TEXT("[]"), TEXT("{\"code\":\"7K3M-Q2XP\"}"), TEXT("{\"code\":\"7K3M-Q2XP\",\"address\":\"/Game/Maps/Drydock?listen\"}"), TEXT("<html>") })
	{
		TestTrue(FString::Printf(TEXT("Rejects '%s'"), Bad), FMatchService::ParseMatch(Bad, Match) == EMatchStatus::Invalid);
	}
	TestTrue(TEXT("Starting"), FMatchService::ParseMatch(TEXT("{\"code\":\"7K3M-Q2XP\",\"status\":\"starting\"}"), Match) == EMatchStatus::Starting);
	TestTrue(TEXT("Failed"), FMatchService::ParseMatch(TEXT("{\"code\":\"7K3M-Q2XP\",\"status\":\"failed\"}"), Match) == EMatchStatus::Failed);

	// Packaged games' own address, which nothing else here uses. An unquoted // in the config would cut it short.
	const FString& Url = USweepSnipeSettings::Get().MatchServiceUrl;
	TestTrue(FString::Printf(TEXT("'%s' is a whole address"), *Url), Url.StartsWith(TEXT("https://")) && FGenericPlatformHttp::GetUrlDomain(Url).Contains(TEXT(".")));

	for (const TCHAR* Private : { TEXT("https://play.example.com"), TEXT("http://127.0.0.1:8080"), TEXT("http://localhost:8080") })
	{
		TestTrue(FString::Printf(TEXT("Tickets can go to %s"), Private), FMatchService::IsPrivate(Private));
	}
	for (const TCHAR* Open : { TEXT("http://play.example.com"), TEXT("http://192.168.1.20:8080"), TEXT("http://127.0.0.1.example.com") })
	{
		TestFalse(FString::Printf(TEXT("Tickets can't go to %s"), Open), FMatchService::IsPrivate(Open));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
