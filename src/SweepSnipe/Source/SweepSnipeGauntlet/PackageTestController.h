// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GauntletTestController.h"
#include "PackageTestController.generated.h"

/** What the tests share: saying how far they are, and giving up. See etc/design/package-tests.md. */
UCLASS(Abstract)
class UPackageTestController : public UGauntletTestController
{
	GENERATED_BODY()

protected:
	/** In the log, where test-package.ps1 looks for it. */
	void Say(const FString& What);
	void Fail(const FString& Why);
	bool IsAtMenu() const;
};

/** -gauntlet=SweepSnipeBootTest: the main menu comes up, stays for a while, and every map is there. */
UCLASS()
class USweepSnipeBootTestController : public UPackageTestController
{
	GENERATED_BODY()

protected:
	virtual void OnTick(float TimeDelta) override;

private:
	float SecondsAtMenu = 0.f;
};

/**
 * -gauntlet=SweepSnipeMatchTest -TestServer=<address>: from the main menu, joins that server, gets ready, plays until somebody has
 * won and everyone is back in the lobby, then leaves. It runs about and shoots, but the bot is expected to win.
 */
UCLASS()
class USweepSnipeMatchTestController : public UPackageTestController
{
	GENERATED_BODY()

protected:
	virtual void OnTick(float TimeDelta) override;

private:
	enum class EStep : uint8 { Menu, Joining, Lobby, Playing, Result, Leaving };

	void GoTo(EStep Next, const FString& What);
	void Play(APlayerController& Player);

	EStep Step = EStep::Menu;
	float SecondsInStep = 0.f;
	int32 PlayTicks = 0;
	bool bHadPawn = false;
};
