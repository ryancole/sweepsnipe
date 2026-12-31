// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/VitalsComponent.h"
#include "Game/SweepSnipeGameState.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Net/UnrealNetwork.h"
#include "Online/StatsService.h"
#include "Player/SweepSnipeCharacter.h"
#include "Replay/MatchReplay.h"
#include "Replay/ReplayDownloads.h"
#include "Replay/VideoExport.h"
#include "UI/MatchHistory.h"
#include "Weapons/GrenadeComponent.h"
#include "Weapons/RocketLauncherComponent.h"
#include "Weapons/SniperRifleComponent.h"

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeReplayOnlyTest, "SweepSnipe.Replay.OnlyInReplays", TestFlags)
bool FSweepSnipeReplayOnlyTest::RunTest(const FString& Parameters)
{
	// In a match it would tell players about each other.
	const TPair<UClass*, const TCHAR*> Recorded[] = {
		{ ASweepSnipeCharacter::StaticClass(), TEXT("RecordedView") }, { USniperRifleComponent::StaticClass(), TEXT("RecordedShot") },
		{ ASweepSnipePlayerState::StaticClass(), TEXT("RecordedAnnouncement") },
		{ UGrenadeComponent::StaticClass(), TEXT("PickedUpTime") }, { URocketLauncherComponent::StaticClass(), TEXT("PickedUpTime") },
	};
	for (const TPair<UClass*, const TCHAR*>& Pair : Recorded)
	{
		Pair.Key->SetUpRuntimeReplicationData();
		const FProperty* Property = FindFProperty<FProperty>(Pair.Key, Pair.Value);
		TArray<FLifetimeProperty> Properties;
		Pair.Key->GetDefaultObject()->GetLifetimeReplicatedProps(Properties);
		const FLifetimeProperty* Lifetime = Property ? Properties.FindByPredicate([Property](const FLifetimeProperty& Other) { return Other.RepIndex == Property->RepIndex; }) : nullptr;
		TestTrue(FString::Printf(TEXT("Players don't get %s of %s"), Pair.Value, *Pair.Key->GetName()), Lifetime && Lifetime->Condition == COND_ReplayOnly);
	}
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
	FPastMatch Teams = Won;
	Teams.TeamKills = 20;
	Teams.OpponentKills = 13;
	Teams.TeamSize = 4;
	Teams.Opponents = 3;
	TestEqual(TEXT("With teammates"), MatchHistory::Title(Teams).ToString(), FString(TEXT("Won 20 \u2013 13, 4 against 3")));
	TestTrue(TEXT("Own kills"), MatchHistory::Detail(Teams, Now).ToString().Contains(TEXT("5 kills")));
	TestTrue(TEXT("No replay"), MatchHistory::Replay(Left.ReplayVersion).IsEmpty() && !MatchHistory::WhyNot(Left.ReplayVersion).IsEmpty());
	Won.ReplayVersion = Version;
	TestTrue(TEXT("One to watch"), MatchHistory::Replay(Won.ReplayVersion).ToString() == TEXT("Watch") && MatchHistory::WhyNot(Won.ReplayVersion).IsEmpty());
	Won.ReplayVersion = Version + 1;
	TestTrue(TEXT("One for another version"), MatchHistory::Replay(Won.ReplayVersion).ToString() != TEXT("Watch") && !MatchHistory::WhyNot(Won.ReplayVersion).IsEmpty());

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeClipTest, "SweepSnipe.Replay.Clips", TestFlags)
bool FSweepSnipeClipTest::RunTest(const FString& Parameters)
{
	FClip Clip;
	TestTrue(TEXT("None at first"), Clip.IsEmpty());
	Clip.SetEnd(20.f, 100.f);
	TestTrue(TEXT("An end alone takes what's before it"), Clip.Start == 12.f && Clip.End == 20.f);
	Clip.SetStart(15.f, 100.f);
	TestTrue(TEXT("A start leaves the end"), Clip.Start == 15.f && Clip.End == 20.f);
	Clip.SetStart(50.f, 100.f);
	TestTrue(TEXT("Unless it's past it"), Clip.Start == 50.f && Clip.End == 58.f);
	Clip.SetStart(99.9f, 100.f);
	TestTrue(TEXT("Never too short, nor past the end"), Clip.Start == 99.f && Clip.End == 100.f);
	Clip.SetStart(5.f, 100.f);
	TestTrue(TEXT("Never too long"), Clip.Start == 5.f && Clip.End == 65.f);
	Clip.SetEnd(90.f, 100.f);
	TestTrue(TEXT("From either end"), Clip.Start == 30.f && Clip.End == 90.f);

	// The match service's tests have the same (ReplayTests.cs).
	Clip.Id = FGuid(TEXT("0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c12"));
	Clip.Match = FGuid(TEXT("0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c11"));
	Clip.Start = 61.f;
	Clip.End = 69.f;
	Clip.Label = TEXT("NoScope");
	TestEqual(TEXT("What the service is told"), FStatsService::MakeBody(Clip), FString(TEXT("{\"id\":\"0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c12\",\"match\":\"0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c11\",\"start\":61000,\"end\":69000,\"camera\":\"eyes:0\",\"label\":\"NoScope\"}")));
	FSavedClips Saved;
	const FString Json = TEXT("{\"clips\":[{\"id\":\"0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c12\",\"match\":\"0f8b1c62-5a55-4c0e-9a51-6b1f5d9a7c11\",\"start\":61000,\"end\":69000,\"camera\":\"behind:1\",\"label\":\"NoScope\",\"map\":\"Drydock\",\"replay\":1,\"createdAt\":\"2026-12-29T00:00:00+00:00\"}]}");
	if (TestTrue(TEXT("Reads its answer"), FStatsService::Parse(Json, Saved) && Saved.Clips.Num() == 1))
	{
		const FSavedClip& Read = Saved.Clips[0];
		TestTrue(TEXT("The clip"), Read.Clip.Match == Clip.Match && Read.Clip.Start == 61.f && Read.Clip.End == 69.f && Read.Clip.Camera == EReplayCamera::Behind && Read.Clip.Slot == 1);
		TestEqual(TEXT("Title"), SweepSnipe::MatchHistory::Title(Read).ToString(), FString(TEXT("No scope, Drydock")));
		TestEqual(TEXT("Detail"), SweepSnipe::MatchHistory::Detail(Read, FDateTime(2026, 12, 29, 2, 0)).ToString(), FString(TEXT("8 s, saved 2 hours ago")));
	}
	TestTrue(TEXT("No clips"), FStatsService::Parse(TEXT("{\"clips\":[]}"), Saved) && Saved.Clips.IsEmpty());
	TestFalse(TEXT("Refuses nonsense"), FStatsService::Parse(TEXT("{\"clips\":[{}]}"), Saved));

	// A camera's path, as long as they get.
	Clip.Camera = EReplayCamera::Free;
	for (int32 Index = 0; Index < FClip::MaxPoints; ++Index)
	{
		Clip.Points.Add({ 3000.f + Index, FVector(-12345.6, 23456.7, -3456.0), FRotator(-45.25, -179.5, 0.0) });
	}
	const FString Text = Clip.CameraToText();
	TestTrue(FString::Printf(TEXT("Fits the service: %d"), Text.Len()), Text.Len() <= 3000 && FStatsService::MakeBody(Clip).Len() < 4096);
	FClip Same;
	TestTrue(TEXT("Comes back"), Same.CameraFromText(Text) && Same.Camera == EReplayCamera::Free && Same.Points.Num() == FClip::MaxPoints
		&& Same.Points[1].Time == 3001.f && Same.Points[1].Location.Equals(FVector(-12346.0, 23457.0, -3456.0)) && FMath::IsNearlyEqual(Same.Points[1].Rotation.Yaw, -179.5, 0.06));
	for (const TCHAR* Nonsense : { TEXT(""), TEXT("eyes"), TEXT("eyes:100"), TEXT("nose:1"), TEXT("path:"), TEXT("path:1,2,3"), TEXT("path:1,2,3,4,5,x"), TEXT("path:5,0,0,0,0,0;5,0,0,0,0,0") })
	{
		TestFalse(FString::Printf(TEXT("Refuses %s"), Nonsense), Same.CameraFromText(Nonsense));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipePathTest, "SweepSnipe.Replay.CameraPath", TestFlags)
bool FSweepSnipePathTest::RunTest(const FString& Parameters)
{
	FVector Location;
	FRotator Rotation;
	TestFalse(TEXT("Nowhere without points"), SamplePath({}, 1.f, Location, Rotation));
	const TArray<FCameraPoint> Points = { { 1.f, FVector(0, 0, 0), FRotator(0, 170, 0) }, { 2.f, FVector(100, 0, 0), FRotator(0, -170, 0) }, { 4.f, FVector(100, 300, 0), FRotator(-30, -170, 0) } };
	SamplePath(Points, 0.f, Location, Rotation);
	TestTrue(TEXT("Waits at the first"), Location.IsNearlyZero());
	SamplePath(Points, 9.f, Location, Rotation);
	TestTrue(TEXT("Stays at the last"), Location.Equals(FVector(100, 300, 0)) && Rotation.Equals(FRotator(-30, -170, 0), 0.01));
	SamplePath(Points, 2.f, Location, Rotation);
	TestTrue(TEXT("Goes through each"), Location.Equals(FVector(100, 0, 0), 0.01));
	SamplePath(Points, 1.5f, Location, Rotation);
	TestTrue(TEXT("Turns the short way"), FMath::Abs(FRotator::NormalizeAxis(Rotation.Yaw - 180.0)) < 0.1);
	// Smooth: no step is much unlike the one before.
	FVector Last, Step = FVector::ZeroVector;
	double Worst = 0.0;
	SamplePath(Points, 1.f, Last, Rotation);
	for (float Time = 1.f + 1.f / 60.f; Time < 4.f; Time += 1.f / 60.f)
	{
		SamplePath(Points, Time, Location, Rotation);
		Worst = FMath::Max(Worst, (Location - Last - Step).Size());
		Step = Location - Last;
		Last = Location;
	}
	TestTrue(FString::Printf(TEXT("Smooth: %.3f"), Worst), Worst < 0.5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeSuggestTest, "SweepSnipe.Replay.Highlights", TestFlags)
bool FSweepSnipeSuggestTest::RunTest(const FString& Parameters)
{
	const auto Kill = [](float Time, int32 Killer, TOptional<EAnnouncement> Highlight = {})
	{
		FKill Result;
		Result.Time = Time;
		Result.Killer = Killer;
		Result.Victim = 1 - Killer;
		Result.Weapon = EWeaponKind::Rifle;
		Result.Highlight = Highlight;
		return Result;
	};
	TestTrue(TEXT("None without kills"), SuggestClips({}, 0, 100.f).IsEmpty());
	TArray<FKill> Kills = { Kill(2.f, 0), Kill(20.f, 1, EAnnouncement::NoScope), Kill(40.f, 0, EAnnouncement::Headshot), Kill(46.f, 0, EAnnouncement::NoScope), Kill(99.f, 0) };
	TArray<FClip> Clips = SuggestClips(Kills, 0, 100.f);
	if (!TestEqual(TEXT("Own kills, those close together in one"), Clips.Num(), 3))
	{
		return false;
	}
	TestTrue(TEXT("Not before the beginning"), Clips[0].Start == 0.f && Clips[0].End == 5.f && Clips[0].Label == TEXT("Rifle"));
	TestTrue(TEXT("Both kills"), Clips[1].Start == 35.f && Clips[1].End == 49.f && Clips[1].Label == TEXT("NoScope"));
	TestTrue(TEXT("Not past the end"), Clips[2].Start == 94.f && Clips[2].End == 100.f);
	TestTrue(TEXT("Through their eyes"), Clips[1].Camera == EReplayCamera::Eyes && Clips[1].Slot == 0);

	Kills.Reset();
	for (int32 Index = 0; Index < 9; ++Index)
	{
		Kills.Add(Kill(10.f + 20.f * Index, 1, Index % 2 ? TOptional<EAnnouncement>(EAnnouncement::LongShot) : TOptional<EAnnouncement>()));
	}
	Clips = SuggestClips(Kills, 1, 300.f);
	TestTrue(TEXT("Only the best, in order"), Clips.Num() == 5 && Clips[0].Start == 5.f && Clips[1].Start == 25.f && Clips[2].Start == 65.f && Clips[4].Start == 145.f);

	Kills.Reset();
	for (int32 Index = 0; Index < 30; ++Index)
	{
		Kills.Add(Kill(10.f + 4.f * Index, 0));
	}
	for (const FClip& Clip : SuggestClips(Kills, 0, 300.f))
	{
		TestTrue(TEXT("Never too long"), Clip.End - Clip.Start <= FClip::MaxSeconds);
	}
	TestEqual(TEXT("A name for no kills"), LabelFor(Kills, 0, 200.f, 210.f), FString());
	TestEqual(TEXT("Which is"), FKill::LabelText(FString()).ToString(), FString(TEXT("Clip")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeVideoTest, "SweepSnipe.Replay.Video", TestFlags)
bool FSweepSnipeVideoTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Up to 1080 lines, of even sizes"), FVideoExport::FitSize({ 3840, 2160 }) == FIntPoint(1920, 1080) && FVideoExport::FitSize({ 1281, 721 }) == FIntPoint(1280, 720)
		&& FVideoExport::FitSize({ 1920, 1080 }) == FIntPoint(1920, 1080) && FVideoExport::FitSize({ 5120, 1440 }).X == 3840);

	int64 Last = -1;
	int32 Uneven = 0;
	for (int32 Picture = 0; Picture < 600; ++Picture) // Each up to 8 ms early or late.
	{
		const int64 Next = FVideoExport::PickFrame(Picture / 60.0 + 0.008 * FMath::Sin(Picture * 1.7), Last);
		Uneven += Next != Last + 1;
		Last = Next;
	}
	TestTrue(FString::Printf(TEXT("Every picture once at the video's rate: %d uneven, up to %lld"), Uneven, Last), Uneven <= 2 && FMath::Abs(Last - 599) <= 2);
	Last = -1;
	int32 Used = 0;
	for (int32 Picture = 0; Picture < 1440; ++Picture)
	{
		const int64 Next = FVideoExport::PickFrame(Picture / 144.0, Last);
		Used += Next != Last;
		Last = Next;
	}
	TestTrue(FString::Printf(TEXT("Leaves some out if there are too many: %d"), Used), FMath::Abs(Used - 600) <= 3 && FMath::Abs(Last - 599) <= 2);
	Last = -1;
	for (int32 Picture = 0; Picture < 200; ++Picture)
	{
		Last = FVideoExport::PickFrame(Picture / 20.0, Last);
	}
	TestTrue(TEXT("And keeps time with too few"), FMath::Abs(Last - 597) <= 3);

	const float Mono[] = { 0.5f, -2.f };
	TestTrue(TEXT("Mono to both sides, never too loud"), FVideoExport::ToStereo(Mono, 1) == TArray<int16>{ 16383, 16383, -32767, -32767 });
	const float Surround[] = { 0.1f, 0.2f, 0.f, 1.f, 0.f, 0.f };
	TestTrue(TEXT("Surround without the bass channel"), FVideoExport::ToStereo(Surround, 6) == TArray<int16>{ 3276, 6553 });

#if PLATFORM_WINDOWS
	if (!FVideoWriter::IsSupported())
	{
		AddInfo(TEXT("This Windows has no Media Foundation"));
		return true;
	}
	FVideoWriter::FFormat Format;
	Format.Size = FIntPoint(320, 180);
	Format.SampleRate = 48000;
	const FString File = FPaths::AutomationTransientDir() / TEXT("Test.mp4");
	for (const bool bCancel : { false, true })
	{
		FVideoWriter Writer(File, Format);
		for (int64 Frame = 0; Frame < 60; ++Frame)
		{
			TArray<uint8> Pixels;
			Pixels.Init(uint8(Frame * 4), Format.Size.X * Format.Size.Y * 4);
			Writer.AddFrame(MoveTemp(Pixels), Frame);
			TArray<int16> Samples;
			Samples.SetNumZeroed(1600);
			Writer.AddSound(MoveTemp(Samples));
		}
		bCancel ? Writer.Cancel() : Writer.Finish();
		for (double Deadline = FPlatformTime::Seconds() + 20.0; !Writer.IsDone() && FPlatformTime::Seconds() < Deadline;)
		{
			FPlatformProcess::Sleep(0.01f);
		}
		TestEqual(TEXT("Writes a file, unless it's cancelled"), Writer.HasSucceeded(), !bCancel);
		TestEqual(TEXT("There"), IFileManager::Get().FileSize(*File) > 1000, !bCancel);
	}
#endif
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
