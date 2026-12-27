// Copyright Epic Games, Inc. All Rights Reserved.

#include "Online/JoinCode.h"

namespace
{
	/** Without the easily confused 0/O and 1/I. The match service's JoinCode.cs has the same. */
	const TCHAR* Alphabet = TEXT("23456789ABCDEFGHJKLMNPQRSTUVWXYZ");
	constexpr int32 CodeLength = 8;
}

bool SweepSnipe::JoinCode::Normalize(const FString& Text, FString& OutCode)
{
	FString Code;
	for (const TCHAR Raw : Text)
	{
		if (Raw == TEXT('-') || FChar::IsWhitespace(Raw))
		{
			continue;
		}
		const TCHAR Upper = FChar::ToUpper(Raw);
		if (!FCString::Strchr(Alphabet, Upper) || Code.Len() == CodeLength)
		{
			return false;
		}
		Code.AppendChar(Upper);
	}
	if (Code.Len() != CodeLength)
	{
		return false;
	}
	OutCode = Code.Left(CodeLength / 2) + TEXT("-") + Code.Mid(CodeLength / 2);
	return true;
}
