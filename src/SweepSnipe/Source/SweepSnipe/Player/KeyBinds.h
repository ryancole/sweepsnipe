// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "UObject/Object.h"
#include "KeyBinds.generated.h"

/** What a player can put on another key, in the order the settings show them. */
UENUM()
enum class EKeyBind : uint8
{
	MoveForward,
	MoveBack,
	MoveLeft,
	MoveRight,
	Jump,
	Crouch,
	Fire,
	Zoom,
	Reload,
	SwitchWeapon,
	Grenade,
	Melee,
	Scores,
	Talk,
	Count UMETA(Hidden),
};

/** The keys of one action. There's always at least one, and the first is the one the menus and the HUD name. */
USTRUCT()
struct FKeyBindKeys
{
	GENERATED_BODY()

	UPROPERTY() EKeyBind Action = EKeyBind::Count;
	UPROPERTY() TArray<FKey> Keys;
};

/**
 * The player's keys, kept in their GameUserSettings.ini. A match reads them when it's joined (USweepSnipeInput).
 *
 * Not Enhanced Input's own user settings: those take the names of mappings from assets, with no way to set them in C++, and
 * can't tell apart the four directions of one Move action without them.
 */
UCLASS(Config = GameUserSettings)
class SWEEPSNIPE_API UKeyBinds : public UObject
{
	GENERATED_BODY()

public:
	/** The ones in use. Call SaveConfig after changing them. */
	static UKeyBinds& Get() { return *GetMutableDefault<UKeyBinds>(); }

	static FText GetLabel(EKeyBind Action);
	static TArray<FKey> GetDefaultKeys(EKeyBind Action);
	/** Not a gamepad's, nor one the menus, the console or the window need. */
	static bool CanBind(const FKey& Key);

	TArray<FKey> GetKeys(EKeyBind Action) const;
	/** The first key's name. */
	FText GetKeyText(EKeyBind Action) const;
	/** All of its keys' names. */
	FText GetKeysText(EKeyBind Action) const;

	/**
	 * Puts Key in place of the action's first one. Whatever else used Key loses it, and gets the replaced one if it would have
	 * none left.
	 */
	void SetKey(EKeyBind Action, const FKey& Key);
	void ResetToDefaults() { Changed.Reset(); }

	/** Only actions whose keys aren't the default ones, so that players get new defaults for the rest. */
	UPROPERTY(Config)
	TArray<FKeyBindKeys> Changed;

private:
	void SetKeys(EKeyBind Action, const TArray<FKey>& Keys);
};
