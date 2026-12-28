// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/PlayerPass.h"
#include "Misc/SecureHash.h"

FString SweepSnipe::PlayerPass::GetKey()
{
	return FPlatformMisc::GetEnvironmentVariable(TEXT("SWEEPSNIPE_PASS_KEY"));
}

bool SweepSnipe::PlayerPass::IsRequired(const FString& Key, bool bAllowAnyone)
{
	return !Key.IsEmpty() || !bAllowAnyone;
}

bool SweepSnipe::PlayerPass::IsRequired()
{
	return IsRequired(GetKey(), WITH_EDITOR || FPlatformMisc::GetEnvironmentVariable(TEXT("SWEEPSNIPE_ALLOW_ANYONE")) == TEXT("1"));
}

FString SweepSnipe::PlayerPass::Check(const FString& Pass, const FString& Key)
{
	constexpr int32 MaxIdLength = 20; // Of a 64-bit number.
	FString Id;
	FString Signature;
	if (Key.IsEmpty() || !Pass.Split(TEXT("-"), &Id, &Signature) || Id.IsEmpty() || Id.Len() > MaxIdLength || Signature.Len() != 2 * FSHA1::DigestSize)
	{
		return FString();
	}
	for (const TCHAR Char : Id)
	{
		if (Char < TEXT('0') || Char > TEXT('9'))
		{
			return FString();
		}
	}
	for (const TCHAR Char : Signature)
	{
		if (!FChar::IsHexDigit(Char))
		{
			return FString();
		}
	}
	uint8 Given[FSHA1::DigestSize];
	HexToBytes(Signature, Given);

	const FTCHARToUTF8 KeyBytes(*Key);
	const FTCHARToUTF8 IdBytes(*Id);
	uint8 Expected[FSHA1::DigestSize];
	FSHA1::HMACBuffer(KeyBytes.Get(), KeyBytes.Length(), IdBytes.Get(), IdBytes.Length(), Expected);

	// Always all of it: how long this takes mustn't tell how much was right.
	uint8 Difference = 0;
	for (int32 Index = 0; Index < FSHA1::DigestSize; ++Index)
	{
		Difference |= Given[Index] ^ Expected[Index];
	}
	return Difference == 0 ? Id : FString();
}
