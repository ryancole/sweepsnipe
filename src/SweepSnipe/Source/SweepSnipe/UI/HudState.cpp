// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/HudState.h"
#include "Combat/BallisticsMath.h"
#include "Combat/SweepSnipeSimSubsystem.h"
#include "Combat/VitalsComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Player/SweepSnipeCharacter.h"
#include "Player/SweepSnipePlayerController.h"
#include "Settings/SweepSnipeSettings.h"
#include "UI/HudStyle.h"
#include "Weapons/GrenadeComponent.h"
#include "Weapons/MeleeComponent.h"
#include "Weapons/RocketLauncherComponent.h"
#include "Weapons/SniperRifleComponent.h"
#include "Weapons/WeaponSlotsComponent.h"

#define LOCTEXT_NAMESPACE "SweepSnipeHud"

using namespace SweepSnipe;

namespace
{
	/** How long a melee kill is named for. */
	constexpr double MeleeKillSeconds = 2.0;

	/** How long a server message shows, and how much of that it spends fading out. */
	constexpr double NoticeSeconds = 6.0;
	constexpr double NoticeFadeSeconds = 1.0;

	/**
	 * Follows a shot straight down the aim to the first thing it would reach within Range. Returns the distance, or -1 for
	 * nothing; bOutPlayer says whether it's someone alive. Without bWantWorld, only someone in plain sight counts.
	 */
	float FindAimDistance(const UWorld& World, const ASweepSnipeCharacter& Character, const FVector& Direction, float Range, bool bWantWorld, bool& bOutPlayer)
	{
		bOutPlayer = false;
		const FVector Eye = Character.GetPawnViewLocation();
		TArray<Ballistics::FSectionHit> Hits;
		if (const USweepSnipeSimSubsystem* Sim = World.GetSubsystem<USweepSnipeSimSubsystem>())
		{
			TArray<Ballistics::FSectionCapsule> Capsules;
			Sim->GatherCapsules(-1.0, &Character, Capsules);
			Hits = Ballistics::ResolveRay(Eye, Direction, Range, Capsules);
		}
		if (Hits.IsEmpty() && !bWantWorld)
		{
			return -1.f;
		}
		// Blocked by the same things that stop bullets.
		FCollisionQueryParams Params(SCENE_QUERY_STAT(SweepSnipeHudAim), /*bTraceComplex*/ true);
		Params.AddIgnoredActor(&Character);
		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(ECC_WorldStatic);
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
		FHitResult Blocker;
		const FVector End = Hits.IsEmpty() ? Eye + Direction * Range : Hits[0].Location;
		if (World.LineTraceSingleByObjectType(Blocker, Eye, End, Objects, Params))
		{
			return Blocker.Distance;
		}
		bOutPlayer = !Hits.IsEmpty();
		return bOutPlayer ? Hits[0].Distance : -1.f;
	}
}

void FHudState::Update(const APlayerController& PC)
{
	const UWorld* World = PC.GetWorld();
	Time = World->GetTimeSeconds();
	Message = Detail = MeleeKill = FText::GetEmpty();
	MessageColor = HudStyle::Text;
	Blips.Reset();

	const ASweepSnipeCharacter* Character = Cast<ASweepSnipeCharacter>(PC.GetPawn());
	const bool bHasCharacter = Character && Character->GetRifle() && Character->GetGrenades() && Character->GetMelee() && Character->GetVitals();
	const bool bWasDead = bDead;
	bDead = bHasCharacter && Character->GetVitals()->IsDead();
	if (bDead && !bWasDead)
	{
		DeathTime = Time;
	}
	bAlive = bHasCharacter && !bDead;
	if (LastCharacter != Character)
	{
		LastCharacter = Character;
		ShieldFlash = FShieldFlash();
		Tracks.Reset();
	}
	if (bHasCharacter)
	{
		// Dead too: a grenade or a rocket can still hit after whoever sent it has died.
		const USniperRifleComponent& Rifle = *Character->GetRifle();
		const UGrenadeComponent& Grenades = *Character->GetGrenades();
		const bool bGrenade = Grenades.GetLastHitConfirmTime() > Rifle.GetLastHitConfirmTime();
		HitTime = bGrenade ? Grenades.GetLastHitConfirmTime() : Rifle.GetLastHitConfirmTime();
		bHitKilled = bGrenade ? Grenades.WasLastHitKill() : Rifle.WasLastHitKill();
		bHitHeadshot = !bGrenade && Rifle.WasLastHitHeadshot();
		if (const URocketLauncherComponent& Launcher = *Character->GetLauncher(); Launcher.GetLastHitConfirmTime() > HitTime)
		{
			HitTime = Launcher.GetLastHitConfirmTime();
			bHitKilled = Launcher.WasLastHitKill();
			bHitHeadshot = false;
		}
		const UMeleeComponent& Melee = *Character->GetMelee();
		if (Melee.GetLastHitConfirmTime() > HitTime)
		{
			HitTime = Melee.GetLastHitConfirmTime();
			bHitKilled = Melee.WasLastHitKill();
			bHitHeadshot = false;
		}
		if (Melee.WasLastHitKill() && Time - Melee.GetLastHitConfirmTime() < MeleeKillSeconds)
		{
			MeleeKill = Melee.WasLastHitFromBehind() ? LOCTEXT("MeleeKillBehind", "BACKSTAB") : LOCTEXT("MeleeKill", "KNOCKDOWN");
		}
	}
	if (bAlive)
	{
		UpdateCharacter(PC, *Character);
		UpdateTracker(PC, *Character);
	}
	UpdateNotices(PC);
	UpdateVoices(PC);
	UpdateDuel(PC);
	UpdateScoreLines(PC);
}

void FHudState::UpdateCharacter(const APlayerController& PC, const ASweepSnipeCharacter& Character)
{
	const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
	ShieldFraction = Character.GetVitals()->GetShieldFraction();
	bShieldFlashing = ShieldFlash.Update(ShieldFraction, Settings.LowShieldWarningFraction);

	const UGunComponent& Gun = *Character.GetHeldGun();
	bLauncherHeld = Character.GetWeaponSlots()->GetHeld() == EHeldWeapon::Launcher;
	bLauncherCarried = Character.GetLauncher()->IsCarried();
	MagazineAmmo = Gun.GetMagazineAmmo();
	MagazineSize = Gun.GetStats().MagazineSize;
	ReserveAmmo = Gun.GetReserveAmmo();
	bReloading = Gun.IsReloading();
	bScoped = Gun.IsScoped();
	Magnification = Gun.GetMagnification();
	SpreadDegrees = bLauncherHeld ? 0.f : Settings.SpreadUnscopedDegrees;
	FieldOfView = Settings.BaseFieldOfView;
	GrenadeCount = Character.GetGrenades()->GetCount();

	// The scope reads the range to anything a bullet could reach; the crosshair only cares about hitscan range.
	const FRotator Aim = PC.GetControlRotation();
	AimPitch = Aim.Pitch;
	bool bPlayer = false;
	const float Reach = bScoped ? Settings.MaxRangeCm() : Settings.HitscanRangeCm();
	AimDistance = FindAimDistance(*PC.GetWorld(), Character, Aim.Vector(), Reach, bScoped, bPlayer);
	bOnTarget = bPlayer && AimDistance <= Settings.HitscanRangeCm();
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

void FHudState::UpdateNotices(const APlayerController& PC)
{
	Notices.Reset();
	const ASweepSnipeGameState* State = PC.GetWorld()->GetGameState<ASweepSnipeGameState>();
	if (!State)
	{
		return;
	}
	for (const FServerMessage& Sent : State->GetServerMessages())
	{
		const double Left = Sent.Time + NoticeSeconds - Time;
		if (Left > 0.0)
		{
			Notices.Add({ Sent.Text, float(FMath::Min(1.0, Left / NoticeFadeSeconds)) });
		}
	}
}

void FHudState::UpdateVoices(const APlayerController& PC)
{
	Voices.Reset();
	const ASweepSnipePlayerController* Controller = Cast<ASweepSnipePlayerController>(&PC);
	const AGameStateBase* State = PC.GetWorld()->GetGameState();
	if (!Controller || !State)
	{
		return;
	}
	for (const APlayerState* Other : State->PlayerArray)
	{
		const ASweepSnipePlayerState* Player = Cast<ASweepSnipePlayerState>(Other);
		if (Player && Voices.Num() < MaxVoices && Controller->IsTalking(*Player))
		{
			Voices.Add(FText::FromString(Player->GetPlayerName()));
		}
	}
}

void FHudState::UpdateDuel(const APlayerController& PC)
{
	const ASweepSnipeGameState* State = PC.GetWorld()->GetGameState<ASweepSnipeGameState>();
	const ASweepSnipePlayerState* Mine = PC.GetPlayerState<ASweepSnipePlayerState>();
	bInLobby = State && State->IsInLobby();
	bDuel = State && State->IsDuel() && Mine;
	if (!bDuel)
	{
		return;
	}

	FScore Me;
	Me.Kills = Mine->GetKills();
	Me.bMine = Me.bPresent = true;
	FScore Them;
	for (const APlayerState* Other : State->PlayerArray)
	{
		const ASweepSnipePlayerState* Duelist = Cast<ASweepSnipePlayerState>(Other);
		if (Duelist && Duelist != Mine && Duelist->GetDuelSlot() != INDEX_NONE)
		{
			Them.Kills = Duelist->GetKills();
			Them.bPresent = true;
		}
	}
	Scores[0] = Me;
	Scores[1] = Them;
	KillsToWin = FMath::Max(1, State->GetKillsToWin());
	Mode = FText::Format(LOCTEXT("Mode", "Duel to {0}"), KillsToWin);

	Clock = FText::AsCultureInvariant(FormatClock(State->GetMatchSeconds()));

	const int32 MySlot = Mine->GetDuelSlot();
	const int32 Seconds = FMath::Max(1, FMath::CeilToInt(State->GetPhaseTimeLeft()));
	switch (State->GetDuelPhase())
	{
	case EDuelPhase::Countdown:
		Message = FText::Format(LOCTEXT("Countdown", "Match starts in {0}"), Seconds);
		break;
	case EDuelPhase::Playing:
		if (bDead)
		{
			const double Left = USweepSnipeSettings::Get().RespawnSeconds - (Time - DeathTime);
			Message = FText::Format(LOCTEXT("Respawn", "Respawning in {0}"), FMath::Max(1, FMath::CeilToInt(Left)));
		}
		break;
	case EDuelPhase::MatchOver:
	{
		const bool bWon = State->GetWinnerSlot() == MySlot;
		Message = bWon ? LOCTEXT("Win", "YOU WIN") : LOCTEXT("Lose", "YOU LOSE");
		MessageColor = bWon ? HudStyle::Good : HudStyle::Foe;
		Detail = FText::Format(LOCTEXT("BackToLobby", "Back to the lobby in {0}"), Seconds);
		break;
	}
	default:
		break;
	}
}

void FHudState::UpdateScoreLines(const APlayerController& PC)
{
	const ASweepSnipePlayerController* Controller = Cast<ASweepSnipePlayerController>(&PC);
	const ASweepSnipeGameState* State = PC.GetWorld()->GetGameState<ASweepSnipeGameState>();
	bScoresShown = Controller && Controller->AreScoresShown() && State;
	if (!bScoresShown)
	{
		return;
	}
	ScoreLines.Reset();
	const ASweepSnipePlayerState* Mine = PC.GetPlayerState<ASweepSnipePlayerState>();
	for (const APlayerState* Other : State->PlayerArray)
	{
		const ASweepSnipePlayerState* Player = Cast<ASweepSnipePlayerState>(Other);
		// In a duel, someone without a slot is on their way in or out.
		if (Player && (!State->IsDuel() || Player->GetDuelSlot() != INDEX_NONE))
		{
			const bool bSameTeam = Mine && Player->GetTeam() != INDEX_NONE && Player->GetTeam() == Mine->GetTeam();
			ScoreLines.Add({ Player->GetPlayerName(), Player->GetKills(), Player->GetDeaths(), Player->GetAssists(), Player == Mine, Player == Mine || bSameTeam, Player->GetTeam() });
		}
	}
	RankScores(ScoreLines);
}

#undef LOCTEXT_NAMESPACE
