// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Game/PlayerPass.h"
#include "Misc/AutomationTest.h"

namespace
{
	constexpr EAutomationTestFlags PassTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	/** The match service's tests sign the same pass with the same key (PassSignerTests.cs). */
	const TCHAR* Key = TEXT("B3E083823F51170DC52D221D03D6C12C84EFAB9810C3C25F853753C6F7CAD3F2");
	const TCHAR* Id = TEXT("76561198000000001");
	const TCHAR* Signature = TEXT("A506ABBE05E31785DB5B85B97A3772776408D98B");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerPassTest, "SweepSnipe.Game.PlayerPass", PassTestFlags)
bool FPlayerPassTest::RunTest(const FString& Parameters)
{
	using namespace SweepSnipe;
	const FString Pass = FString::Printf(TEXT("%s-%s"), Id, Signature);
	TestEqual(TEXT("The service's pass"), PlayerPass::Check(Pass, Key), FString(Id));
	TestEqual(TEXT("Another match's key"), PlayerPass::Check(Pass, FString(Key).Replace(TEXT("B3"), TEXT("B4"))), FString());
	TestEqual(TEXT("A server without a key"), PlayerPass::Check(Pass, FString()), FString());
	TestEqual(TEXT("Another player's id"), PlayerPass::Check(FString::Printf(TEXT("76561198000000002-%s"), Signature), Key), FString());
	TestEqual(TEXT("No signature"), PlayerPass::Check(FString::Printf(TEXT("%s-"), Id), Key), FString());
	TestEqual(TEXT("Too short a signature"), PlayerPass::Check(Pass.LeftChop(2), Key), FString());
	TestEqual(TEXT("Not hexadecimal"), PlayerPass::Check(Pass.LeftChop(1) + TEXT("G"), Key), FString());
	TestEqual(TEXT("No pass"), PlayerPass::Check(FString(), Key), FString());

	const TArray<uint8> TrafficKey = PlayerPass::GetTrafficKey(Id, Key);
	TestEqual(TEXT("The service's traffic key"), BytesToHex(TrafficKey.GetData(), TrafficKey.Num()), FString(TEXT("7EFDDC5667768582DE5C2086F79D8B31A29AD6F850264048DEC72FC8F36D4088")));
	TestTrue(TEXT("No traffic key for what isn't a Steam ID"), PlayerPass::GetTrafficKey(TEXT("1 2"), Key).IsEmpty());
	TestTrue(TEXT("No traffic key without the server's"), PlayerPass::GetTrafficKey(Id, FString()).IsEmpty());

	TestTrue(TEXT("Required with a key"), PlayerPass::IsRequired(Key, false));
	TestTrue(TEXT("Nothing gets around a key"), PlayerPass::IsRequired(Key, true));
	TestTrue(TEXT("A server that lost its key takes nobody"), PlayerPass::IsRequired(FString(), false));
	TestFalse(TEXT("Unless told to take anyone"), PlayerPass::IsRequired(FString(), true));
	return true;
}

#endif
