// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/VitalsComponent.h"
#include "Game/SweepSnipeGameState.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Net/UnrealNetwork.h"
#include "Online/StatsService.h"
#include "Replay/MatchReplay.h"
#include "Replay/ReplayDownloads.h"
#include "UI/MatchHistory.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SweepSnipe::Replay;

namespace SweepSnipeReplayTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	FRecordedView View(float Time, const FVector& Eye, float Yaw, float Pitch = 0.f)
	{
		FRecordedView Result;
		Result.Time = Time;
		Result.Eye = Eye;
		Result.Yaw = FRotator::CompressAxisToShort(Yaw);
		Result.Pitch = FRotator::CompressAxisToShort(Pitch);
		return Result;
	}
}

using namespace SweepSnipeReplayTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeReplayPrivacyTest, "SweepSnipe.Replay.Privacy", TestFlags)
bool FSweepSnipeReplayPrivacyTest::RunTest(const FString& Parameters)
{
	UClass* Class = ASweepSnipePlayerState::StaticClass();
	Class->SetUpRuntimeReplicationData();
	const FProperty* UniqueId = FindFProperty<FProperty>(Class, TEXT("UniqueId"));
	TArray<FLifetimeProperty> Properties;
	GetDefault<ASweepSnipePlayerState>()->GetLifetimeReplicatedProps(Properties);
	const FLifetimeProperty* Lifetime = UniqueId ? Properties.FindByPredicate([UniqueId](const FLifetimeProperty& Property) { return Property.RepIndex == UniqueId->RepIndex; }) : nullptr;
	TestTrue(TEXT("Replays have no Steam IDs"), Lifetime && Lifetime->Condition == COND_SkipReplay);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeReplayDownloadTest, "SweepSnipe.Replay.Saving", TestFlags)
bool FSweepSnipeReplayDownloadTest::RunTest(const FString& Parameters)
{
	const FString File = FPaths::AutomationTransientDir() / TEXT("Saved.replay");
	TArray<uint8> Bytes;
	TestTrue(TEXT("Saves"), UReplayDownloads::Save(File, TArray<uint8>{ 1, 2 }) && UReplayDownloads::Save(File, TArray<uint8>{ 3, 4, 5 }));
	TestTrue(TEXT("The last one, whole"), FFileHelper::LoadFileToArray(Bytes, *File) && Bytes == TArray<uint8>{ 3, 4, 5 });
	TestFalse(TEXT("Nothing left over"), FPaths::FileExists(File + TEXT(".part")));
	IFileManager::Get().Delete(*File);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeMatchHistoryTest, "SweepSnipe.Replay.PastMatches", TestFlags)
bool FSweepSnipeMatchHistoryTest::RunTest(const FString& Parameters)
{
	// As the match service answers (its ReplayTests.cs has the same).
	const FString Json = TEXT("{\"matches\":[{\"id\":\"0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c11\",\"endedAt\":\"2026-12-29T00:00:00+00:00\",\"mode\":\"Duel\",\"map\":\"Drydock\",\"seconds\":312,")
		TEXT("\"endedBy\":\"score\",\"won\":true,\"kills\":5,\"opponentKills\":3,\"opponent\":\"Bob\",\"ratingChange\":20,\"replay\":1},")
		TEXT("{\"id\":\"0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c12\",\"endedAt\":\"2026-12-27T00:00:00+00:00\",\"mode\":\"Duel\",\"map\":\"Gone\",\"seconds\":31,")
		TEXT("\"endedBy\":\"leaving\",\"won\":false,\"kills\":0,\"opponentKills\":1}]}");
	FMatchHistory History;
	if (!TestTrue(TEXT("Reads the service's answer"), FStatsService::Parse(Json, History) && History.Matches.Num() == 2))
	{
		return false;
	}
	using namespace SweepSnipe;
	FPastMatch& Won = History.Matches[0];
	const FPastMatch& Left = History.Matches[1];
	const FDateTime Now(2026, 12, 29, 2, 30);
	TestEqual(TEXT("ID"), Won.Id.ToString(EGuidFormats::DigitsWithHyphensLower), FString(TEXT("0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c11")));
	TestEqual(TEXT("Won"), MatchHistory::Title(Won).ToString(), FString(TEXT("Won 5 \u2013 3 against Bob")));
	TestEqual(TEXT("When"), MatchHistory::Detail(Won, Now).ToString(), FString(TEXT("Drydock, 2 hours ago, rating +20")));
	TestEqual(TEXT("Lost"), MatchHistory::Title(Left).ToString(), FString(TEXT("Lost 0 \u2013 1 against someone")));
	TestEqual(TEXT("Left"), MatchHistory::Detail(Left, Now).ToString(), FString(TEXT("Gone, 2 days ago, you left")));
	TestTrue(TEXT("No replay"), MatchHistory::Replay(Left).IsEmpty() && !MatchHistory::WhyNot(Left).IsEmpty());
	Won.ReplayVersion = Version;
	TestTrue(TEXT("One to watch"), MatchHistory::Replay(Won).ToString() == TEXT("Watch") && MatchHistory::WhyNot(Won).IsEmpty());
	Won.ReplayVersion = Version + 1;
	TestTrue(TEXT("One for another version"), MatchHistory::Replay(Won).ToString() != TEXT("Watch") && !MatchHistory::WhyNot(Won).IsEmpty());

	TestTrue(TEXT("No matches"), FStatsService::Parse(TEXT("{\"matches\":[]}"), History) && History.Matches.IsEmpty());
	for (const TCHAR* Nonsense : { TEXT(""), TEXT("{}"), TEXT("{\"matches\":[1]}"), TEXT("{\"matches\":[{\"id\":\"x\"}]}") })
	{
		TestFalse(FString::Printf(TEXT("Refuses %s"), Nonsense), FStatsService::Parse(Nonsense, History));
	}
	FString Link;
	TestTrue(TEXT("A link"), FStatsService::Parse(TEXT("{\"url\":\"https://a/b?sig=c%2Bd\"}"), Link) && Link == TEXT("https://a/b?sig=c%2Bd"));
	TestFalse(TEXT("Not a link"), FStatsService::Parse(TEXT("{\"url\":\"file:///c:/x\"}"), Link));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeReplayKillTest, "SweepSnipe.Replay.Kills", TestFlags)
bool FSweepSnipeReplayKillTest::RunTest(const FString& Parameters)
{
	FKill Kill;
	Kill.Killer = 1;
	Kill.Victim = 0;
	Kill.Weapon = EWeaponKind::Rifle;
	Kill.Highlight = EAnnouncement::NoScope;
	const TOptional<FKill> Same = FKill::FromText(Kill.ToText());
	TestTrue(TEXT("A highlight comes back"), Same && Same->Killer == 1 && Same->Victim == 0 && Same->Weapon == EWeaponKind::Rifle && Same->Highlight == EAnnouncement::NoScope);

	FKill Fall;
	Fall.Victim = 1;
	const TOptional<FKill> SameFall = FKill::FromText(Fall.ToText());
	TestTrue(TEXT("So does a death without a killer"), SameFall && SameFall->Killer == INDEX_NONE && SameFall->Victim == 1 && !SameFall->Highlight);

	for (const TCHAR* Bad : { TEXT(""), TEXT("1,0,1"), TEXT("1,0,x,1"), TEXT("1,0,99,1"), TEXT("1,0,1,99"), TEXT("1,0,-1,1") })
	{
		TestFalse(FString::Printf(TEXT("Not a kill: '%s'"), Bad), FKill::FromText(Bad).IsSet());
	}

	TArray<FKill> Kills;
	for (const float Time : { 10.f, 20.f, 30.f })
	{
		Kills.AddDefaulted_GetRef().Time = Time;
	}
	const auto TimeOf = [](const FKill* Found) { return Found ? Found->Time : -1.f; };
	TestEqual(TEXT("The next"), TimeOf(FindKill(Kills, 10.f, true)), 20.f);
	TestEqual(TEXT("None after the last"), TimeOf(FindKill(Kills, 30.f, true)), -1.f);
	TestEqual(TEXT("The one before"), TimeOf(FindKill(Kills, 30.f, false)), 20.f);
	TestEqual(TEXT("None before the first"), TimeOf(FindKill(Kills, 5.f, false)), -1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeReplaySpeedTest, "SweepSnipe.Replay.Speeds", TestFlags)
bool FSweepSnipeReplaySpeedTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Slower"), StepSpeed(1.f, -1), 0.5f);
	TestEqual(TEXT("Faster"), StepSpeed(1.f, 1), 2.f);
	TestEqual(TEXT("No slower than an eighth"), StepSpeed(0.125f, -1), 0.125f);
	TestEqual(TEXT("No faster than four times"), StepSpeed(4.f, 1), 4.f);
	TestEqual(TEXT("A fraction"), FormatSpeed(0.25f).ToString(), FString(TEXT("1/4x")));
	TestEqual(TEXT("A whole number"), FormatSpeed(2.f).ToString(), FString(TEXT("2x")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeReplayViewTest, "SweepSnipe.Replay.Views", TestFlags)
bool FSweepSnipeReplayViewTest::RunTest(const FString& Parameters)
{
	FViewHistory Views;
	FVector Eye;
	FRotator Aim;
	TestFalse(TEXT("Nothing yet"), Views.At(0.f, Eye, Aim));

	Views.Add(View(1.f, FVector::ZeroVector, 170.f));
	Views.Add(View(1.1f, FVector(50.0, 0.0, 0.0), -170.f));
	TestTrue(TEXT("Has a view"), Views.At(1.05f, Eye, Aim));
	TestEqual(TEXT("Halfway there"), Eye.X, 25.0, 0.1);
	TestEqual(TEXT("Turns the short way round"), FMath::Abs(FRotator::NormalizeAxis(Aim.Yaw)), 180.0, 0.1);
	TestEqual(TEXT("Without rolling"), Aim.Roll, 0.0, 0.001);
	Views.At(5.f, Eye, Aim);
	TestEqual(TEXT("Stops at the last"), Eye.X, 50.0, 0.1);
	Views.At(0.f, Eye, Aim);
	TestEqual(TEXT("And the first"), Eye.X, 0.0, 0.1);

	Views.Add(View(1.15f, FVector(5000.0, 0.0, 0.0), 0.f));
	Views.At(1.12f, Eye, Aim);
	TestEqual(TEXT("Doesn't glide to where they respawn"), Eye.X, 5000.0, 0.1);

	Views.Add(View(0.5f, FVector(7.0, 0.0, 0.0), 0.f));
	Views.At(1.12f, Eye, Aim);
	TestEqual(TEXT("Forgets what was, after going back in time"), Eye.X, 7.0, 0.1);
	return true;
}

#endif
