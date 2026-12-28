// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "SweepSnipeInput.generated.h"

class UInputAction;
class UInputMappingContext;

/**
 * Enhanced Input actions and the mouse-and-keyboard mapping, built in C++ at runtime so there are no binary input
 * assets to review. The keys are the player's (UKeyBinds). Gamepad comes later with its own tuning.
 */
UCLASS(Transient)
class SWEEPSNIPE_API USweepSnipeInput : public UObject
{
	GENERATED_BODY()

public:
	/** Build the actions and the mapping context, with the keys as they are now. */
	void Build();

	UPROPERTY() TObjectPtr<UInputAction> Move;
	UPROPERTY() TObjectPtr<UInputAction> Look;
	UPROPERTY() TObjectPtr<UInputAction> Jump;
	UPROPERTY() TObjectPtr<UInputAction> Crouch;
	UPROPERTY() TObjectPtr<UInputAction> Fire;
	UPROPERTY() TObjectPtr<UInputAction> Zoom;
	UPROPERTY() TObjectPtr<UInputAction> Reload;
	UPROPERTY() TObjectPtr<UInputAction> SwitchWeapon;
	UPROPERTY() TObjectPtr<UInputAction> Grenade;
	UPROPERTY() TObjectPtr<UInputAction> Melee;
	/** Opens the in-match menu. Bound by the player controller, so it works without a pawn. */
	UPROPERTY() TObjectPtr<UInputAction> Menu;
	/** Shows the score screen while held. Also bound by the player controller. */
	UPROPERTY() TObjectPtr<UInputAction> Scores;

	/** Talks while held, with push to talk. Also bound by the player controller; the menus look for the key themselves. */
	UPROPERTY() TObjectPtr<UInputAction> Talk;

	UPROPERTY() TObjectPtr<UInputMappingContext> MouseAndKeyboard;
};
