// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/KeyBinds.h"

#define LOCTEXT_NAMESPACE "SweepSnipeKeyBinds"

FText UKeyBinds::GetLabel(EKeyBind Action)
{
	switch (Action)
	{
	case EKeyBind::MoveForward: return LOCTEXT("MoveForward", "Move forward");
	case EKeyBind::MoveBack: return LOCTEXT("MoveBack", "Move back");
	case EKeyBind::MoveLeft: return LOCTEXT("MoveLeft", "Move left");
	case EKeyBind::MoveRight: return LOCTEXT("MoveRight", "Move right");
	case EKeyBind::Jump: return LOCTEXT("Jump", "Jump");
	case EKeyBind::Crouch: return LOCTEXT("Crouch", "Crouch");
	case EKeyBind::Fire: return LOCTEXT("Fire", "Fire");
	case EKeyBind::Zoom: return LOCTEXT("Zoom", "Zoom");
	case EKeyBind::Reload: return LOCTEXT("Reload", "Reload");
	case EKeyBind::SwitchWeapon: return LOCTEXT("SwitchWeapon", "Switch weapon");
	case EKeyBind::Grenade: return LOCTEXT("Grenade", "Throw grenade");
	case EKeyBind::Melee: return LOCTEXT("Melee", "Melee");
	case EKeyBind::Scores: return LOCTEXT("Scores", "Show scores");
	case EKeyBind::Talk: return LOCTEXT("Talk", "Push to talk");
	default: return FText::GetEmpty();
	}
}

TArray<FKey> UKeyBinds::GetDefaultKeys(EKeyBind Action)
{
	switch (Action)
	{
	case EKeyBind::MoveForward: return { EKeys::W };
	case EKeyBind::MoveBack: return { EKeys::S };
	case EKeyBind::MoveLeft: return { EKeys::A };
	case EKeyBind::MoveRight: return { EKeys::D };
	case EKeyBind::Jump: return { EKeys::SpaceBar };
	case EKeyBind::Crouch: return { EKeys::LeftControl, EKeys::C };
	case EKeyBind::Fire: return { EKeys::LeftMouseButton };
	case EKeyBind::Zoom: return { EKeys::RightMouseButton };
	case EKeyBind::Reload: return { EKeys::R };
	case EKeyBind::SwitchWeapon: return { EKeys::Q, EKeys::MouseScrollUp, EKeys::MouseScrollDown };
	case EKeyBind::Grenade: return { EKeys::E };
	case EKeyBind::Melee: return { EKeys::F };
	case EKeyBind::Scores: return { EKeys::Tab };
	case EKeyBind::Talk: return { EKeys::V };
	default: return {};
	}
}

bool UKeyBinds::CanBind(const FKey& Key)
{
	static const TSet<FKey> Taken = { EKeys::Escape, EKeys::F10, EKeys::F11, EKeys::Tilde, EKeys::LeftCommand, EKeys::RightCommand };
	return Key.IsValid() && Key.IsDigital() && !Key.IsGamepadKey() && !Key.IsTouch() && !Key.IsGesture() && !Key.IsVirtual() && !Taken.Contains(Key);
}

TArray<FKey> UKeyBinds::GetKeys(EKeyBind Action) const
{
	const FKeyBindKeys* Found = Changed.FindByPredicate([Action](const FKeyBindKeys& Bind) { return Bind.Action == Action; });
	// The file can be edited by hand.
	const TArray<FKey> Usable = Found ? Found->Keys.FilterByPredicate(&UKeyBinds::CanBind) : TArray<FKey>();
	return Usable.IsEmpty() ? GetDefaultKeys(Action) : Usable;
}

FText UKeyBinds::GetKeyText(EKeyBind Action) const
{
	const TArray<FKey> Keys = GetKeys(Action);
	return Keys.IsEmpty() ? FText::GetEmpty() : Keys[0].GetDisplayName();
}

FText UKeyBinds::GetKeysText(EKeyBind Action) const
{
	TArray<FText> Names;
	TArray<FKey> Keys = GetKeys(Action);
	// Both ways are one thing to read, and wouldn't fit beside the label.
	const bool bWheel = Keys.Contains(EKeys::MouseScrollUp) && Keys.Contains(EKeys::MouseScrollDown);
	if (bWheel)
	{
		Keys.Remove(EKeys::MouseScrollUp);
		Keys.Remove(EKeys::MouseScrollDown);
	}
	for (const FKey& Key : Keys)
	{
		Names.Add(Key.GetDisplayName());
	}
	if (bWheel)
	{
		Names.Add(LOCTEXT("MouseWheel", "Mouse Wheel"));
	}
	return FText::Join(LOCTEXT("KeySeparator", ", "), Names);
}

void UKeyBinds::SetKey(EKeyBind Action, const FKey& Key)
{
	if (Action >= EKeyBind::Count || !CanBind(Key))
	{
		return;
	}
	TArray<FKey> Keys = GetKeys(Action);
	const FKey Replaced = Keys[0];
	if (Replaced == Key)
	{
		return;
	}
	Keys.Remove(Key);
	Keys[0] = Key;

	for (int32 Index = 0; Index < int32(EKeyBind::Count); ++Index)
	{
		const EKeyBind Other = EKeyBind(Index);
		TArray<FKey> OtherKeys = GetKeys(Other);
		if (Other != Action && OtherKeys.Remove(Key) > 0)
		{
			if (OtherKeys.IsEmpty())
			{
				OtherKeys.Add(Replaced);
			}
			SetKeys(Other, OtherKeys);
		}
	}
	SetKeys(Action, Keys);
}

void UKeyBinds::SetKeys(EKeyBind Action, const TArray<FKey>& Keys)
{
	Changed.RemoveAll([Action](const FKeyBindKeys& Bind) { return Bind.Action == Action; });
	if (Keys != GetDefaultKeys(Action))
	{
		FKeyBindKeys& Bind = Changed.AddDefaulted_GetRef();
		Bind.Action = Action;
		Bind.Keys = Keys;
	}
}

#undef LOCTEXT_NAMESPACE
