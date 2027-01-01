// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/PlayerPass.h"
#include "Misc/SecureHash.h"

namespace
{
	bool IsSteamId(const FString& Id)
	{
		constexpr int32 MaxLength = 20; // Of a 64-bit number.
		for (const TCHAR Char : Id)
		{
			if (Char < TEXT('0') || Char > TEXT('9'))
			{
				return false;
			}
		}
		return !Id.IsEmpty() && Id.Len() <= MaxLength;
	}

	void Sign(const FString& Text, const FString& Key, uint8 (&OutSignature)[FSHA1::DigestSize])
	{
		const FTCHARToUTF8 KeyBytes(*Key);
		const FTCHARToUTF8 TextBytes(*Text);
		FSHA1::HMACBuffer(KeyBytes.Get(), KeyBytes.Length(), TextBytes.Get(), TextBytes.Length(), OutSignature);
	}
}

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
	FString Id;
	FString Signature;
	if (Key.IsEmpty() || !Pass.Split(TEXT("-"), &Id, &Signature) || !IsSteamId(Id) || Signature.Len() != 2 * FSHA1::DigestSize)
	{
		return FString();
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

	uint8 Expected[FSHA1::DigestSize];
	Sign(Id, Key, Expected);

	// Always all of it: how long this takes mustn't tell how much was right.
	uint8 Difference = 0;
	for (int32 Index = 0; Index < FSHA1::DigestSize; ++Index)
	{
		Difference |= Given[Index] ^ Expected[Index];
	}
	return Difference == 0 ? Id : FString();
}

TArray<uint8> SweepSnipe::PlayerPass::GetTrafficKey(const FString& Id, const FString& Key)
{
	constexpr int32 KeySize = 32; // AES-256.
	TArray<uint8> Result;
	if (Key.IsEmpty() || !IsSteamId(Id))
	{
		return Result;
	}
	for (int32 Part = 1; Result.Num() < KeySize; ++Part) // As the service does: PassSigner.TrafficKeyFor.
	{
		uint8 Signature[FSHA1::DigestSize];
		Sign(FString::Printf(TEXT("sweepsnipe traffic key %d %s"), Part, *Id), Key, Signature);
		Result.Append(Signature, FMath::Min<int32>(FSHA1::DigestSize, KeySize - Result.Num()));
	}
	return Result;
}
