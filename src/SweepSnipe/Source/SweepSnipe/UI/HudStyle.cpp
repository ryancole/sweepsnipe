// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/HudStyle.h"
#include "UI/PlayerRank.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Styling/SlateStyle.h"
#include "Styling/SlateStyleMacros.h"
#include "Styling/SlateStyleRegistry.h"

using namespace SweepSnipe;

namespace
{
	constexpr double FlashesPerSecond = 2.5;

	TSharedPtr<FSlateStyleSet> Style;
}

void HudStyle::Initialize()
{
	if (Style.IsValid())
	{
		return;
	}
	Style = MakeShared<FSlateStyleSet>("SweepSnipeHud");
	Style->SetContentRoot(FPaths::ProjectContentDir() / TEXT("SweepSnipe/UI"));

#define RootToContentDir Style->RootToContentDir
	Style->Set("Rifle", new IMAGE_BRUSH_SVG("Rifle", FVector2f(236.f, 50.f)));
	Style->Set("Launcher", new IMAGE_BRUSH_SVG("Launcher", FVector2f(159.f, 70.f)));
	Style->Set("RifleSmall", new IMAGE_BRUSH_SVG("Rifle", FVector2f(104.f, 22.f)));
	Style->Set("LauncherSmall", new IMAGE_BRUSH_SVG("Launcher", FVector2f(68.f, 30.f)));
	Style->Set("Grenade", new IMAGE_BRUSH_SVG("Grenade", FVector2f(36.f, 36.f)));
	Style->Set("Cartridge", new IMAGE_BRUSH_SVG("Cartridge", FVector2f(12.f, 36.f)));
	Style->Set("Rocket", new IMAGE_BRUSH_SVG("Rocket", FVector2f(18.f, 36.f)));
	Style->Set("Speaker", new IMAGE_BRUSH_SVG("Speaker", FVector2f(20.f, 20.f)));
	Style->Set("Arrow", new IMAGE_BRUSH_SVG("Arrow", FVector2f(16.f, 16.f)));
	Style->Set("Cog", new IMAGE_BRUSH_SVG("Cog", FVector2f(28.f, 28.f)));
	for (const FPlayerRank& Rank : FPlayerRank::GetAll())
	{
		Style->Set(Rank.Icon, new IMAGE_BRUSH_SVG(Rank.Icon.ToString(), FVector2f(96.f, 96.f)));
	}
	Style->Set("Logo", new IMAGE_BRUSH("Logo", FVector2f(64.f, 64.f)));
	Style->Set("FindMatch", new IMAGE_BRUSH("FindMatch", FVector2f(420.f, 190.f)));
	// Every map's. Here rather than when they're first shown: Slate only loads the pictures of a style as it's registered.
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Style->GetContentRootDir() / TEXT("Map*.png")), true, false);
	for (const FString& File : Files)
	{
		const FString Name = FPaths::GetBaseFilename(File);
		Style->Set(*Name, new IMAGE_BRUSH(Name, FVector2f(460.f, 92.f)));
	}
#undef RootToContentDir

	// Without a radius, a rounded box is round at the ends.
	Style->Set("Disc", new FSlateRoundedBoxBrush(FLinearColor::White));
	Style->Set("SelectedBox", new FSlateRoundedBoxBrush(Panel, 5.f, Main, 2.f));
	FSlateStyleRegistry::RegisterSlateStyle(*Style);
}

void HudStyle::Shutdown()
{
	if (Style.IsValid())
	{
		FSlateStyleRegistry::UnRegisterSlateStyle(*Style);
		Style.Reset();
	}
}

const FSlateBrush* HudStyle::Brush(FName Name)
{
	return Style.IsValid() ? Style->GetBrush(Name) : FStyleDefaults::GetNoBrush();
}

const FSlateBrush* HudStyle::Picture(FName Name)
{
	return Brush(Name);
}

const FSlateBrush* HudStyle::MapPicture(const FSoftObjectPath& Map)
{
	return Style.IsValid() && !Map.IsNull() ? Style->GetOptionalBrush(*(TEXT("Map") + Map.GetAssetName()), nullptr, nullptr) : nullptr;
}

FLinearColor HudStyle::Flash(double Time, const FLinearColor& A, const FLinearColor& B)
{
	return FMath::Lerp(A, B, float(0.5 + 0.5 * FMath::Cos(UE_DOUBLE_TWO_PI * FlashesPerSecond * Time)));
}
