// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GenericPlatform/GenericWindow.h"

enum class ELowLatency : uint8;

/**
 * The player's graphics choices, on top of the engine's UGameUserSettings, which keeps and applies them. Quality, vertical
 * sync, the frame rate limit and HDR count at once. The window's mode and resolution wait for ApplyWindow, as changing them can
 * make the screen flicker and passing through each one would do so every time.
 */
class SWEEPSNIPE_API FGraphicsSettings
{
public:
	/** Low, medium, high and ultra, as the engine numbers them. */
	static constexpr int32 NumQualities = 4;

	/** Once, as the game starts: keeps the resolution right for the quality and the window, and applies the low latency. Not on servers. */
	static void Initialize();

	/** Unset when the file has a mix of its own. */
	static TOptional<int32> GetQuality();
	static void SetQuality(int32 Quality);
	static FText GetQualityText();
	/** How much of each side of a window this size it draws, before upscaling. */
	static float GetScreenPercentage(int32 Quality, FIntPoint Size);
	/** The one Step further, round and round. */
	static int32 StepQuality(TOptional<int32> Quality, int32 Step);

	static bool IsVSyncOn();
	static void SetVSync(bool bOn);

	static float GetFrameRateLimit();
	static void SetFrameRateLimit(float Limit);
	static FText GetFrameRateLimitText();
	/** 0 is none. */
	static float StepFrameRateLimit(float Limit, int32 Step);

	/** Whether a screen here takes HDR, and it's turned on in Windows, which can change while the game runs. Never in the editor itself, which would change too. */
	static bool HasHdr();
	/** Whether the player has it on, and it's there. */
	static bool IsHdrOn();
	/** Counts at once, and is saved. */
	static void SetHdr(bool bOn);
	static FText GetHdrText();

	/** Whether this graphics card and its driver have NVIDIA Reflex. Never in the editor itself. */
	static bool HasLowLatency();
	/** Counts at once, and is saved. Kept in UPlayerSettings. */
	static void SetLowLatency(ELowLatency New);
	static FText GetLowLatencyText();
	/** The one Step further, round and round. */
	static ELowLatency StepLowLatency(ELowLatency Current, int32 Step);
	/** From the start of a frame's simulation until the card has drawn it, in ms. 0 if it isn't known. */
	static float GetLatencyMs();

	EWindowMode::Type GetMode() const;
	void StepMode(int32 Step);
	FText GetModeText() const;

	FIntPoint GetResolution() const;
	void StepResolution(int32 Step);
	FText GetResolutionText() const;
	/** A borderless window always fills the screen. */
	bool CanChangeResolution() const { return GetMode() != EWindowMode::WindowedFullscreen; }

	/** The one Step further in Choices, which are from small to large, round and round. Current needn't be one of them. */
	static FIntPoint StepResolution(const TArray<FIntPoint>& Choices, FIntPoint Current, int32 Step);

	bool HasWindowChanges() const;
	void ApplyWindow();

private:
	/** Chosen, but not applied yet. */
	TOptional<EWindowMode::Type> Mode;
	TOptional<FIntPoint> Resolution;
};
