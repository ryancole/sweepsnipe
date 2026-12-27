// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/SweepSnipeInput.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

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

const FKey USweepSnipeInput::TalkKey = EKeys::V;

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

	// Move: W/S on Y, A/D on X.
	AddModifier<UInputModifierSwizzleAxis>(Context, Context->MapKey(Move, EKeys::W));
	{
		FEnhancedActionKeyMapping& S = Context->MapKey(Move, EKeys::S);
		AddModifier<UInputModifierSwizzleAxis>(Context, S);
		AddModifier<UInputModifierNegate>(Context, S);
	}
	Context->MapKey(Move, EKeys::D);
	AddModifier<UInputModifierNegate>(Context, Context->MapKey(Move, EKeys::A));

	// Look: raw mouse counts; sensitivity is applied by the character.
	Context->MapKey(Look, EKeys::Mouse2D);

	Context->MapKey(Jump, EKeys::SpaceBar);
	Context->MapKey(Crouch, EKeys::LeftControl);
	Context->MapKey(Crouch, EKeys::C);
	Context->MapKey(Fire, EKeys::LeftMouseButton);
	Context->MapKey(Zoom, EKeys::RightMouseButton);
	Context->MapKey(Reload, EKeys::R);
	Context->MapKey(SwitchWeapon, EKeys::Q);
	Context->MapKey(SwitchWeapon, EKeys::MouseScrollUp);
	Context->MapKey(SwitchWeapon, EKeys::MouseScrollDown);
	Context->MapKey(Grenade, EKeys::E);
	Context->MapKey(Melee, EKeys::F);
	Context->MapKey(Menu, EKeys::Escape);
	Context->MapKey(Menu, EKeys::F10); // Escape ends Play In Editor.
	Context->MapKey(Scores, EKeys::Tab);
	Context->MapKey(Talk, TalkKey);
}
