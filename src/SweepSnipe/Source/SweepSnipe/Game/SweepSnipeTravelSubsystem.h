// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "SweepSnipeTravelSubsystem.generated.h"

class SLoadingScreen;
class UNetDriver;
struct FWorldContext;

/**
 * Moves this client between the main menu and matches, and covers every map change with the loading screen.
 *
 * The screen goes up when a travel starts (from the menu, or any other way: a command line address, the console, a lost
 * connection) and comes down once the new level can be played: the world has begun play, the match state has replicated
 * and the local player has a pawn. While LoadMap blocks the game thread, the engine's movie player keeps the same screen
 * animating from its own thread; in the editor, which has no movie player, the screen just holds still.
 *
 * Failures end up back in the main menu (the game's default map), which shows TakeFailureMessage().
 */
UCLASS()
class SWEEPSNIPE_API USweepSnipeTravelSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Play a level on this machine, alone. */
	void PlayOffline(const FSoftObjectPath& Map);

	/** Play a level on this machine and let others join. */
	void Host(const FSoftObjectPath& Map);

	/** Join a server by address. Returns false, and does nothing, if the address isn't usable. */
	bool Join(const FString& Address);

	/** Stop trying to join a server. */
	void CancelJoin();

	/** Leave the match for the main menu. A host leaving ends the match for everyone. */
	void ReturnToMainMenu();

	/** Why the last match or connection ended, if it failed. Clears it. */
	FText TakeFailureMessage();

	/** Where others can reach the match this machine is hosting ("192.168.1.5:7777"); empty when not hosting. */
	const FString& GetHostAddress() const { return HostAddress; }

	bool IsLoading() const { return bLoading; }

	/** "host" or "host:port" to "host:port". False if it can't be a server address. */
	static bool NormalizeAddress(const FString& Input, FString& OutAddress);

private:
	void HandlePreLoadMap(const FWorldContext& Context, const FString& MapName);
	void HandlePostLoadMap(UWorld* World);
	void HandlePrepareMovie();
	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type Type, const FString& Error);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error);

	bool Tick(float DeltaSeconds);
	/** Whether the local player can start playing (or using the menu). */
	bool IsWorldReady() const;
	bool IsConnecting() const;

	void BeginLoading(const FText& Title, const FText& Status);
	void EndLoading();
	void SetFailure(const FText& Message);
	void UpdateHostAddress(const UWorld& World);

	TSharedPtr<SLoadingScreen> Screen;
	FTSTicker::FDelegateHandle TickHandle;

	FText LoadingTitle;
	FText LoadingStatus;
	FText FailureMessage;
	FString HostAddress;

	bool bLoading = false;
	/** A travel was asked for and its LoadMap hasn't finished. */
	bool bAwaitingMap = false;
	/** The screen is on its way out. */
	bool bFading = false;
	double LoadingStartTime = 0.0;
	/** When the new world finished loading; the player still has to spawn. */
	double MapLoadedTime = 0.0;
	double FadeStartTime = 0.0;
	int32 ReadyFrames = 0;
};
