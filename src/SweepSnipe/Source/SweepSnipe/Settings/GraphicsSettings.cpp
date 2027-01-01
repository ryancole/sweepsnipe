// Copyright Epic Games, Inc. All Rights Reserved.

#include "Settings/GraphicsSettings.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "HDRHelper.h"
#include "Kismet/KismetSystemLibrary.h"
#include "LegacyScreenPercentageDriver.h"
#include "Misc/CoreDelegates.h"
#include "Performance/LatencyMarkerModule.h"
#include "Performance/MaxTickRateHandlerModule.h"
#include "Scalability.h"
#include "Settings/PlayerSettings.h"
#include "UnrealClient.h"

#define LOCTEXT_NAMESPACE "SweepSnipeGraphics"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeGraphics, Log, All);

namespace
{
	constexpr int32 Ultra = FGraphicsSettings::NumQualities - 1;
	constexpr float FrameRateLimits[] = { 0.f, 60.f, 90.f, 120.f, 144.f, 165.f, 240.f, 360.f };
	constexpr EWindowMode::Type Modes[] = { EWindowMode::Fullscreen, EWindowMode::WindowedFullscreen, EWindowMode::Windowed };

	/**
	 * How many pixels each quality draws, as part of what the engine picks for the size of the screen, which Ultra draws all of.
	 * Not the engine's own percentages for the lower ones: they ignore the screen, so High drew more than Ultra and was slower.
	 */
	constexpr float PixelParts[] = { 0.5f, 0.64f, 0.81f, 1.f };
	static_assert(UE_ARRAY_COUNT(PixelParts) == FGraphicsSettings::NumQualities);

	/**
	 * Sets the resolution for the quality and the window. Here and not in the engine's scalability files, which can't depend on the
	 * window, and its r.ScreenPercentage.Auto.PixelCountMultiplier does nothing in 5.9 unless there's a fixed percentage.
	 */
	void UpdateScreenPercentage()
	{
		const UGameViewportClient* Client = GEngine ? GEngine->GameViewport : nullptr;
		const FIntPoint Size = Client && Client->Viewport ? Client->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
		const Scalability::FQualityLevels Levels = Scalability::GetQualityLevels();
		if (Size.X <= 0 || Size.Y <= 0 || Levels.ResolutionQuality != 0.f) // The file can have a percentage of its own.
		{
			return;
		}
		static IConsoleVariable* Percentage = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
		const float Wanted = FGraphicsSettings::GetScreenPercentage(Levels.AntiAliasingQuality, Size); // That group does the upscaling.
		if (Percentage && !FMath::IsNearlyEqual(Percentage->GetFloat(), Wanted, 0.01f))
		{
			Percentage->Set(Wanted, ECVF_SetByScalability);
			UE_LOG(LogSweepSnipeGraphics, Log, TEXT("Drawing %.1f%% of %d x %d"), Percentage->GetFloat(), Size.X, Size.Y);
		}
	}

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

	/** Through the engine's interfaces, which the Reflex plugin implements: it only exists on Windows. */
	template <typename ModuleType>
	TArray<ModuleType*> GetModules()
	{
		return IModularFeatures::Get().GetModularFeatureImplementations<ModuleType>(ModuleType::GetModularFeatureName());
	}

	void ApplyLowLatency()
	{
		const ELowLatency Mode = UPlayerSettings::Get().GetLowLatency();
		for (IMaxTickRateHandlerModule* Module : GetModules<IMaxTickRateHandlerModule>())
		{
			Module->SetEnabled(Mode != ELowLatency::Off);
			Module->SetFlags(Mode == ELowLatency::Off ? 0 : Mode == ELowLatency::On ? 1 : 3); // EReflexMode
		}
		for (ILatencyMarkerModule* Module : GetModules<ILatencyMarkerModule>())
		{
			Module->SetEnabled(true); // Also when off: they only tell the driver, and GetLatencyMs, where a frame is.
		}
	}

	Scalability::FQualityLevels GetLevels(int32 Quality)
	{
		Scalability::FQualityLevels Levels;
		Levels.SetFromSingleQualityLevel(Quality);
		Levels.ResolutionQuality = 0.f; // The engine's own choice for the screen, as when nothing was ever set. We take a part of it (UpdateScreenPercentage).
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
	UpdateScreenPercentage(); // The engine keeps a fixed percentage from before when it goes back to its own choice.
}

float FGraphicsSettings::GetScreenPercentage(int32 Quality, FIntPoint Size)
{
	FStaticResolutionFractionHeuristic Heuristic;
	Heuristic.Settings.Mode = EScreenPercentageMode::BasedOnDisplayResolution;
	Heuristic.Settings.AutoPixelCountMultiplier = PixelParts[FMath::Clamp(Quality, 0, Ultra)];
	Heuristic.TotalDisplayedPixelCount = Size.X * Size.Y;
	return Heuristic.ResolveResolutionFraction() * 100.f;
}

void FGraphicsSettings::Initialize()
{
	IConsoleManager::Get().RegisterConsoleVariableSink_Handle(FConsoleCommandDelegate::CreateStatic(&UpdateScreenPercentage));
	FViewport::ViewportResizedEvent.AddLambda([](FViewport*, uint32) { UpdateScreenPercentage(); });
	// By then the plugin has asked the graphics card.
	FCoreDelegates::GetOnPostEngineInit().AddLambda([]()
	{
		if (!FSlateApplication::IsInitialized())
		{
			return; // Cooking and other commandlets have no windows, and the plugin crashes without.
		}
		ApplyLowLatency();
		UE_LOG(LogSweepSnipeGraphics, Log, TEXT("NVIDIA Reflex: %s"), HasLowLatency() ? *GetLowLatencyText().ToString() : TEXT("not available"));
	});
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

bool FGraphicsSettings::HasHdr()
{
	return !GIsEditor && IsHDRAllowed() && Engine().SupportsHDRDisplayOutput();
}

bool FGraphicsSettings::IsHdrOn()
{
	return HasHdr() && Engine().IsHDREnabled();
}

void FGraphicsSettings::SetHdr(bool bOn)
{
	Engine().SetHDREnabled(bOn && HasHdr());
	ApplyAndSave();
	UE_LOG(LogSweepSnipeGraphics, Log, TEXT("HDR: %s"), IsHdrOn() ? TEXT("on") : TEXT("off"));
}

FText FGraphicsSettings::GetHdrText()
{
	return !HasHdr() ? LOCTEXT("HdrNone", "Not available") : IsHdrOn() ? LOCTEXT("HdrOn", "On") : LOCTEXT("HdrOff", "Off");
}

bool FGraphicsSettings::HasLowLatency()
{
	return GetModules<IMaxTickRateHandlerModule>().ContainsByPredicate([](IMaxTickRateHandlerModule* Module) { return Module->GetAvailable(); });
}

void FGraphicsSettings::SetLowLatency(ELowLatency New)
{
	UPlayerSettings::Get().SetLowLatency(New);
	UPlayerSettings::Get().SaveConfig();
	ApplyLowLatency();
}

FText FGraphicsSettings::GetLowLatencyText()
{
	switch (UPlayerSettings::Get().GetLowLatency())
	{
	case ELowLatency::Off: return LOCTEXT("LowLatencyOff", "Off");
	case ELowLatency::Boost: return LOCTEXT("LowLatencyBoost", "On + Boost");
	default: return LOCTEXT("LowLatencyOn", "On");
	}
}

ELowLatency FGraphicsSettings::StepLowLatency(ELowLatency Current, int32 Step)
{
	return ELowLatency(Wrap(int32(Current) + Step, int32(ELowLatency::MAX)));
}

float FGraphicsSettings::GetLatencyMs()
{
	for (ILatencyMarkerModule* Module : GetModules<ILatencyMarkerModule>())
	{
		if (const float Latency = Module->GetTotalLatencyInMs(); Latency > 0.f)
		{
			return Latency;
		}
	}
	return 0.f;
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
