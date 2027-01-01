// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/VitalsComponent.h"
#include "Engine/DemoNetDriver.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/SweepSnipeGameState.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NetworkReplayStreaming.h"
#include "Player/SweepSnipeCharacter.h"
#include "Replay/MatchReplay.h"
#include "Replay/SweepSnipeReplayController.h"
#include "Tickable.h"
#include "Weapons/GrenadeComponent.h"
#include "Weapons/RocketLauncherComponent.h"
#include "Weapons/SniperRifleComponent.h"
#include "Weapons/WeaponSlotsComponent.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Editor.h"

/**
 * Plays a match recorded with the code as it was when Replay::Version was last raised: Replays/v<version>.replay. What was seen in it
 * then is in v<version>.txt. To make them anew, see etc/design/replays.md.
 */
namespace SweepSnipeReplayPlaybackTests
{
	using namespace SweepSnipe::Replay;

	/** Where the engine looks for replays, under this name. */
	const TCHAR* PlayedName = TEXT("AutomationTest");
	constexpr int32 PIEInstance = 0;
	constexpr float FrameSeconds = 1.f / 60.f;
	constexpr int32 FramesPerUpdate = 10;
	constexpr double TimeoutSeconds = 120.0;
	/** The last of it needn't play. */
	constexpr float EndSeconds = 0.2f;
	/** Between looks at where everyone is. */
	constexpr float SampleSeconds = 5.f;
	constexpr double MaxOffCm = 5.0;
	constexpr double MaxOffDegrees = 1.0;
	/** Between a kill as an event and in the scores. */
	constexpr float MaxKillLag = 0.3f;
	/** Going back in time: to this long before a look, which is then taken again. */
	constexpr float JumpLeadSeconds = 1.f;

	/** What a player did, as it replicated. */
	struct FSeenPlayer
	{
		int32 Kills = 0;
		int32 Deaths = 0;
		float LastShot = -1.f;
		float LastPickups[2] = { -1.f, -1.f };
		float LastTold = -1.f;
	};

	/** When someone holds the launcher in the recorded match. */
	constexpr float PausedAtSeconds = 35.7f;

	struct FLook
	{
		bool bAlive = false;
		FVector Eye = FVector::ZeroVector;
		FRotator Aim = FRotator::ZeroRotator;

		FString ToText() const { return bAlive ? FString::Printf(TEXT("%.1f %.1f %.1f %.2f %.2f"), Eye.X, Eye.Y, Eye.Z, Aim.Yaw, Aim.Pitch) : TEXT("dead"); }

		bool IsNear(const FString& Text) const
		{
			TArray<FString> Parts;
			Text.ParseIntoArray(Parts, TEXT(" "));
			if (!bAlive || Parts.Num() != 5)
			{
				return !bAlive && Text == TEXT("dead");
			}
			const FVector OtherEye(FCString::Atod(*Parts[0]), FCString::Atod(*Parts[1]), FCString::Atod(*Parts[2]));
			const FRotator OtherAim(FCString::Atod(*Parts[4]), FCString::Atod(*Parts[3]), 0.0);
			return Eye.Equals(OtherEye, MaxOffCm) && FMath::Abs(FRotator::NormalizeAxis(Aim.Yaw - OtherAim.Yaw)) <= MaxOffDegrees && FMath::Abs(FRotator::NormalizeAxis(Aim.Pitch - OtherAim.Pitch)) <= MaxOffDegrees;
		}
	};

	/** One step of it each frame of the engine, which reads the file meanwhile. */
	class FPlayback : public IAutomationLatentCommand
	{
	public:
		FPlayback(FAutomationTestBase& InTest, const FString& InExpectedFile) : Test(InTest), ExpectedFile(InExpectedFile)
		{
		}

		virtual ~FPlayback() override { Close(); }

		virtual bool Update() override
		{
			// As the editor does for a game that runs in it, but in our own time.
			UWorld* EditorWorld = GWorld;
			bool bDone = false;
			if (!Game)
			{
				bDone = !Open();
			}
			else
			{
				const TGuardValue<bool> InGame(GIsPlayInEditorWorld, true);
				const FTemporaryPlayInEditorIDOverride InInstance(PIEInstance);
				SetTicking(true);
				bDone = Step();
				SetTicking(false);
				GEditor->PlayWorld = nullptr; // Loading the map sets it, and the editor would end the game when it closes.
			}
			if (bDone)
			{
				Close();
			}
			GWorld = EditorWorld;
			return bDone;
		}

	private:
		bool Fail(const FString& What)
		{
			Test.AddError(What + TEXT(" Replays recorded before don't play as they did. If the change that did this has to stay, raise Replay::Version (Replay/MatchReplay.h) and record this test's match anew: see \"Updates break replays\" in etc/design/replays.md. Players lose the replays they have."));
			return true;
		}

		/** Or the editor would tick it too. */
		void SetTicking(bool bTicking) const
		{
			if (UWorld* World = Game ? Game->GetWorld() : nullptr)
			{
				World->SetShouldTick(bTicking);
			}
		}

		/** False if the test is over. */
		bool Open()
		{
			BeginTime = FPlatformTime::Seconds();
			Game = TStrongObjectPtr<UGameInstance>(NewObject<UGameInstance>(GEngine));
			Game->InitializeStandalone(TEXT("SweepSnipeReplayTest"));
			FirstWorld = Game->GetWorld();
			// In the editor, the engine can't play a replay in any other kind of world. Its map is a copy, so it may be open too.
			FWorldContext& Context = *Game->GetWorldContext();
			Context.WorldType = EWorldType::PIE;
			Context.PIEInstance = PIEInstance;
			Context.PIEPrefix = UWorld::BuildPIEPackagePrefix(PIEInstance);
			Game->GetWorld()->WorldType = EWorldType::PIE;
			// CreateLocalPlayer wants a viewport.
			Game->AddLocalPlayer(NewObject<ULocalPlayer>(GEngine, GEngine->LocalPlayerClass), IPlatformInputDeviceMapper::Get().GetPrimaryPlatformUser());
			return ASweepSnipeReplayController::Play(*Game, PlayedName) || !Fail(TEXT("The engine can't open the replay."));
		}

		/** The engine does it in the background, and gives us what it has read when ticked. The editor only does that while a game runs in it. */
		static void ReadFile() { FTickableGameObject::TickObjects(nullptr, LEVELTICK_All, false, FrameSeconds); }

		/** True once the test is over. */
		bool Step()
		{
			if (FPlatformTime::Seconds() - BeginTime > TimeoutSeconds)
			{
				return Fail(FString::Printf(TEXT("Stuck at %.1f s."), Now));
			}
			ReadFile();
			if (!bLoaded)
			{
				GEngine->TickWorldTravel(*Game->GetWorldContext(), FrameSeconds);
				const UWorld* World = Game->GetWorld();
				bLoaded = World && World != FirstWorld.Get();
				// Until then the first world has the replay, or the pending game does.
				return !bLoaded && !Game->GetWorldContext()->PendingNetGame && !(World && World->IsPlayingReplay()) ? Fail(TEXT("The replay doesn't load.")) : false;
			}
			for (int32 Frame = 0; Frame < FramesPerUpdate; ++Frame)
			{
				UWorld* World = Game->GetWorld();
				UDemoNetDriver* Replay = World ? World->GetDemoNetDriver() : nullptr;
				if (!Replay || !World->IsPlayingReplay())
				{
					return Fail(FString::Printf(TEXT("It stopped at %.1f s."), Now));
				}
				ReadFile();
				FArchive* Stream = Replay->GetReplayStreamer()->GetStreamingArchive();
				if (!Replay->GetReplayStreamer()->IsDataAvailable() && !(Stream && Stream->AtEnd()))
				{
					FPlatformProcess::Sleep(0.001f);
					return false; // Its clock would run on without it.
				}
				GWorld = World;
				// Exactly to the next look, for the same places each time.
				const float Left = NextLook - Replay->GetDemoCurrentTime();
				World->Tick(LEVELTICK_All, Left > UE_KINDA_SMALL_NUMBER ? FMath::Min(Left, FrameSeconds) : FrameSeconds);
				++GFrameCounter;
				Now = Replay->GetDemoCurrentTime();
				if (Watch(*World))
				{
					return true;
				}
			}
			return false;
		}

		/** After each frame. True once the test is over. */
		bool Watch(UWorld& World)
		{
			ASweepSnipeReplayController* Viewer = ASweepSnipeReplayController::Get(World);
			if (!Viewer || Viewer->GetTotalTime() <= 0.f || ASweepSnipeReplayController::IsJumping(World))
			{
				return false;
			}
			if (bPaused)
			{
				return WatchPaused(*Viewer);
			}
			if (bBack)
			{
				if (Now < NextLook - UE_KINDA_SMALL_NUMBER)
				{
					return false;
				}
				TArray<FString> Again;
				Look(*Viewer, NextLook, Again);
				if (!Compare(Again, TEXT("After going back in time"), true))
				{
					return true;
				}
				bPaused = true;
				Viewer->TogglePause();
				Viewer->GoTo(PausedAtSeconds);
				return false;
			}
			for (int32 Slot = 0; Slot < 2; ++Slot)
			{
				Follow(*Viewer, Slot);
			}
			if (NextLook > 0.f && Now >= NextLook - UE_KINDA_SMALL_NUMBER)
			{
				Look(*Viewer, NextLook, Seen);
				LastLook = NextLook;
				NextLook += SampleSeconds;
			}
			else if (NextLook <= 0.f)
			{
				NextLook = SampleSeconds;
			}
			if (Now < Viewer->GetTotalTime() - EndSeconds)
			{
				return false;
			}
			if (!Finish(*Viewer))
			{
				return true;
			}
			bBack = true;
			// Any but the first and last.
			NextLook = FMath::Max(SampleSeconds * FMath::RoundToFloat(LastLook / SampleSeconds / 2.f), SampleSeconds);
			Viewer->GoTo(NextLook - JumpLeadSeconds);
			if (Viewer->IsPaused())
			{
				Viewer->TogglePause();
			}
			return false;
		}

		/** A paused jump still shows everything as it is at that moment. True once the test is over. */
		bool WatchPaused(const ASweepSnipeReplayController& Viewer)
		{
			if (++PausedFrames < 10)
			{
				return false;
			}
			Test.TestTrue(TEXT("It's paused"), Viewer.IsPaused() && Viewer.GetWorld()->IsPaused());
			Test.TestEqual(TEXT("Where it was sent"), Now, PausedAtSeconds, 0.05f);
			int32 Launchers = 0;
			for (int32 Slot = 0; Slot < 2; ++Slot)
			{
				const ASweepSnipeCharacter* Character = Find(Viewer, Slot);
				const UWeaponSlotsComponent* Slots = Character ? Character->FindComponentByClass<UWeaponSlotsComponent>() : nullptr;
				if (!Slots || Character->GetVitals()->IsDead())
				{
					continue;
				}
				const bool bLauncher = Slots->GetHeld() == EHeldWeapon::Launcher;
				Launchers += bLauncher;
				Test.TestFalse(TEXT("Nobody is changing guns because of the jump"), Slots->IsSwitching());
				const UGunComponent* Gun = Slots->GetHeldGun();
				if (const float Began = Gun->GetReloadRecordedTime(); Began >= 0.f)
				{
					Test.TestEqual(TEXT("A reload is as far as it was then"), Character->GetShownReload(), FMath::Min((Now - Began) / Gun->GetStats().ReloadSeconds, 1.f), 0.05f);
				}
				Test.TestEqual(TEXT("The gun they hold is the one that's shown"), Character->GetWorldRifle()->IsVisible(), !bLauncher);
			}
			Test.TestTrue(TEXT("Someone holds the launcher then, or this shows nothing"), Launchers > 0);
			return true;
		}

		/** What has replicated about a player. */
		void Follow(const ASweepSnipeReplayController& Viewer, int32 Slot)
		{
			const ASweepSnipePlayerState* State = Viewer.GetPlayer(Slot);
			const ASweepSnipeCharacter* Character = Find(Viewer, Slot);
			FSeenPlayer& Player = Players[Slot];
			if (State)
			{
				for (; Player.Kills < State->GetKills(); ++Player.Kills)
				{
					Kills.Add({ Now, Slot });
				}
				Player.Deaths = FMath::Max(Player.Deaths, State->GetDeaths());
				Note(State->GetRecordedAnnouncement().Time, Player.LastTold, FString::Printf(TEXT("told %d %s"), Slot,
					*StaticEnum<EAnnouncement>()->GetNameStringByValue(int64(State->GetRecordedAnnouncement().What))));
			}
			if (Character)
			{
				const FRecordedShot& Shot = Character->GetRifle()->GetRecordedShot();
				Note(Shot.Time, Player.LastShot, FString::Printf(TEXT("shot %d %s %d"), Slot, Shot.bHeadshot ? TEXT("head") : Shot.bHit ? TEXT("hit") : TEXT("miss"), Shot.Sections.Num()));
				Note(Character->GetGrenades()->GetPickedUpTime(), Player.LastPickups[0], FString::Printf(TEXT("grenade %d"), Slot));
				Note(Character->GetLauncher()->GetPickedUpTime(), Player.LastPickups[1], FString::Printf(TEXT("launcher %d"), Slot));
			}
		}

		void Note(float Time, float& Last, const FString& What)
		{
			if (Time > Last)
			{
				Last = Time;
				Seen.Add(FString::Printf(TEXT("%.2f %s"), Time, *What));
			}
		}

		static ASweepSnipeCharacter* Find(const ASweepSnipeReplayController& Viewer, int32 Slot)
		{
			ASweepSnipeCharacter* Found = nullptr;
			const ASweepSnipePlayerState* State = Viewer.GetPlayer(Slot);
			for (TActorIterator<ASweepSnipeCharacter> It(Viewer.GetWorld()); It; ++It)
			{
				if (State && It->GetPlayerState() == State && (!Found || Found->GetVitals()->IsDead()))
				{
					Found = *It;
				}
			}
			return Found;
		}

		static void Look(const ASweepSnipeReplayController& Viewer, float Time, TArray<FString>& Out)
		{
			for (int32 Slot = 0; Slot < 2; ++Slot)
			{
				const ASweepSnipeCharacter* Character = Find(Viewer, Slot);
				FLook At;
				At.bAlive = Character && !Character->GetVitals()->IsDead() && Character->GetRecordedView(At.Eye, At.Aim);
				Out.Add(FString::Printf(TEXT("%.2f at %d %s"), Time, Slot, *At.ToText()));
			}
		}

		/** All of it has played. False if the test is over. */
		bool Finish(const ASweepSnipeReplayController& Viewer)
		{
			// Each kill twice: as the server noted it, and as the scores replicated.
			TArray<TPair<float, int32>> Unmatched = Kills;
			bool bMatch = true;
			for (const FKill& Kill : Viewer.GetKills())
			{
				Seen.Add(FString::Printf(TEXT("%.2f kill %s"), Kill.Time, *Kill.ToText()));
				if (Kill.Killer != INDEX_NONE)
				{
					const int32 Index = Unmatched.IndexOfByPredicate([&Kill](const TPair<float, int32>& Other) { return Other.Value == Kill.Killer && FMath::Abs(Other.Key - Kill.Time) < MaxKillLag; });
					bMatch &= Index != INDEX_NONE;
					if (Index != INDEX_NONE)
					{
						Unmatched.RemoveAt(Index);
					}
				}
			}
			Seen.Add(FString::Printf(TEXT("score %d-%d, deaths %d-%d"), Players[0].Kills, Players[1].Kills, Players[0].Deaths, Players[1].Deaths));
			if (!bMatch || !Unmatched.IsEmpty() || Kills.IsEmpty())
			{
				Fail(FString::Printf(TEXT("%d kills were recorded, and the scores show %d, not the same."), Viewer.GetKills().Num(), Kills.Num()));
				return false;
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("WriteReplayTest")))
			{
				Test.TestTrue(TEXT("Writes what was seen"), FFileHelper::SaveStringArrayToFile(Seen, *ExpectedFile));
			}
			return Compare(Seen, TEXT("Playing it"), false);
		}

		/** Whether what was expected was seen, and in a whole match nothing else. */
		bool Compare(const TArray<FString>& What, const TCHAR* When, bool bPart)
		{
			TArray<FString> Expected;
			if (!FFileHelper::LoadFileToStringArray(Expected, *ExpectedFile) || Expected.IsEmpty())
			{
				Test.AddError(FString::Printf(TEXT("There's no %s: run this test with -WriteReplayTest to make it, and read it."), *ExpectedFile));
				return false;
			}
			Expected.RemoveAll([](const FString& Line) { return Line.IsEmpty(); });
			int32 Wrong = !bPart && What.Num() != Expected.Num() ? 1 : 0;
			FString First = Wrong ? FString::Printf(TEXT("%d things seen, not %d"), What.Num(), Expected.Num()) : FString();
			for (const FString& Line : What)
			{
				if (!Expected.ContainsByPredicate([&Line](const FString& Other) { return IsSame(Line, Other); }) && ++Wrong && First.IsEmpty())
				{
					First = Line;
				}
			}
			if (Wrong)
			{
				Fail(FString::Printf(TEXT("%s: %d differences, the first \"%s\"."), When, Wrong, *First));
			}
			return Wrong == 0;
		}

		static bool IsSame(const FString& Seen, const FString& Expected)
		{
			// "<time> at <slot> <place>": a place needs only be near.
			FString When, Place, OtherWhen, OtherPlace;
			if (!Seen.Split(TEXT(" at "), &When, &Place) || !Expected.Split(TEXT(" at "), &OtherWhen, &OtherPlace))
			{
				return Seen == Expected;
			}
			FLook At;
			TArray<FString> Parts;
			Place.ParseIntoArray(Parts, TEXT(" "));
			if (When != OtherWhen || Parts.Num() < 2 || Parts[0] != OtherPlace.Left(1))
			{
				return false;
			}
			At.bAlive = Parts.Num() == 6;
			if (At.bAlive)
			{
				At.Eye = FVector(FCString::Atod(*Parts[1]), FCString::Atod(*Parts[2]), FCString::Atod(*Parts[3]));
				At.Aim = FRotator(FCString::Atod(*Parts[5]), FCString::Atod(*Parts[4]), 0.0);
			}
			return At.IsNear(OtherPlace.Mid(2));
		}

		void Close()
		{
			if (Game)
			{
				UWorld* World = Game->GetWorld();
				if (World)
				{
					World->DestroyDemoNetDriver();
					World->EndPlay(EEndPlayReason::Quit);
				}
				Game->Shutdown();
				if (World)
				{
					GEngine->DestroyWorldContext(World);
					World->DestroyWorld(false);
				}
				Game.Reset();
				CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
			}
			IFileManager::Get().Delete(*GetPlayedFile(), false, false, true);
		}

	public:
		static FString GetPlayedFile() { return FPaths::ProjectSavedDir() / TEXT("Demos") / PlayedName + TEXT(".replay"); }

	private:
		FAutomationTestBase& Test;
		FString ExpectedFile;
		TStrongObjectPtr<UGameInstance> Game;
		/** Empty: the replay's map takes its place. */
		TWeakObjectPtr<const UWorld> FirstWorld;
		double BeginTime = 0.0;
		bool bLoaded = false;
		/** Seconds into the replay. */
		float Now = 0.f;
		float NextLook = 0.f;
		float LastLook = 0.f;
		/** The whole match was right, and it has jumped back. */
		bool bBack = false;
		/** That was right too, and it has jumped once more, paused. */
		bool bPaused = false;
		int32 PausedFrames = 0;
		FSeenPlayer Players[2];
		/** When, and whose. */
		TArray<TPair<float, int32>> Kills;
		/** In the words of the expected file. */
		TArray<FString> Seen;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeReplayPlaybackTest, "SweepSnipe.Replay.OldOnesPlay", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeReplayPlaybackTest::RunTest(const FString& Parameters)
{
	using namespace SweepSnipeReplayPlaybackTests;
	const FString Base = FPaths::GameSourceDir() / FString::Printf(TEXT("SweepSnipe/Tests/Replays/v%d"), Version);
	const FString Played = FPlayback::GetPlayedFile();
	if (IFileManager::Get().Copy(*Played, *(Base + TEXT(".replay"))) != COPY_OK)
	{
		AddError(FString::Printf(TEXT("There's no match recorded with Replay::Version %d. Record one as %s.replay: see \"Updates break replays\" in etc/design/replays.md."), Version, *Base));
		return false;
	}
	if (IFileManager::Get().FileSize(*Played) < 10000)
	{
		IFileManager::Get().Delete(*Played);
		AddError(TEXT("The recorded match isn't here, only Git LFS's pointer to it. Run: git lfs pull"));
		return false;
	}
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FPlayback>(*this, Base + TEXT(".txt")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
