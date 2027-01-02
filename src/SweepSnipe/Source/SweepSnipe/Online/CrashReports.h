// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * What the game adds to the engine's crash reports: see etc/design/crash-reports.md. Where they go is in DefaultEngine.ini,
 * [CrashReportClient], and what the player is told in [CrashContextProperties].
 */
namespace SweepSnipe
{
	/** Names the player in any report from now on, so that theirs can be deleted when they ask. Does nothing without Steam. */
	void NamePlayerInCrashReports();

	/**
	 * Crashes, if the environment variable SWEEPSNIPE_TEST_CRASH is this moment: "Start" or "Menu". It's for testing reports, in
	 * Shipping builds too. Nobody sets that by accident, and unlike the command line, a link to the game can't.
	 */
	void CrashIfAskedTo(const TCHAR* Moment);
	bool IsAskedToCrash(const TCHAR* Moment);
}
