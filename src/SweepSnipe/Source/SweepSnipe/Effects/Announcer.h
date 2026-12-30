// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Settings/SweepSnipeSettings.h"

/** The announcer's voice for whoever is at this machine, in a match or watching a replay. See etc/design/announcer.md. */
class FAnnouncer
{
public:
	/** Says one of its lines, never the same twice in a row, unless Owner is gone by then. Delayed by the world's time. */
	void Say(AActor& Owner, EAnnouncement What, float DelaySeconds);
	/** Forget what's still to come. */
	void Cancel() { ++Round; }

private:
	/** Which of each announcement's lines was last. */
	TMap<EAnnouncement, int32> LastLines;
	int32 Round = 0;
};
