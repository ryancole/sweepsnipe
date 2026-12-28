// Copyright Epic Games, Inc. All Rights Reserved.

#include "Settings/GraphicsSettings.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Scalability.h"

#define LOCTEXT_NAMESPACE "SweepSnipeGraphics"

namespace
{
	constexpr int32 Ultra = FGraphicsSettings::NumQualities - 1;
	constexpr float FrameRateLimits[] = { 0.f, 60.f, 90.f, 120.f, 144.f, 165.f, 240.f, 360.f };
	constexpr EWindowMode::Type Modes[] = { EWindowMode::Fullscreen, EWindowMode::WindowedFullscreen, EWindowMode::Windowed };

	int32 Wrap(int32 Index, int32 Num)
	{
		return ((Index % Num) + Num) % Num;
	}

	UGameUserSettings& Engine()
	{
		return *UGameUserSettings::GetGameUserSettings();
	}

	void ApplyAndSave()
	{
		Engine().ApplyNonResolutionSettings();
		Engine().SaveSettings();
	}

	Scalability::FQualityLevels GetLevels(int32 Quality)
	{
		Scalability::FQualityLevels Levels;
		Levels.SetFromSingleQualityLevel(Quality);
		if (Quality == Ultra)
		{
			Levels.ResolutionQuality = 0.f; // The engine's own choice for the screen, as when nothing was ever set. Ultra's is all of its pixels.
		}
		return Levels;
	}
}

TOptional<int32> FGraphicsSettings::GetQuality()
{
	Scalability::FQualityLevels Current = Engine().ScalabilityQuality;
	for (int32 Quality = 0; Quality < NumQualities; ++Quality)
	{
		const Scalability::FQualityLevels Levels = GetLevels(Quality);
		Current.ResolutionQuality = Levels.ResolutionQuality; // How many pixels doesn't make it another one.
		if (Current == Levels)
		{
			return Quality;
		}
	}
	return {};
}

void FGraphicsSettings::SetQuality(int32 Quality)
{
	Engine().ScalabilityQuality = GetLevels(FMath::Clamp(Quality, 0, Ultra));
	ApplyAndSave();
}

FText FGraphicsSettings::GetQualityText()
{
	const TOptional<int32> Quality = GetQuality();
	if (!Quality)
	{
		return LOCTEXT("Custom", "Custom");
	}
	switch (*Quality)
	{
	case 0: return LOCTEXT("Low", "Low");
	case 1: return LOCTEXT("Medium", "Medium");
	case 2: return LOCTEXT("High", "High");
	default: return LOCTEXT("Ultra", "Ultra");
	}
}

int32 FGraphicsSettings::StepQuality(TOptional<int32> Quality, int32 Step)
{
	return Quality ? Wrap(*Quality + Step, NumQualities) : Ultra;
}

bool FGraphicsSettings::IsVSyncOn()
{
	return Engine().IsVSyncEnabled();
}

void FGraphicsSettings::SetVSync(bool bOn)
{
	Engine().SetVSyncEnabled(bOn);
	ApplyAndSave();
}

float FGraphicsSettings::GetFrameRateLimit()
{
	return Engine().GetFrameRateLimit();
}

void FGraphicsSettings::SetFrameRateLimit(float Limit)
{
	Engine().SetFrameRateLimit(Limit);
	ApplyAndSave();
}

FText FGraphicsSettings::GetFrameRateLimitText()
{
	const float Limit = GetFrameRateLimit();
	return Limit > 0.f ? FText::AsNumber(FMath::RoundToInt(Limit)) : LOCTEXT("NoLimit", "Off");
}

float FGraphicsSettings::StepFrameRateLimit(float Limit, int32 Step)
{
	int32 Index = 0; // For one that isn't in the list, the next lower one.
	while (Index + 1 < UE_ARRAY_COUNT(FrameRateLimits) && FrameRateLimits[Index + 1] <= Limit)
	{
		++Index;
	}
	return FrameRateLimits[Wrap(Index + Step, UE_ARRAY_COUNT(FrameRateLimits))];
}

EWindowMode::Type FGraphicsSettings::GetMode() const
{
	return Mode.Get(Engine().GetFullscreenMode());
}

void FGraphicsSettings::StepMode(int32 Step)
{
	int32 Index = 0;
	while (Index + 1 < UE_ARRAY_COUNT(Modes) && Modes[Index] != GetMode())
	{
		++Index;
	}
	Mode = Modes[Wrap(Index + Step, UE_ARRAY_COUNT(Modes))];
}

FText FGraphicsSettings::GetModeText() const
{
	switch (GetMode())
	{
	case EWindowMode::Fullscreen: return LOCTEXT("Fullscreen", "Fullscreen");
	case EWindowMode::WindowedFullscreen: return LOCTEXT("Borderless", "Borderless");
	default: return LOCTEXT("Windowed", "Windowed");
	}
}

FIntPoint FGraphicsSettings::GetResolution() const
{
	return CanChangeResolution() ? Resolution.Get(Engine().GetScreenResolution()) : Engine().GetDesktopResolution();
}

void FGraphicsSettings::StepResolution(int32 Step)
{
	TArray<FIntPoint> Choices;
	if (GetMode() == EWindowMode::Fullscreen)
	{
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(Choices);
	}
	else
	{
		UKismetSystemLibrary::GetConvenientWindowedResolutions(Choices);
	}
	Resolution = StepResolution(Choices, GetResolution(), Step);
}

FIntPoint FGraphicsSettings::StepResolution(const TArray<FIntPoint>& Choices, FIntPoint Current, int32 Step)
{
	if (Choices.IsEmpty())
	{
		return Current;
	}
	const int32 Index = Choices.Find(Current);
	if (Index != INDEX_NONE)
	{
		return Choices[Wrap(Index + Step, Choices.Num())];
	}
	// Between two of them, or beyond them all.
	const int32 Larger = Choices.IndexOfByPredicate([Current](const FIntPoint& Choice) { return Choice.X * Choice.Y > Current.X * Current.Y; });
	const int32 Next = Larger == INDEX_NONE ? Choices.Num() : Larger;
	return Choices[Wrap(Step > 0 ? Next : Next - 1, Choices.Num())];
}

FText FGraphicsSettings::GetResolutionText() const
{
	const FIntPoint Size = GetResolution();
	return FText::FromString(FString::Printf(TEXT("%d x %d"), Size.X, Size.Y));
}

bool FGraphicsSettings::HasWindowChanges() const
{
	return GetMode() != Engine().GetFullscreenMode() || (CanChangeResolution() && GetResolution() != Engine().GetScreenResolution());
}

void FGraphicsSettings::ApplyWindow()
{
	const FIntPoint Size = GetResolution();
	Engine().SetFullscreenMode(GetMode());
	Engine().SetScreenResolution(Size);
	Engine().ApplyResolutionSettings(/*bCheckForCommandLineOverrides*/ false);
	Engine().ConfirmVideoMode();
	Engine().SaveSettings();
	Mode.Reset();
	Resolution.Reset();
}

#undef LOCTEXT_NAMESPACE
