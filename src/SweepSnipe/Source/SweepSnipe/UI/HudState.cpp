// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/HudState.h"
#include "Combat/BallisticsMath.h"
#include "Combat/DamageSectionsComponent.h"
#include "Combat/SweepSnipeSimSubsystem.h"
#include "Combat/VitalsComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/SweepSnipeGameState.h"
#include "GameFramework/PlayerController.h"
#include "Player/SweepSnipeCharacter.h"
#include "Player/SweepSnipePlayerController.h"
#include "Replay/SweepSnipeReplayController.h"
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
	 * nothing; OutPlayer is whoever alive it is, if anyone. Without bWantWorld, only someone in plain sight counts.
	 */
	float FindAimDistance(const UWorld& World, const ASweepSnipeCharacter& Character, const FVector& Direction, float Range, bool bWantWorld, const AActor*& OutPlayer)
	{
		OutPlayer = nullptr;
		const FVector Eye = Character.GetPawnViewLocation();
		TArray<Ballistics::FSectionHit> Hits;
		const USweepSnipeSimSubsystem* Sim = World.GetSubsystem<USweepSnipeSimSubsystem>();
		if (Sim)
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
		if (Hits.IsEmpty())
		{
			return -1.f;
		}
		const UDamageSectionsComponent* Target = Sim->GetTarget(Hits[0].TargetIndex);
		OutPlayer = Target ? Target->GetOwner() : nullptr;
		return Hits[0].Distance;
	}
}

FHudState::FSubject::FSubject(const APlayerController& PC)
	: Replay(Cast<ASweepSnipeReplayController>(&PC))
{
	if (!Replay)
	{
		Character = Cast<ASweepSnipeCharacter>(PC.GetPawn());
		Player = PC.GetPlayerState<ASweepSnipePlayerState>();
		Aim = PC.GetControlRotation();
		return;
	}
	Character = Replay->GetWatched();
	Player = Replay->GetPlayer(Replay->GetFollowed());
	FVector Eye;
	if (Character && !Character->GetRecordedView(Eye, Aim))
	{
		Aim = Character->GetViewRotation();
	}
}

void FHudState::Update(const APlayerController& PC)
{
	const FSubject Subject(PC);
	bHidden = Subject.Replay && !Subject.Replay->IsUIShown();
	const UWorld* World = PC.GetWorld();
	Time = World->GetTimeSeconds();
	Message = Detail = MeleeKill = FText::GetEmpty();
	MessageColor = HudStyle::Text;

	const ASweepSnipeCharacter* Character = Subject.Character;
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
	if (Subject.Replay)
	{
		UpdateReplayHit(Subject);
	}
	if (bAlive)
	{
		UpdateCharacter(Subject, *Character);
	}
	UpdateNotices(PC);
	UpdateVoices(PC);
	UpdateDuel(PC, Subject);
	UpdateTeammates(PC, Subject);
	UpdateScoreLines(PC);
}

void FHudState::UpdateReplayHit(const FSubject& Subject)
{
	const ASweepSnipeReplayController::FHit& Hit = Subject.Replay->GetLastHit();
	HitTime = Hit.Time;
	bHitKilled = Hit.bKilled;
	bHitHeadshot = Hit.bHeadshot;
	const Replay::FKill* Kill = Subject.Replay->GetRecentKill();
	if (Subject.Character && Kill && Kill->Weapon == EWeaponKind::Melee && Kill->Killer == Subject.Replay->GetFollowed() && Subject.Replay->GetTime() - Kill->Time < MeleeKillSeconds)
	{
		MeleeKill = Kill->Highlight == EAnnouncement::Backstab ? LOCTEXT("MeleeKillBehind", "BACKSTAB") : LOCTEXT("MeleeKill", "KNOCKDOWN");
	}
}

void FHudState::UpdateCharacter(const FSubject& Subject, const ASweepSnipeCharacter& Character)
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
	const FRotator Aim = Subject.Aim;
	AimPitch = Aim.Pitch;
	const AActor* Player = nullptr;
	const float Reach = bScoped ? Settings.MaxRangeCm() : Settings.HitscanRangeCm();
	AimDistance = FindAimDistance(*Character.GetWorld(), Character, Aim.Vector(), Reach, bScoped, Player);
	const bool bOnPlayer = Player && AimDistance <= Settings.HitscanRangeCm();
	bOnTeammate = bOnPlayer && ASweepSnipePlayerState::AreTeammates(&Character, Player);
	bOnTarget = bOnPlayer && !bOnTeammate;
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

void FHudState::UpdateDuel(const APlayerController& PC, const FSubject& Subject)
{
	const ASweepSnipeGameState* State = PC.GetWorld()->GetGameState<ASweepSnipeGameState>();
	const ASweepSnipePlayerState* Mine = Subject.Player;
	bInLobby = State && State->IsInLobby();
	bDuel = State && State->IsDuel() && Mine;
	if (!bDuel)
	{
		return;
	}

	const int32 MyTeam = Mine->GetTeam();
	const int32 TheirTeam = 1 - MyTeam;
	const bool bTeams = State->HasTeammates();
	Scores[0] = { MyTeam, State->GetTeamScore(MyTeam), true, true };
	Scores[1] = { TheirTeam, State->GetTeamScore(TheirTeam), false, !State->GetTeamPlayers(TheirTeam).IsEmpty() };
	KillsToWin = FMath::Max(1, State->GetKillsToWin());
	Mode = bTeams ? FText::Format(LOCTEXT("TeamMode", "{0} v {1} to {2}"), State->GetTeamPlayers(MyTeam).Num(), State->GetTeamPlayers(TheirTeam).Num(), KillsToWin)
		: FText::Format(LOCTEXT("Mode", "Duel to {0}"), KillsToWin);

	Clock = FText::AsCultureInvariant(FormatClock(State->GetMatchSeconds()));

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
		const int32 WinnerTeam = State->GetWinnerTeam();
		const bool bWon = WinnerTeam == MyTeam;
		if (Subject.Replay)
		{
			const TArray<const ASweepSnipePlayerState*> Winners = State->GetTeamPlayers(WinnerTeam);
			Message = Winners.IsEmpty() ? FText::GetEmpty() : FText::Format(LOCTEXT("Winner", "{0} WINS"),
				bTeams ? ASweepSnipeGameState::GetTeamText(WinnerTeam).ToUpper() : Subject.Replay->GetPlayerText(Winners[0]->GetDuelSlot()));
			MessageColor = bWon ? HudStyle::Good : HudStyle::Foe;
			break;
		}
		Message = bTeams ? (bWon ? LOCTEXT("TeamWin", "YOUR TEAM WINS") : LOCTEXT("TeamLose", "YOUR TEAM LOSES")) : bWon ? LOCTEXT("Win", "YOU WIN") : LOCTEXT("Lose", "YOU LOSE");
		MessageColor = bWon ? HudStyle::Good : HudStyle::Foe;
		Detail = FText::Format(LOCTEXT("BackToLobby", "Back to the lobby in {0}"), Seconds);
		break;
	}
	default:
		break;
	}
}

void FHudState::UpdateTeammates(const APlayerController& PC, const FSubject& Subject)
{
	Teammates.Reset();
	int32 Width = 0;
	int32 Height = 0;
	PC.GetViewportSize(Width, Height);
	if (!Subject.Player || (Subject.Replay && !Subject.Character) || Width <= 0 || Height <= 0)
	{
		return;
	}
	for (TActorIterator<ASweepSnipeCharacter> It(PC.GetWorld()); It; ++It)
	{
		const APlayerState* Player = It->GetPlayerState();
		if (!Player || It->GetVitals()->IsDead() || !Subject.Player->IsTeammate(Player))
		{
			continue;
		}
		constexpr double AboveHeadCm = 34.0;
		FVector2D Pixels;
		if (PC.ProjectWorldLocationToScreen(It->GetHeadCenter() + FVector(0.0, 0.0, AboveHeadCm), Pixels, true))
		{
			Teammates.Add({ FText::FromString(Player->GetPlayerName()), Pixels / FVector2D(Width, Height) });
		}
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
			const bool bSameTeam = Mine && Mine->IsTeammate(Player);
			ScoreLines.Add({ Player->GetPlayerName(), Player->GetKills(), Player->GetDeaths(), Player->GetAssists(), Player == Mine, Player == Mine || bSameTeam, Player->GetTeam() });
		}
	}
	RankScores(ScoreLines);
}

#undef LOCTEXT_NAMESPACE
