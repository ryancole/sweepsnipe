// Copyright Epic Games, Inc. All Rights Reserved.

#include "Settings/SweepSnipeMatchSettings.h"

USweepSnipeMatchSettings::USweepSnipeMatchSettings()
{
	EasyBot.ReactionSeconds = 0.6f;
	EasyBot.AimSeconds = 0.95f;
	EasyBot.AimErrorDegrees = 2.4f;
	EasyBot.SweepDegrees = 2.f;
	EasyBot.TimingErrorSeconds = 0.025f;
	EasyBot.TurnDegreesPerSecond = 220.f;
	EasyBot.TrackingLagSeconds = 0.2f;
	EasyBot.GrenadeChance = 0.2f;
	EasyBot.MeleeReactionSeconds = 0.6f;
	// NormalBot is FBotSkill's own defaults.
	HardBot.ReactionSeconds = 0.2f;
	HardBot.AimSeconds = 0.25f;
	HardBot.AimErrorDegrees = 0.6f;
	HardBot.SweepDegrees = 4.f;
	HardBot.TimingErrorSeconds = 0.006f;
	HardBot.TurnDegreesPerSecond = 700.f;
	HardBot.TrackingLagSeconds = 0.08f;
	HardBot.GrenadeChance = 0.6f;
	HardBot.MeleeReactionSeconds = 0.15f;
	BotNames = { TEXT("Bishop"), TEXT("Juniper"), TEXT("Moth"), TEXT("Tallow"), TEXT("Wren"), TEXT("Cinder"), TEXT("Osprey"), TEXT("Flint") };
}
