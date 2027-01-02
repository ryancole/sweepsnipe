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

	/** On a server: names its build, as what Linux writes doesn't say which symbols go with it. From its image (SWEEPSNIPE_BUILD). */
	void NameServerBuildInCrashReports();

	/**
	 * An ensure doesn't stop the game, and the engine would report it without asking the player. Only in Development builds, as
	 * Shipping ones have none. Unattended games still report, as nobody is there to ask.
	 */
	void OnlyReportWhenAsked();

	/**
	 * Crashes, if the environment variable SWEEPSNIPE_TEST_CRASH is this moment: "Start", "Menu" or, on a server, "Ready". It's for testing reports, in
	 * Shipping builds too. Nobody sets that by accident, and unlike the command line, a link to the game can't.
	 */
	SWEEPSNIPE_API void CrashIfAskedTo(const TCHAR* Moment);
	bool IsAskedToCrash(const TCHAR* Moment);
}
