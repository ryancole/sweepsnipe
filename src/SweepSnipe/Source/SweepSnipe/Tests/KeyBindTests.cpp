// Copyright Epic Games, Inc. All Rights Reserved.

#include "InputMappingContext.h"
#include "Misc/AutomationTest.h"
#include "Player/KeyBinds.h"
#include "Player/SweepSnipeInput.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeKeyBindRulesTest, "SweepSnipe.KeyBinds.Rules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeKeyBindRulesTest::RunTest(const FString& Parameters)
{
	UKeyBinds* Binds = NewObject<UKeyBinds>();
	Binds->ResetToDefaults();

	TSet<FKey> Used;
	for (int32 Index = 0; Index < int32(EKeyBind::Count); ++Index)
	{
		const EKeyBind Action = EKeyBind(Index);
		TestFalse(TEXT("Every action has a label"), UKeyBinds::GetLabel(Action).IsEmpty());
		TestTrue(TEXT("Every action has a key"), Binds->GetKeys(Action).Num() > 0);
		for (const FKey& Key : Binds->GetKeys(Action))
		{
			TestTrue(TEXT("Default keys can be bound"), UKeyBinds::CanBind(Key));
			TestFalse(TEXT("No key does two things"), Used.Contains(Key));
			Used.Add(Key);
		}
	}
	for (const FKey& Key : { EKeys::Escape, EKeys::F10, EKeys::Tilde, EKeys::Gamepad_FaceButton_Bottom, EKeys::Mouse2D, EKeys::Invalid })
	{
		TestFalse(TEXT("Some keys can't be bound"), UKeyBinds::CanBind(Key));
		Binds->SetKey(EKeyBind::Jump, Key);
	}
	TestEqual(TEXT("Those change nothing"), Binds->Changed.Num(), 0);

	Binds->SetKey(EKeyBind::Crouch, EKeys::X);
	TestTrue(TEXT("The first key is replaced"), Binds->GetKeys(EKeyBind::Crouch) == TArray<FKey>({ EKeys::X, EKeys::C }));
	Binds->SetKey(EKeyBind::Melee, EKeys::C);
	TestTrue(TEXT("A key moves to its new action"), Binds->GetKeys(EKeyBind::Melee) == TArray<FKey>({ EKeys::C }));
	TestTrue(TEXT("And leaves the old one"), Binds->GetKeys(EKeyBind::Crouch) == TArray<FKey>({ EKeys::X }));
	Binds->SetKey(EKeyBind::Jump, EKeys::R);
	TestTrue(TEXT("An action that would have no key swaps"), Binds->GetKeys(EKeyBind::Reload) == TArray<FKey>({ EKeys::SpaceBar }));
	Binds->SetKey(EKeyBind::Jump, EKeys::SpaceBar);
	TestTrue(TEXT("And back"), Binds->GetKeys(EKeyBind::Reload) == TArray<FKey>({ EKeys::R }));
	TestEqual(TEXT("Only what differs from the defaults is kept"), Binds->Changed.Num(), 2);

	Binds->ResetToDefaults();
	TestTrue(TEXT("Defaults come back"), Binds->GetKeys(EKeyBind::Crouch) == UKeyBinds::GetDefaultKeys(EKeyBind::Crouch));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSweepSnipeKeyBindInUseTest, "SweepSnipe.KeyBinds.InUse", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSweepSnipeKeyBindInUseTest::RunTest(const FString& Parameters)
{
	UKeyBinds& Binds = UKeyBinds::Get();
	const TArray<FKeyBindKeys> Before = Binds.Changed;

	Binds.ResetToDefaults();
	Binds.SetKey(EKeyBind::MoveBack, EKeys::Down);
	Binds.SetKey(EKeyBind::SwitchWeapon, EKeys::ThumbMouseButton);
	Binds.SaveConfig();
	Binds.Changed.Reset();
	Binds.ReloadConfig();
	TestTrue(TEXT("Keys are saved"), Binds.GetKeys(EKeyBind::MoveBack) == TArray<FKey>({ EKeys::Down }));
	TestTrue(TEXT("With the others an action has"), Binds.GetKeys(EKeyBind::SwitchWeapon) == TArray<FKey>({ EKeys::ThumbMouseButton, EKeys::MouseScrollUp, EKeys::MouseScrollDown }));

	USweepSnipeInput* Input = NewObject<USweepSnipeInput>();
	Input->Build();
	auto FindMapping = [Input](const FKey& Key) { return Input->MouseAndKeyboard->GetMappings().FindByPredicate([&Key](const FEnhancedActionKeyMapping& Mapping) { return Mapping.Key == Key; }); };
	const FEnhancedActionKeyMapping* Back = FindMapping(EKeys::Down);
	TestTrue(TEXT("The game uses them"), Back && Back->Action == Input->Move);
	TestEqual(TEXT("In the same direction"), Back ? Back->Modifiers.Num() : 0, 2);
	TestNull(TEXT("And not the old ones"), FindMapping(EKeys::S));

	Binds.ResetToDefaults();
	Binds.SaveConfig();
	Binds.ReloadConfig();
	TestEqual(TEXT("The defaults are saved too"), Binds.Changed.Num(), 0);

	Binds.Changed = Before;
	Binds.SaveConfig();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
