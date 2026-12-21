// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SweepSnipeHUD.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "UI/SSweepSnipeHud.h"

void ASweepSnipeHUD::BeginPlay()
{
	Super::BeginPlay();

	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (!Viewport || !PlayerOwner || !PlayerOwner->IsLocalController())
	{
		return;
	}
	Widget = SNew(SSweepSnipeHud).PlayerController(PlayerOwner);
	Viewport->AddViewportWidgetContent(Widget.ToSharedRef(), 10);
}

void ASweepSnipeHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Widget.IsValid())
	{
		if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
		{
			Viewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
		}
		Widget.Reset();
	}
	Super::EndPlay(EndPlayReason);
}
