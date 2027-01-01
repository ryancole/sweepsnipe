// Copyright Epic Games, Inc. All Rights Reserved.

#include "Replay/SweepSnipeReplayController.h"
#include "Algo/BinarySearch.h"
#include "Combat/BallisticsMath.h"
#include "Combat/VitalsComponent.h"
#include "Components/InputComponent.h"
#include "Containers/Ticker.h"
#include "Effects/Blood.h"
#include "Effects/Corpse.h"
#include "Effects/ParticleEffects.h"
#include "Effects/PlasmaSmoke.h"
#include "Effects/ShellCasing.h"
#include "Effects/ShotEffects.h"
#include "Effects/ShotTrail.h"
#include "Effects/SurfaceMark.h"
#include "Engine/DemoNetDriver.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/MatchMusicSubsystem.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/FloatingPawnMovement.h"
#include "GameFramework/SpectatorPawn.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/Paths.h"
#include "Player/LocalPlayer.h"
#include "Player/SweepSnipeCharacter.h"
#include "Replay/ReplayBenchmark.h"
#include "Replay/ReplayDownloads.h"
#include "Replay/ReplayShot.h"
#include "Replay/VideoExport.h"
#include "ReplaySubsystem.h"
#include "UI/HudStyle.h"
#include "UI/SReplayViewer.h"
#include "UI/SSweepSnipeHud.h"

#define LOCTEXT_NAMESPACE "SweepSnipeReplay"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeReplay, Log, All);

using namespace SweepSnipe;

namespace
{
	/** How long the world runs after a jump before it may pause, and how fast. */
	constexpr int32 SettlingFrames = 2;
	constexpr float SettlingSpeed = 0.01f;

	constexpr float SkipSeconds = 5.f;
	/** Going to a kill goes this long before it. */
	constexpr float KillLeadSeconds = 3.f;
	constexpr float RecentKillSeconds = 3.f;
	/** What's older than this when it arrives came with a jump in time. */
	constexpr float MaxAge = 0.5f;

	/** The camera behind a player: how far back and up (cm), and how far it keeps from walls. */
	constexpr double BehindCm = 260.0;
	constexpr double AboveCm = 45.0;
	constexpr float BehindRadius = 12.f;

	/** A video begins this long after a jump, once the picture has settled. */
	constexpr float ExportLeadSeconds = 0.7f;
	constexpr double NoticeSeconds = 6.0;
	/** Points of a camera's path are at least this far apart. */
	constexpr float PointGapSeconds = 0.1f;

	constexpr float MinFlySpeed = 150.f;
	constexpr float MaxFlySpeed = 6000.f;
}

bool SweepSnipe::IsWatched(const AActor* Actor)
{
	const UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	const ASweepSnipeReplayController* Viewer = World ? ASweepSnipeReplayController::Get(*World) : nullptr;
	return Viewer && Viewer->GetWatched() == Actor;
}

ASweepSnipeReplayController::ASweepSnipeReplayController()
{
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bShouldPerformFullTickWhenPaused = true;
	PlayerCameraManagerClass = ASweepSnipeReplayCameraManager::StaticClass();
}

bool ASweepSnipeReplayController::Play(UGameInstance& Game, const FString& Name)
{
	const bool bPlaying = Game.PlayReplay(Name);
	UE_LOG(LogSweepSnipeReplay, Log, TEXT("%s %s"), bPlaying ? TEXT("Playing") : TEXT("Can't play"), *Name);
	return bPlaying;
}

ASweepSnipeReplayController* ASweepSnipeReplayController::Get(const UWorld& World)
{
	const UGameInstance* Game = World.IsPlayingReplay() ? World.GetGameInstance() : nullptr;
	return Game ? Cast<ASweepSnipeReplayController>(Game->GetFirstLocalPlayerController(&World)) : nullptr;
}

UDemoNetDriver* ASweepSnipeReplayController::GetReplay() const
{
	return GetWorld()->GetDemoNetDriver();
}

void ASweepSnipeReplayController::BeginPlay()
{
	Super::BeginPlay();
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (!GetWorld()->IsPlayingReplay() || !Viewport)
	{
		return;
	}
	SAssignNew(Hud, SSweepSnipeHud).PlayerController(this);
	Viewport->AddViewportWidgetContent(Hud.ToSharedRef(), 10);
	SAssignNew(Viewer, SReplayViewer).Controller(this);
	Viewport->AddViewportWidgetContent(Viewer.ToSharedRef(), 20);

	// The pointer is for the timeline. Holding the right button turns the free camera instead.
	SetShowMouseCursor(true);
	SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(true).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
	Viewport->SetMouseCaptureMode(EMouseCaptureMode::CaptureDuringRightMouseDown);
}

void ASweepSnipeReplayController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
	{
		if (Hud.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(Hud.ToSharedRef());
		}
		if (Viewer.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(Viewer.ToSharedRef());
		}
	}
	Hud.Reset();
	Viewer.Reset();
	CancelExport();
	Super::EndPlay(Reason);
}

void ASweepSnipeReplayController::SetupInputComponent()
{
	Super::SetupInputComponent();
	const auto Bind = [this](const FKey& Key, TFunction<void()> Do)
	{
		FInputKeyBinding Binding(FInputChord(Key), IE_Pressed);
		Binding.bExecuteWhenPaused = true;
		Binding.KeyDelegate.GetDelegateForManualSet().BindWeakLambda(this, [this, Key, Do = MoveTemp(Do)]()
		{
			if (!IsExporting() || Key == EKeys::Escape) // Nothing else may disturb a video.
			{
				Do();
			}
		});
		InputComponent->KeyBindings.Add(MoveTemp(Binding));
	};
	// Not those the engine's spectator flies with: W, A, S, D, Q, E and C. SReplayViewer lists these.
	Bind(EKeys::Zero, [this]() { SetCamera(EReplayCamera::Free); });
	const FKey PlayerKeys[NumTeams * MaxTeamSize] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight };
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(PlayerKeys); ++Index)
	{
		Bind(PlayerKeys[Index], [this, Index]()
		{
			if (const int32 Slot = GetSlotAt(Index); Slot != INDEX_NONE)
			{
				Follow(Slot);
			}
		});
	}
	Bind(EKeys::V, [this]() { SetCamera(Camera == EReplayCamera::Eyes ? EReplayCamera::Behind : EReplayCamera::Eyes); });
	Bind(EKeys::SpaceBar, [this]() { TogglePause(); });
	Bind(EKeys::Left, [this]() { Skip(-SkipSeconds); });
	Bind(EKeys::Right, [this]() { Skip(SkipSeconds); });
	Bind(EKeys::Up, [this]() { ChangeSpeed(1); });
	Bind(EKeys::Down, [this]() { ChangeSpeed(-1); });
	Bind(EKeys::N, [this]() { GoToKill(true); });
	Bind(EKeys::P, [this]() { GoToKill(false); });
	Bind(EKeys::B, [this]() { ToggleSweeps(); });
	Bind(EKeys::H, [this]() { bUI = !bUI; });
	Bind(EKeys::MouseScrollUp, [this]() { ChangeFlySpeed(1.25f); });
	Bind(EKeys::MouseScrollDown, [this]() { ChangeFlySpeed(0.8f); });
	Bind(EKeys::I, [this]() { MarkStart(); });
	Bind(EKeys::O, [this]() { MarkEnd(); });
	Bind(EKeys::R, [this]() { AddPoint(); });
	Bind(EKeys::BackSpace, [this]() { RemovePoint(); });
	Bind(EKeys::L, [this]() { PlayClip(); });
	Bind(EKeys::G, [this]() { SuggestClip(); });
	Bind(EKeys::K, [this]() { SaveClip(); });
	Bind(EKeys::X, [this]() { ExportClip(); });
	Bind(EKeys::T, [this]() { ToggleNames(); });
	Bind(EKeys::Escape, [this]()
	{
		if (IsExporting())
		{
			CancelExport();
			EndClip();
			bWantPause = true;
			Tell(LOCTEXT("ExportCancelled", "No video was made."));
		}
		else
		{
			Leave();
		}
	});
}

void ASweepSnipeReplayController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	UDemoNetDriver* Replay = GetReplay();
	if (!GetWorld()->IsPlayingReplay() || !Replay)
	{
		return;
	}
	if (!bAskedForKills && Replay->GetDemoTotalTime() > 0.f)
	{
		bAskedForKills = true;
		Replay->EnumerateEventsForActiveReplay(Replay::FKill::EventGroup, FEnumerateEventsCallback::CreateWeakLambda(this, [this](const FEnumerateEventsResult& Result) { ReadKills(Result); }));
	}
	if (!Target && !bWantPause && Replay->GetDemoCurrentTime() >= Replay->GetDemoTotalTime() && Replay->GetDemoTotalTime() > 0.f)
	{
		bWantPause = true; // Over.
	}
	if (!bSetUp && Replay->GetDemoTotalTime() > 0.f && GetSlotAt(0) != INDEX_NONE)
	{
		bSetUp = true;
		if (!GetPlayer(FollowedSlot))
		{
			FollowedSlot = GetSlotAt(0);
		}
		Benchmark = FReplayBenchmark::Create();
		const UReplayDownloads* Downloads = GetGameInstance()->GetSubsystem<UReplayDownloads>();
		if (Downloads && Downloads->GetClip())
		{
			Clip = *Downloads->GetClip();
			BeginClip(0.f);
		}
		else if (Downloads && Downloads->GetOwnSlot() != INDEX_NONE)
		{
			Follow(Downloads->GetOwnSlot()); // As they played it.
		}
	}
	if (Benchmark)
	{
		Benchmark->Tick(*this);
	}
	UpdateClip();
	// It hardly moves on while it settles, or it would pause later than where it was sent.
	GetWorldSettings()->DemoPlayTimeDilation = bWantPause && FramesToSettle > 0 ? SettlingSpeed : Speed;
	UpdatePause();
	if (!Target && FramesToSettle > 0)
	{
		--FramesToSettle;
	}
	UpdateViewTarget();
}

// ---------------------------------------------------------------------------------------------------------------------
// Camera

void ASweepSnipeReplayController::SetCamera(EReplayCamera NewCamera)
{
	EndClip();
	if (NewCamera == EReplayCamera::Free && Camera != EReplayCamera::Free && PlayerCameraManager && GetSpectatorPawn())
	{
		// Fly from here, not from where it was left.
		const FRotator View = PlayerCameraManager->GetCameraRotation();
		GetSpectatorPawn()->SetActorLocation(PlayerCameraManager->GetCameraLocation(), false, nullptr, ETeleportType::TeleportPhysics);
		SetControlRotation(FRotator(View.Pitch, View.Yaw, 0.0));
	}
	Camera = NewCamera;
}

void ASweepSnipeReplayController::Follow(int32 Slot)
{
	EndClip();
	FollowedSlot = Slot;
	LastHit = FHit();
	if (Camera == EReplayCamera::Free)
	{
		SetCamera(EReplayCamera::Eyes);
	}
}

const ASweepSnipePlayerState* ASweepSnipeReplayController::GetPlayer(int32 Slot) const
{
	if (const AGameStateBase* State = GetWorld()->GetGameState())
	{
		for (const APlayerState* Someone : State->PlayerArray)
		{
			const ASweepSnipePlayerState* Duelist = Cast<ASweepSnipePlayerState>(Someone);
			if (Duelist && Duelist->GetDuelSlot() == Slot)
			{
				return Duelist;
			}
		}
	}
	return nullptr;
}

ASweepSnipeCharacter* ASweepSnipeReplayController::GetFollowedCharacter() const
{
	const ASweepSnipePlayerState* Followed = GetPlayer(FollowedSlot);
	if (!Followed)
	{
		return nullptr;
	}
	// Someone who has just respawned has two for a moment.
	ASweepSnipeCharacter* Found = nullptr;
	for (TActorIterator<ASweepSnipeCharacter> It(GetWorld()); It; ++It)
	{
		if (It->GetPlayerState() == Followed && (!Found || Found->GetVitals()->IsDead()))
		{
			Found = *It;
		}
	}
	return Found;
}

const ASweepSnipeCharacter* ASweepSnipeReplayController::GetWatched() const
{
	return Camera == EReplayCamera::Eyes && PlayerCameraManager ? Cast<ASweepSnipeCharacter>(PlayerCameraManager->ViewTarget.Target.Get()) : nullptr;
}

void ASweepSnipeReplayController::UpdateViewTarget()
{
	// The engine shows what only a pawn's owner sees, their arms and gun, to whoever has it as their view target.
	AActor* Wanted = Camera == EReplayCamera::Eyes ? GetFollowedCharacter() : nullptr;
	if (!Wanted)
	{
		Wanted = GetSpectatorPawn() ? static_cast<AActor*>(GetSpectatorPawn()) : this;
	}
	if (PlayerCameraManager && PlayerCameraManager->ViewTarget.Target != Wanted)
	{
		PlayerCameraManager->SetViewTarget(Wanted);
	}
	// While with a player, the keys to fly with do nothing.
	if (IsMoveInputIgnored() != (Camera != EReplayCamera::Free))
	{
		ResetIgnoreMoveInput();
		SetIgnoreMoveInput(Camera != EReplayCamera::Free);
	}
}

void ASweepSnipeReplayController::ChangeFlySpeed(float Factor)
{
	if (UFloatingPawnMovement* Movement = GetSpectatorPawn() ? Cast<UFloatingPawnMovement>(GetSpectatorPawn()->GetMovementComponent()) : nullptr)
	{
		const float Before = Movement->MaxSpeed;
		Movement->MaxSpeed = FMath::Clamp(Before * Factor, MinFlySpeed, MaxFlySpeed);
		// As quick to get there.
		Movement->Acceleration *= Movement->MaxSpeed / Before;
		Movement->Deceleration *= Movement->MaxSpeed / Before;
	}
}

FLinearColor ASweepSnipeReplayController::GetColor(int32 Slot) const
{
	if (Slot == INDEX_NONE)
	{
		return HudStyle::Empty.CopyWithNewOpacity(1.f);
	}
	const ASweepSnipePlayerState* Who = GetPlayer(Slot);
	return Who ? HudStyle::TeamColor(Who->GetTeam()) : HudStyle::Text; // Someone who has left.
}

TArray<int32> ASweepSnipeReplayController::GetSlots() const
{
	TArray<int32> Slots;
	if (const ASweepSnipeGameState* State = GetWorld()->GetGameState<ASweepSnipeGameState>())
	{
		for (int32 Team = 0; Team < NumTeams; ++Team)
		{
			for (const ASweepSnipePlayerState* Someone : State->GetTeamPlayers(Team))
			{
				Slots.Add(Someone->GetDuelSlot());
			}
		}
	}
	return Slots;
}

int32 ASweepSnipeReplayController::GetSlotAt(int32 Index) const
{
	const TArray<int32> Slots = GetSlots();
	return Slots.IsValidIndex(Index) ? Slots[Index] : INDEX_NONE;
}

void ASweepSnipeReplayCameraManager::UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime)
{
	Super::UpdateViewTarget(OutVT, DeltaTime);
	const ASweepSnipeReplayController* Viewer = Cast<ASweepSnipeReplayController>(PCOwner);
	if (!Viewer || !GetWorld()->IsPlayingReplay())
	{
		return;
	}
	const EReplayCamera Camera = Viewer->GetCamera();
	FVector PathLocation;
	FRotator PathRotation;
	if (Viewer->GetPathView(PathLocation, PathRotation))
	{
		OutVT.POV = FMinimalViewInfo();
		OutVT.POV.Location = PathLocation;
		OutVT.POV.Rotation = PathRotation;
		OutVT.POV.FOV = USweepSnipeSettings::Get().BaseFieldOfView;
		return;
	}
	if (Camera != LastCamera || Viewer->GetFollowed() != LastSlot)
	{
		SetGameCameraCutThisFrame(); // Or the jump would smear.
		LastCamera = Camera;
		LastSlot = Viewer->GetFollowed();
	}
	if (Camera == EReplayCamera::Free)
	{
		OutVT.POV.FOV = USweepSnipeSettings::Get().BaseFieldOfView;
		return;
	}
	const ASweepSnipeCharacter* Character = Viewer->GetFollowedCharacter();
	FVector Eye;
	FRotator Aim;
	if (Camera == EReplayCamera::Eyes ? Character == nullptr : !Character || Character->GetVitals()->IsDead() || !Character->GetRecordedView(Eye, Aim))
	{
		OutVT.POV = LastView; // Until they respawn.
		return;
	}
	if (Camera == EReplayCamera::Behind)
	{
		const FVector Pivot = Eye + FVector(0.0, 0.0, AboveCm);
		const FVector Wanted = Pivot - Aim.Vector() * BehindCm;
		FHitResult Wall;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(SweepSnipeReplayCamera), /*bTraceComplex*/ false);
		const bool bBlocked = GetWorld()->SweepSingleByObjectType(Wall, Eye, Wanted, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(BehindRadius), Params);
		OutVT.POV = FMinimalViewInfo();
		OutVT.POV.Location = bBlocked ? Wall.Location : Wanted;
		OutVT.POV.Rotation = Aim;
		OutVT.POV.FOV = USweepSnipeSettings::Get().BaseFieldOfView;
	}
	LastView = OutVT.POV;
}

// ---------------------------------------------------------------------------------------------------------------------
// Time

float ASweepSnipeReplayController::GetTime() const
{
	const UDemoNetDriver* Replay = GetReplay();
	return NextTarget ? *NextTarget : Target ? *Target : Replay ? Replay->GetDemoCurrentTime() : 0.f;
}

float ASweepSnipeReplayController::GetTotalTime() const
{
	const UDemoNetDriver* Replay = GetReplay();
	return Replay ? Replay->GetDemoTotalTime() : 0.f;
}

void ASweepSnipeReplayController::GoTo(float Time)
{
	EndClip();
	Jump(Time);
}

void ASweepSnipeReplayController::Jump(float Time)
{
	UDemoNetDriver* Replay = GetReplay();
	if (!Replay || !GetWorld()->IsPlayingReplay())
	{
		return;
	}
	Time = FMath::Clamp(Time, 0.f, FMath::Max(GetTotalTime() - 0.05f, 0.f)); // There's nothing to see at the very end.
	if (Target)
	{
		NextTarget = Time; // One at a time: dragging along the timeline asks for many.
		return;
	}
	Target = Time;
	StopSounds();
	// It doesn't move while the world is paused.
	GetWorldSettings()->SetPauserPlayerState(nullptr);
	Replay->GotoTimeInSeconds(Time, FOnGotoTimeDelegate::CreateWeakLambda(this, [this](bool bSucceeded)
	{
		UE_CLOG(!bSucceeded, LogSweepSnipeReplay, Warning, TEXT("Couldn't go to %.1f s"), Target.Get(0.f));
		Target.Reset();
		FramesToSettle = SettlingFrames;
		ClearEffects();
		StopSounds();
		LastHit = FHit();
		ShotTextTime = -1000.0;
		if (NextTarget)
		{
			const float Next = *NextTarget;
			NextTarget.Reset();
			Jump(Next);
		}
	}));
}

void ASweepSnipeReplayController::UpdatePause()
{
	// Kept up every frame: a jump in time replaces the player state it's kept with. The engine wants someone's, and we have none.
	const AGameStateBase* State = GetWorld()->GetGameState();
	APlayerState* Anyone = State && !State->PlayerArray.IsEmpty() ? ToRawPtr(State->PlayerArray[0]) : nullptr;
	GetWorldSettings()->SetPauserPlayerState(bWantPause && !Target && FramesToSettle <= 0 ? Anyone : nullptr);
}

void ASweepSnipeReplayController::TogglePause()
{
	bWantPause = !bWantPause;
	if (!bWantPause && GetTime() >= GetTotalTime() - 0.1f)
	{
		GoTo(0.f); // Again.
	}
}

void ASweepSnipeReplayController::ChangeSpeed(int32 Steps)
{
	Speed = Replay::StepSpeed(Speed, Steps);
}

void ASweepSnipeReplayController::GoToKill(bool bNext)
{
	// From where the kill would be, so that asking again goes on to another.
	if (const Replay::FKill* Kill = Replay::FindKill(Kills, GetTime() + KillLeadSeconds + (bNext ? 0.1f : -1.f), bNext))
	{
		GoTo(Kill->Time - KillLeadSeconds);
	}
}

void ASweepSnipeReplayController::ReadKills(const FEnumerateEventsResult& Result)
{
	Kills.Reset();
	for (const FReplayEventListItem& Event : Result.ReplayEventList.ReplayEvents)
	{
		if (TOptional<Replay::FKill> Kill = Replay::FKill::FromText(Event.Metadata))
		{
			Kill->Time = Event.Time1 / 1000.f;
			Kills.Add(*Kill);
		}
	}
	Kills.Sort([](const Replay::FKill& A, const Replay::FKill& B) { return A.Time < B.Time; });
	UE_LOG(LogSweepSnipeReplay, Log, TEXT("%d kills in %.1f s"), Kills.Num(), GetTotalTime());
}

const Replay::FKill* ASweepSnipeReplayController::GetRecentKill() const
{
	const Replay::FKill* Kill = Replay::FindKill(Kills, GetTime(), false);
	return Kill && GetTime() - Kill->Time < RecentKillSeconds ? Kill : nullptr;
}

void ASweepSnipeReplayController::StopSounds()
{
	Announcer.Cancel();
	if (UMatchMusicSubsystem* Music = GetWorld()->GetSubsystem<UMatchMusicSubsystem>())
	{
		Music->HandleJump();
	}
}

bool ASweepSnipeReplayController::IsJumping(const UWorld& World)
{
	const ASweepSnipeReplayController* Viewer = Get(World);
	return Viewer && Viewer->Target;
}

bool ASweepSnipeReplayController::IsNow(const UWorld& World, float Time)
{
	const ASweepSnipeReplayController* Viewer = Get(World);
	return Viewer && !Viewer->Target && Time >= 0.f && FMath::Abs(Viewer->GetTime() - Time) <= MaxAge;
}

float ASweepSnipeReplayController::GetSecondsBefore(const UWorld& World, float Time)
{
	const UDemoNetDriver* Replay = World.GetDemoNetDriver();
	return Replay && Time >= 0.f && IsJumping(World) ? FMath::Max(Replay->GetDemoCurrentTime() - Time, 0.f) : 0.f;
}

void ASweepSnipeReplayController::NoteAnnouncement(const UWorld& World, const ASweepSnipePlayerState* To, EAnnouncement What)
{
	ASweepSnipeReplayController* Viewer = Get(World);
	if (Viewer && !Viewer->Target && To && Viewer->Camera == EReplayCamera::Eyes && To->GetDuelSlot() == Viewer->FollowedSlot)
	{
		// The delay is from the noise of it, which is as long at any speed.
		Viewer->Announcer.Say(*Viewer, What, USweepSnipeSettings::Get().AnnouncerDelaySeconds * Viewer->Speed);
	}
}

void ASweepSnipeReplayController::AnnounceNow(EAnnouncement What)
{
	Announcer.Say(*this, What, 0.f);
}

void ASweepSnipeReplayController::ClearEffects() const
{
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->IsA<ACorpse>() || It->IsA<ABloodSpray>() || It->IsA<ASurfaceMark>() || It->IsA<APlasmaSmokeActor>() || It->IsA<AShellCasing>()
			|| It->IsA<AShotEffectActor>() || It->IsA<AShotTrailActor>() || It->IsA<AReplayShotActor>())
		{
			It->Destroy();
		}
	}
	if (UParticleEffectsSubsystem* Effects = GetWorld()->GetSubsystem<UParticleEffectsSubsystem>())
	{
		Effects->Clear();
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Clips

void ASweepSnipeReplayController::MarkStart()
{
	Clip.SetStart(GetTime(), GetTotalTime());
}

void ASweepSnipeReplayController::MarkEnd()
{
	Clip.SetEnd(GetTime(), GetTotalTime());
}

void ASweepSnipeReplayController::AddPoint()
{
	if (Camera != EReplayCamera::Free || !PlayerCameraManager)
	{
		Tell(LOCTEXT("PointNeedsFree", "Camera points are for the free camera."));
		return;
	}
	Replay::FCameraPoint Point;
	Point.Time = GetTime();
	Point.Location = PlayerCameraManager->GetCameraLocation();
	Point.Rotation = PlayerCameraManager->GetCameraRotation();
	Clip.Points.RemoveAll([&Point](const Replay::FCameraPoint& Other) { return FMath::Abs(Other.Time - Point.Time) < PointGapSeconds; });
	if (Clip.Points.Num() >= Replay::FClip::MaxPoints)
	{
		Tell(FText::Format(LOCTEXT("ManyPoints", "A clip can have {0} camera points."), Replay::FClip::MaxPoints));
		return;
	}
	Clip.Points.Insert(Point, Algo::UpperBoundBy(Clip.Points, Point.Time, &Replay::FCameraPoint::Time));
	// The first two points make a clip by themselves, and later ones outside it make it longer, if there's room.
	const float First = Clip.IsEmpty() ? Clip.Points[0].Time : FMath::Min(Clip.Start, Point.Time);
	const float Last = Clip.IsEmpty() ? Clip.Points.Last().Time : FMath::Max(Clip.End, Point.Time);
	if (Clip.Points.Num() > 1 && Last - First >= Replay::FClip::MinSeconds && Last - First <= Replay::FClip::MaxSeconds)
	{
		Clip.Start = First;
		Clip.End = Last;
	}
	Tell(FText::Format(LOCTEXT("PointAdded", "Camera point {0}. The camera moves from one to the next as the clip plays."), Clip.Points.Num()));
}

void ASweepSnipeReplayController::RemovePoint()
{
	const float Now = GetTime();
	if (Clip.Points.IsEmpty())
	{
		return;
	}
	int32 Nearest = 0;
	for (int32 Index = 1; Index < Clip.Points.Num(); ++Index)
	{
		Nearest = FMath::Abs(Clip.Points[Index].Time - Now) < FMath::Abs(Clip.Points[Nearest].Time - Now) ? Index : Nearest;
	}
	Clip.Points.RemoveAt(Nearest);
	Tell(FText::Format(LOCTEXT("PointsLeft", "Camera points left: {0}"), Clip.Points.Num()));
}

bool ASweepSnipeReplayController::TakeCamera()
{
	if (Clip.IsEmpty())
	{
		Tell(LOCTEXT("NoClip", "Mark the start and end of a clip first, or press G for one of a highlight."));
		return false;
	}
	if (Camera == EReplayCamera::Free && Clip.Points.IsEmpty())
	{
		Tell(LOCTEXT("NoPoints", "Follow a player, or place the free camera with R."));
		return false;
	}
	Clip.Camera = Camera;
	Clip.Slot = FollowedSlot;
	return true;
}

void ASweepSnipeReplayController::PlayClip()
{
	if (TakeCamera())
	{
		BeginClip(0.f);
	}
}

void ASweepSnipeReplayController::BeginClip(float LeadSeconds)
{
	bPlayingClip = false;
	if (Clip.Camera == EReplayCamera::Free)
	{
		SetCamera(EReplayCamera::Free);
	}
	else
	{
		Follow(Clip.Slot);
		SetCamera(Clip.Camera);
	}
	bWantPause = false;
	bPlayingClip = true;
	Jump(Clip.Start - LeadSeconds);
}

void ASweepSnipeReplayController::EndClip()
{
	FVector Location;
	FRotator Rotation;
	const bool bOnPath = GetPathView(Location, Rotation);
	bPlayingClip = false;
	if (bOnPath && GetSpectatorPawn())
	{
		GetSpectatorPawn()->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
		SetControlRotation(Rotation);
	}
}

bool ASweepSnipeReplayController::GetPathView(FVector& OutLocation, FRotator& OutRotation) const
{
	return bPlayingClip && Camera == EReplayCamera::Free && Replay::SamplePath(Clip.Points, GetTime(), OutLocation, OutRotation);
}

void ASweepSnipeReplayController::UpdateClip()
{
	if (bPlayingClip && !Target)
	{
		if (bExportWaiting && GetTime() >= Clip.Start)
		{
			bExportWaiting = false;
			const FString Title = FString::Printf(TEXT("%s, %s"), *Replay::FKill::LabelText(Clip.Label).ToString(), *UWorld::RemovePIEPrefix(GetWorld()->GetMapName()));
			Export = MakeShared<FVideoExport>(*GetWorld(), FVideoExport::MakeFileName(Title));
		}
		if (GetTime() >= FMath::Min(Clip.End, GetTotalTime() - 0.05f))
		{
			EndClip();
			bWantPause = true;
			if (Export)
			{
				Export->Stop();
				Writing = MoveTemp(Export);
				Export.Reset();
				Tell(LOCTEXT("Writing", "Writing the video."));
			}
		}
	}
	if (Writing && Writing->IsDone())
	{
		Tell(Writing->HasSucceeded() ? FText::Format(LOCTEXT("Exported", "Saved {0}"), FText::FromString(FPaths::ConvertRelativePathToFull(Writing->GetFile())))
			: LOCTEXT("ExportFailed", "Making the video failed. Is the disk full?"));
		UE_LOG(LogSweepSnipeReplay, Log, TEXT("%s"), *Notice.ToString());
		Writing.Reset();
	}
}

void ASweepSnipeReplayController::SuggestClip()
{
	const UReplayDownloads* Downloads = GetGameInstance()->GetSubsystem<UReplayDownloads>();
	const int32 Slot = Downloads && Downloads->GetOwnSlot() != INDEX_NONE ? Downloads->GetOwnSlot() : FollowedSlot;
	if (Suggested.IsEmpty() || SuggestedSlot != Slot)
	{
		Suggested = Replay::SuggestClips(Kills, Slot, GetTotalTime());
		SuggestedSlot = Slot;
		NextSuggested = 0;
	}
	if (Suggested.IsEmpty())
	{
		Tell(FText::Format(LOCTEXT("NoHighlights", "{0} has no kills to make a clip of."), GetPlayerText(Slot)));
		return;
	}
	Clip = Suggested[NextSuggested];
	Tell(FText::Format(LOCTEXT("Highlight", "Highlight {0} of {1}: {2}"), NextSuggested + 1, Suggested.Num(), Replay::FKill::LabelText(Clip.Label)));
	NextSuggested = (NextSuggested + 1) % Suggested.Num();
	BeginClip(0.f);
}

void ASweepSnipeReplayController::SaveClip()
{
	UReplayDownloads* Downloads = GetGameInstance()->GetSubsystem<UReplayDownloads>();
	const FGuid* Match = Downloads ? Downloads->GetMatch() : nullptr;
	if (!Match)
	{
		Tell(LOCTEXT("CantSave", "Only clips of your past matches can be saved."));
		return;
	}
	if (!TakeCamera())
	{
		return;
	}
	Clip.Id = FGuid::NewGuid();
	Clip.Match = *Match;
	Clip.Label = Replay::LabelFor(Kills, Clip.Camera == EReplayCamera::Free && Downloads->GetOwnSlot() != INDEX_NONE ? Downloads->GetOwnSlot() : Clip.Slot, Clip.Start, Clip.End);
	Tell(LOCTEXT("Saving", "Saving the clip."));
	Downloads->SaveClip(Clip, [Weak = TWeakObjectPtr<ASweepSnipeReplayController>(this)](const FText& Error)
	{
		if (Weak.IsValid())
		{
			Weak->Tell(Error.IsEmpty() ? LOCTEXT("Saved", "Saved. It's in your profile, under Clips.") : Error);
		}
	});
}

void ASweepSnipeReplayController::ExportClip()
{
	if (!FVideoWriter::IsSupported())
	{
		Tell(LOCTEXT("NoVideo", "This computer can't write videos. On Windows N, install Microsoft's Media Feature Pack."));
		return;
	}
	if (Writing || !TakeCamera())
	{
		return;
	}
	Clip.Label = Replay::LabelFor(Kills, Clip.Slot, Clip.Start, Clip.End);
	BeginClip(ExportLeadSeconds);
	bExportWaiting = true;
}

void ASweepSnipeReplayController::CancelExport()
{
	bExportWaiting = false;
	if (Export)
	{
		Export->Cancel();
		Export.Reset();
	}
}

FText ASweepSnipeReplayController::GetPlayerText(int32 Slot) const
{
	const UReplayDownloads* Downloads = GetGameInstance()->GetSubsystem<UReplayDownloads>();
	const int32 Own = Downloads ? Downloads->GetOwnSlot() : INDEX_NONE;
	if (Export && bHideNames && Slot != (Own != INDEX_NONE ? Own : FollowedSlot))
	{
		const ASweepSnipePlayerState* Hidden = GetPlayer(Slot);
		return Hidden && Hidden->IsTeammate(GetPlayer(Own != INDEX_NONE ? Own : FollowedSlot)) ? LOCTEXT("Teammate", "Teammate") : LOCTEXT("Opponent", "Opponent");
	}
	const ASweepSnipePlayerState* Who = GetPlayer(Slot);
	return Who ? FText::FromString(Who->GetPlayerName()) : FText::Format(LOCTEXT("Player", "Player {0}"), Slot + 1);
}

void ASweepSnipeReplayController::Tell(const FText& News)
{
	Notice = News;
	NoticeTime = FPlatformTime::Seconds();
}

FText ASweepSnipeReplayController::GetNotice() const
{
	return FPlatformTime::Seconds() - NoticeTime < NoticeSeconds ? Notice : FText::GetEmpty();
}

// ---------------------------------------------------------------------------------------------------------------------
// Shown

void ASweepSnipeReplayController::ToggleSweeps()
{
	bSweeps = !bSweeps;
	if (!bSweeps)
	{
		for (TActorIterator<AReplayShotActor> It(GetWorld()); It; ++It)
		{
			It->Destroy();
		}
	}
}

void ASweepSnipeReplayController::NoteHit(const UWorld& World, const APawn* Shooter, bool bKilled, bool bHeadshot)
{
	ASweepSnipeReplayController* Viewer = Get(World);
	if (Viewer && Shooter && Shooter == Viewer->GetWatched())
	{
		Viewer->LastHit = { World.GetTimeSeconds(), bKilled, bHeadshot };
	}
}

void ASweepSnipeReplayController::NoteShot(const UWorld& World, const APawn* Shooter, const FRecordedShot& Shot)
{
	ASweepSnipeReplayController* Viewer = Get(World);
	if (!Viewer || !Viewer->bSweeps || !IsNow(World, Shot.Time))
	{
		return;
	}
	AReplayShotActor::Draw(*Viewer->GetWorld(), Shot);

	Ballistics::FSweepSurface Surface;
	Surface.Prev.Direction = Shot.PrevDirection;
	Surface.Cur.Direction = Shot.CurDirection;
	const FText Result = Shot.bHeadshot ? LOCTEXT("ShotHead", "headshot") : Shot.bHit ? LOCTEXT("ShotBody", "hit") : LOCTEXT("ShotMiss", "miss");
	const ASweepSnipePlayerState* Who = Shooter ? Shooter->GetPlayerState<ASweepSnipePlayerState>() : nullptr;
	const FText Name = Who ? Viewer->GetPlayerText(Who->GetDuelSlot()) : FText::GetEmpty();
	const FText Swept = FText::AsNumber(Surface.SweepAngleDegrees(), &FNumberFormattingOptions().SetMaximumFractionalDigits(1));
	const int32 Milliseconds = FMath::RoundToInt(Shot.RewindSeconds * 1000.f);
	Viewer->ShotText = Milliseconds > 0
		? FText::Format(LOCTEXT("Shot", "{0}: {1}. Swept {2}\u00b0. The ghost is their target as they saw it, {3} ms late."), Name, Result, Swept, Milliseconds)
		: FText::Format(LOCTEXT("ShotNow", "{0}: {1}. Swept {2}\u00b0."), Name, Result, Swept);
	Viewer->ShotTextTime = World.GetTimeSeconds();
}

FText ASweepSnipeReplayController::GetShotText() const
{
	return bSweeps && GetWorld()->GetTimeSeconds() - ShotTextTime < AReplayShotActor::ShownSeconds ? ShotText : FText::GetEmpty();
}

void ASweepSnipeReplayController::Leave()
{
	// Between frames: it loads the main menu there and then, and the engine crashes if that's while this world ticks, as when a key is handled.
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(GetGameInstance(), [Game = GetGameInstance()](float)
	{
		UReplaySubsystem* Replays = UGameInstance::GetSubsystem<UReplaySubsystem>(Game);
		if (Replays && Replays->IsPlaying())
		{
			if (UReplayDownloads* Downloads = UGameInstance::GetSubsystem<UReplayDownloads>(Game))
			{
				Downloads->NoteLeaving();
			}
			Replays->StopReplay();
		}
		return false;
	}));
}

#undef LOCTEXT_NAMESPACE
