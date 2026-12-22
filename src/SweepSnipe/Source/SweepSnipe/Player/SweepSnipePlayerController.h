// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "SweepSnipePlayerController.generated.h"

class SPauseMenu;
class USweepSnipeInput;

UCLASS()
class SWEEPSNIPE_API ASweepSnipePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	/** Input actions and mapping, built on first use. */
	USweepSnipeInput* GetInputConfig() const;

	/** The view without a pawn. Between a dead pawn and its replacement, holds what the death camera last showed. */
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;

private:
	void OpenMenu();
	void CloseMenu();
	void RemoveMenuWidget();

	TSharedPtr<SPauseMenu> Menu;

	UPROPERTY(Transient)
	mutable TObjectPtr<USweepSnipeInput> InputConfig;
};
