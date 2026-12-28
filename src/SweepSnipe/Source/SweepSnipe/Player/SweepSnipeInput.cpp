// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/SweepSnipeInput.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Player/KeyBinds.h"

namespace
{
	UInputAction* MakeAction(UObject* Outer, const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(Outer, Name);
		Action->ValueType = Type;
		return Action;
	}

	template <typename TModifier>
	TModifier* AddModifier(UInputMappingContext* Context, FEnhancedActionKeyMapping& Mapping)
	{
		TModifier* Modifier = NewObject<TModifier>(Context);
		Mapping.Modifiers.Add(Modifier);
		return Modifier;
	}
}

void USweepSnipeInput::Build()
{
	Move = MakeAction(this, TEXT("IA_Move"), EInputActionValueType::Axis2D);
	Look = MakeAction(this, TEXT("IA_Look"), EInputActionValueType::Axis2D);
	Jump = MakeAction(this, TEXT("IA_Jump"), EInputActionValueType::Boolean);
	Crouch = MakeAction(this, TEXT("IA_Crouch"), EInputActionValueType::Boolean);
	Fire = MakeAction(this, TEXT("IA_Fire"), EInputActionValueType::Boolean);
	Zoom = MakeAction(this, TEXT("IA_Zoom"), EInputActionValueType::Boolean);
	Reload = MakeAction(this, TEXT("IA_Reload"), EInputActionValueType::Boolean);
	SwitchWeapon = MakeAction(this, TEXT("IA_SwitchWeapon"), EInputActionValueType::Boolean);
	Grenade = MakeAction(this, TEXT("IA_Grenade"), EInputActionValueType::Boolean);
	Melee = MakeAction(this, TEXT("IA_Melee"), EInputActionValueType::Boolean);
	Menu = MakeAction(this, TEXT("IA_Menu"), EInputActionValueType::Boolean);
	Scores = MakeAction(this, TEXT("IA_Scores"), EInputActionValueType::Boolean);
	Talk = MakeAction(this, TEXT("IA_Talk"), EInputActionValueType::Boolean);

	UInputMappingContext* Context = NewObject<UInputMappingContext>(this, TEXT("IMC_MouseAndKeyboard"));
	MouseAndKeyboard = Context;

	auto Bind = [Context](const UInputAction* Action, EKeyBind Keys, bool bSwizzle = false, bool bNegate = false)
	{
		for (const FKey& Key : UKeyBinds::Get().GetKeys(Keys))
		{
			FEnhancedActionKeyMapping& Mapping = Context->MapKey(Action, Key);
			if (bSwizzle)
			{
				AddModifier<UInputModifierSwizzleAxis>(Context, Mapping);
			}
			if (bNegate)
			{
				AddModifier<UInputModifierNegate>(Context, Mapping);
			}
		}
	};

	// Move: forward and back on Y, left and right on X.
	Bind(Move, EKeyBind::MoveForward, true);
	Bind(Move, EKeyBind::MoveBack, true, true);
	Bind(Move, EKeyBind::MoveRight);
	Bind(Move, EKeyBind::MoveLeft, false, true);

	// Look: raw mouse counts; sensitivity is applied by the character.
	Context->MapKey(Look, EKeys::Mouse2D);

	Bind(Jump, EKeyBind::Jump);
	Bind(Crouch, EKeyBind::Crouch);
	Bind(Fire, EKeyBind::Fire);
	Bind(Zoom, EKeyBind::Zoom);
	Bind(Reload, EKeyBind::Reload);
	Bind(SwitchWeapon, EKeyBind::SwitchWeapon);
	Bind(Grenade, EKeyBind::Grenade);
	Bind(Melee, EKeyBind::Melee);
	Bind(Scores, EKeyBind::Scores);
	Bind(Talk, EKeyBind::Talk);
	// Always these, so there's a way out whatever the player binds.
	Context->MapKey(Menu, EKeys::Escape);
	Context->MapKey(Menu, EKeys::F10); // Escape ends Play In Editor.
}
