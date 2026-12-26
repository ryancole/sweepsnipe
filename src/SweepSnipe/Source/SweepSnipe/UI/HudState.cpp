// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/HudState.h"
#include "Combat/BallisticsMath.h"
#include "Combat/SweepSnipeSimSubsystem.h"
#include "Combat/VitalsComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/SweepSnipeGameState.h"
#include "Game/SweepSnipeTravelSubsystem.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Player/SweepSnipeCharacter.h"
#include "Settings/SweepSnipeSettings.h"
#include "UI/HudStyle.h"
#include "Weapons/GrenadeComponent.h"
#include "Weapons/SniperRifleComponent.h"

#define LOCTEXT_NAMESPACE "SweepSnipeHud"

using namespace SweepSnipe;

namespace
{
	/** Whether a shot straight down the aim would reach someone, with nothing in the way. */
	bool IsAimOnTarget(const UWorld& World, const ASweepSnipeCharacter& Character, const FVector& Direction)
	{
		const USweepSnipeSimSubsystem* Sim = World.GetSubsystem<USweepSnipeSimSubsystem>();
		if (!Sim)
		{
			return false;
		}
		TArray<Ballistics::FSectionCapsule> Capsules;
		Sim->GatherCapsules(-1.0, &Character, Capsules);
		const FVector Eye = Character.GetPawnViewLocation();
		const TArray<Ballistics::FSectionHit> Hits = Ballistics::ResolveRay(Eye, Direction, USweepSnipeSettings::Get().HitscanRangeCm(), Capsules);
		if (Hits.IsEmpty())
		{
			return false;
		}
		// Blocked by the same things that stop bullets.
		FCollisionQueryParams Params(SCENE_QUERY_STAT(SweepSnipeHudAim), /*bTraceComplex*/ true);
		Params.AddIgnoredActor(&Character);
		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(ECC_WorldStatic);
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
		FHitResult Blocker;
		return !World.LineTraceSingleByObjectType(Blocker, Eye, Hits[0].Location, Objects, Params);
	}
}

void FHudState::Update(const APlayerController& PC)
{
	const UWorld* World = PC.GetWorld();
	Time = World->GetTimeSeconds();
	Message = Detail = SecondDetail = FText::GetEmpty();
	MessageColor = HudStyle::Text;
	Blips.Reset();

	const ASweepSnipeCharacter* Character = Cast<ASweepSnipeCharacter>(PC.GetPawn());
	const bool bHasCharacter = Character && Character->GetRifle() && Character->GetGrenades() && Character->GetVitals();
	bDead = bHasCharacter && Character->GetVitals()->IsDead();
	bAlive = bHasCharacter && !bDead;
	if (LastCharacter != Character)
	{
		LastCharacter = Character;
		ShieldFlash = FShieldFlash();
		Tracks.Reset();
	}
	if (bHasCharacter)
	{
		// Dead too: a grenade can still hit after its thrower has died.
		const USniperRifleComponent& Rifle = *Character->GetRifle();
		const UGrenadeComponent& Grenades = *Character->GetGrenades();
		const bool bGrenade = Grenades.GetLastHitConfirmTime() > Rifle.GetLastHitConfirmTime();
		HitTime = bGrenade ? Grenades.GetLastHitConfirmTime() : Rifle.GetLastHitConfirmTime();
		bHitKilled = bGrenade ? Grenades.WasLastHitKill() : Rifle.WasLastHitKill();
		bHitHeadshot = !bGrenade && Rifle.WasLastHitHeadshot();
	}
	if (bAlive)
	{
		UpdateCharacter(PC, *Character);
		UpdateTracker(PC, *Character);
	}
	UpdateDuel(PC);
}

void FHudState::UpdateCharacter(const APlayerController& PC, const ASweepSnipeCharacter& Character)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	ShieldFraction = Character.GetVitals()->GetShieldFraction();
	bShieldFlashing = ShieldFlash.Update(ShieldFraction, Settings.LowShieldWarningFraction);

	const USniperRifleComponent& Rifle = *Character.GetRifle();
	MagazineAmmo = Rifle.GetMagazineAmmo();
	MagazineSize = Settings.MagazineSize;
	ReserveAmmo = Rifle.GetReserveAmmo();
	bReloading = Rifle.IsReloading();
	bScoped = Rifle.IsScoped();
	Magnification = Rifle.GetMagnification();
	SpreadDegrees = Settings.SpreadUnscopedDegrees;
	FieldOfView = Settings.BaseFieldOfView;
	GrenadeCount = Character.GetGrenades()->GetCount();
	bOnTarget = IsAimOnTarget(*PC.GetWorld(), Character, PC.GetControlRotation().Vector());
}

void FHudState::UpdateTracker(const APlayerController& PC, const ASweepSnipeCharacter& Character)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	TrackerRangeMetres = Settings.MotionTrackerRangeMetres;

	for (TActorIterator<ACharacter> It(PC.GetWorld()); It; ++It)
	{
		const UVitalsComponent* Vitals = *It != &Character ? It->FindComponentByClass<UVitalsComponent>() : nullptr;
		if (!Vitals)
		{
			continue;
		}
		const int32 Known = Tracks.IndexOfByPredicate([&It](const FTrack& Track) { return Track.Actor == *It; });
		if (Vitals->IsDead())
		{
			if (Known != INDEX_NONE)
			{
				Tracks.RemoveAtSwap(Known);
			}
		}
		else if (It->GetVelocity().Size() >= Settings.MotionTrackerMinSpeed)
		{
			FTrack& Track = Known != INDEX_NONE ? Tracks[Known] : Tracks.AddDefaulted_GetRef();
			Track = { *It, It->GetActorLocation(), Time };
		}
	}

	const float FadeSeconds = FMath::Max(Settings.MotionTrackerFadeSeconds, UE_KINDA_SMALL_NUMBER);
	Tracks.RemoveAllSwap([this, FadeSeconds](const FTrack& Track) { return !Track.Actor.IsValid() || Time - Track.Time > FadeSeconds; });
	for (const FTrack& Track : Tracks)
	{
		FBlip Blip;
		if (FindTrackerPosition(Character.GetActorLocation(), PC.GetControlRotation().Yaw, Track.Location, TrackerRangeMetres * 100.f, Blip.Position))
		{
			Blip.Opacity = 1.f - float(Time - Track.Time) / FadeSeconds;
			Blips.Add(Blip);
		}
	}
}

void FHudState::UpdateDuel(const APlayerController& PC)
{
	const ASweepSnipeGameState* State = PC.GetWorld()->GetGameState<ASweepSnipeGameState>();
	const ASweepSnipePlayerState* Mine = PC.GetPlayerState<ASweepSnipePlayerState>();
	bDuel = State && State->IsDuel() && Mine;
	if (!bDuel)
	{
		return;
	}

	FScore Me;
	Me.Kills = FMath::RoundToInt(Mine->GetScore());
	Me.bMine = Me.bPresent = true;
	FScore Them;
	for (const APlayerState* Other : State->PlayerArray)
	{
		const ASweepSnipePlayerState* Duelist = Cast<ASweepSnipePlayerState>(Other);
		if (Duelist && Duelist != Mine && Duelist->GetDuelSlot() != INDEX_NONE)
		{
			Them.Kills = FMath::RoundToInt(Duelist->GetScore());
			Them.bPresent = true;
		}
	}
	const bool bTheyLead = Them.Kills > Me.Kills;
	Scores[0] = bTheyLead ? Them : Me;
	Scores[1] = bTheyLead ? Me : Them;
	KillsToWin = FMath::Max(1, State->GetKillsToWin());
	Mode = FText::Format(LOCTEXT("Mode", "Duel to {0}"), KillsToWin);

	const bool bWarmUp = State->GetDuelPhase() == EDuelPhase::WaitingForPlayers;
	Clock = bWarmUp ? LOCTEXT("WarmUp", "Warm-up") : FText::AsCultureInvariant(FormatClock(State->GetMatchSeconds()));

	const int32 MySlot = Mine->GetDuelSlot();
	const int32 Seconds = FMath::Max(1, FMath::CeilToInt(State->GetPhaseTimeLeft()));
	switch (State->GetDuelPhase())
	{
	case EDuelPhase::WaitingForPlayers:
		Message = Them.bPresent ? LOCTEXT("Starting", "Starting") : LOCTEXT("Waiting", "Waiting for an opponent");
		Detail = LOCTEXT("WarmUpDetail", "Warm-up: kills don't count");
		if (const USweepSnipeTravelSubsystem* Travel = UGameInstance::GetSubsystem<USweepSnipeTravelSubsystem>(PC.GetGameInstance()); Travel && !Travel->GetHostInfo().IsEmpty())
		{
			SecondDetail = Travel->GetJoinCode().IsEmpty() ? Travel->GetHostInfo()
				: FText::Format(LOCTEXT("Invite", "{0}  (Esc to invite a friend)"), Travel->GetHostInfo());
		}
		break;
	case EDuelPhase::Countdown:
		Message = FText::Format(LOCTEXT("Countdown", "Round starts in {0}"), Seconds);
		break;
	case EDuelPhase::RoundOver:
	{
		const int32 Scorer = State->GetLastScorerSlot();
		if (Scorer == INDEX_NONE)
		{
			Message = LOCTEXT("RoundOver", "Round over");
		}
		else
		{
			const bool bMine = Scorer == MySlot;
			Message = bMine ? LOCTEXT("YouScored", "You scored") : LOCTEXT("TheyScored", "Opponent scored");
			MessageColor = bMine ? HudStyle::Good : HudStyle::Foe;
		}
		break;
	}
	case EDuelPhase::MatchOver:
	{
		const bool bWon = State->GetWinnerSlot() == MySlot;
		Message = bWon ? LOCTEXT("Win", "YOU WIN") : LOCTEXT("Lose", "YOU LOSE");
		MessageColor = bWon ? HudStyle::Good : HudStyle::Foe;
		Detail = FText::Format(LOCTEXT("NewMatch", "New match in {0}"), Seconds);
		break;
	}
	default:
		break;
	}
}

#undef LOCTEXT_NAMESPACE
