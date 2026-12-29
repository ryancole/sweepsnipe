// Copyright Epic Games, Inc. All Rights Reserved.

#include "Replay/SweepSnipeReplayController.h"
#include "Combat/BallisticsMath.h"
#include "Combat/VitalsComponent.h"
#include "Components/InputComponent.h"
#include "Containers/Ticker.h"
#include "Effects/Blood.h"
#include "Effects/Corpse.h"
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
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/FloatingPawnMovement.h"
#include "GameFramework/SpectatorPawn.h"
#include "GameFramework/WorldSettings.h"
#include "Player/LocalPlayer.h"
#include "Player/SweepSnipeCharacter.h"
#include "Replay/ReplayDownloads.h"
#include "Replay/ReplayShot.h"
#include "ReplaySubsystem.h"
#include "UI/HudStyle.h"
#include "UI/SReplayViewer.h"
#include "UI/SSweepSnipeHud.h"

#define LOCTEXT_NAMESPACE "SweepSnipeReplay"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeReplay, Log, All);

using namespace SweepSnipe;

namespace
{
	constexpr float SkipSeconds = 5.f;
	/** Going to a kill goes this long before it. */
	constexpr float KillLeadSeconds = 3.f;
	constexpr float RecentKillSeconds = 3.f;
	/** A shot older than this when it arrives came with a jump in time. */
	constexpr float MaxShotAge = 0.5f;

	/** The camera behind a player: how far back and up (cm), and how far it keeps from walls. */
	constexpr double BehindCm = 260.0;
	constexpr double AboveCm = 45.0;
	constexpr float BehindRadius = 12.f;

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
	Super::EndPlay(Reason);
}

void ASweepSnipeReplayController::SetupInputComponent()
{
	Super::SetupInputComponent();
	const auto Bind = [this](const FKey& Key, TFunction<void()> Do)
	{
		FInputKeyBinding Binding(FInputChord(Key), IE_Pressed);
		Binding.bExecuteWhenPaused = true;
		Binding.KeyDelegate.GetDelegateForManualSet().BindWeakLambda(this, MoveTemp(Do));
		InputComponent->KeyBindings.Add(MoveTemp(Binding));
	};
	// Not those the engine's spectator flies with: W, A, S, D, Q, E and C. SReplayViewer lists these.
	Bind(EKeys::Zero, [this]() { SetCamera(EReplayCamera::Free); });
	Bind(EKeys::One, [this]() { Follow(0); });
	Bind(EKeys::Two, [this]() { Follow(1); });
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
	Bind(EKeys::Escape, [this]() { Leave(); });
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
	GetWorldSettings()->DemoPlayTimeDilation = Speed;
	UpdatePause();
	UpdateViewTarget();
}

// ---------------------------------------------------------------------------------------------------------------------
// Camera

void ASweepSnipeReplayController::SetCamera(EReplayCamera NewCamera)
{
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
	return Slot == INDEX_NONE ? HudStyle::Empty.CopyWithNewOpacity(1.f) : Slot == FollowedSlot ? HudStyle::Text : HudStyle::Foe;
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
	// It doesn't move while the world is paused.
	GetWorldSettings()->SetPauserPlayerState(nullptr);
	Replay->GotoTimeInSeconds(Time, FOnGotoTimeDelegate::CreateWeakLambda(this, [this](bool bSucceeded)
	{
		UE_CLOG(!bSucceeded, LogSweepSnipeReplay, Warning, TEXT("Couldn't go to %.1f s"), Target.Get(0.f));
		Target.Reset();
		ClearEffects();
		LastHit = FHit();
		ShotTextTime = -1000.0;
		if (NextTarget)
		{
			const float Next = *NextTarget;
			NextTarget.Reset();
			GoTo(Next);
		}
	}));
}

void ASweepSnipeReplayController::UpdatePause()
{
	// Kept up every frame: a jump in time replaces the player state it's kept with. The engine wants someone's, and we have none.
	const AGameStateBase* State = GetWorld()->GetGameState();
	APlayerState* Anyone = State && !State->PlayerArray.IsEmpty() ? ToRawPtr(State->PlayerArray[0]) : nullptr;
	GetWorldSettings()->SetPauserPlayerState(bWantPause && !Target ? Anyone : nullptr);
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
	if (!Viewer || !Viewer->bSweeps || Viewer->Target || Shot.Time < 0.f || FMath::Abs(Viewer->GetTime() - Shot.Time) > MaxShotAge)
	{
		return;
	}
	AReplayShotActor::Draw(*Viewer->GetWorld(), Shot);

	Ballistics::FSweepSurface Surface;
	Surface.Prev.Direction = Shot.PrevDirection;
	Surface.Cur.Direction = Shot.CurDirection;
	const FText Result = Shot.bHeadshot ? LOCTEXT("ShotHead", "headshot") : Shot.bHit ? LOCTEXT("ShotBody", "hit") : LOCTEXT("ShotMiss", "miss");
	const FText Name = FText::FromString(Shooter && Shooter->GetPlayerState() ? Shooter->GetPlayerState()->GetPlayerName() : FString());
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
