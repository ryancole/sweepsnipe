// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraActor.h"
#include "MenuSkirmish.generated.h"

class AShotTrailActor;
class ASweepSnipeCharacter;
class UStaticMesh;
class UStaticMeshComponent;

/** One soldier in a scene. */
USTRUCT()
struct FMenuDuelist
{
	GENERATED_BODY()

	/** Where they are as the scene opens. They stand on whatever is under this, so it can be a little high. */
	UPROPERTY()
	FVector Start = FVector::ZeroVector;

	/** The way they run throughout; zero to stand. Up to a length of 1, for full speed. */
	UPROPERTY()
	FVector Run = FVector::ZeroVector;

	/** When they jump; negative for never. */
	UPROPERTY()
	float JumpAt = -1.f;

	UPROPERTY()
	bool bCrouched = false;
};

/** One shot in a scene, which lists them in the order they are fired. */
USTRUCT()
struct FMenuShot
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Shooter = 0;

	UPROPERTY()
	int32 Target = 1;

	UPROPERTY()
	float FireAt = 0.f;

	/** Until it reaches the target. Bullets here are far slower than the game's, to be seen. */
	UPROPERTY()
	float FlightSeconds = 0.3f;

	/** How far from the middle of the head it passes, in cm: along the shot, to its right and up. Zero is a headshot. */
	UPROPERTY()
	FVector Miss = FVector::ZeroVector;
};

/** A staged moment of a fight, with a camera on it. Times are in the fight's own seconds, from the scene's opening. */
USTRUCT()
struct FMenuScene
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FMenuDuelist> Duelists;

	UPROPERTY()
	TArray<FMenuShot> Shots;

	/** The camera glides between these over the scene, looking from one point to another. Heights are above where Focus starts. */
	UPROPERTY()
	FVector CameraFrom = FVector::ZeroVector;

	UPROPERTY()
	FVector CameraTo = FVector::ZeroVector;

	UPROPERTY()
	FVector LookFrom = FVector::ZeroVector;

	UPROPERTY()
	FVector LookTo = FVector::ZeroVector;

	UPROPERTY()
	float FieldOfView = 50.f;

	/** Whom the lens is focused on. */
	UPROPERTY()
	int32 Focus = 0;

	UPROPERTY()
	float Seconds = 1.5f;

	/** How fast time goes. */
	UPROPERTY()
	float Speed = 0.12f;
};

/**
 * The view behind the main menu: red and blue soldiers sniping at each other in slow motion, one staged scene after another, with a
 * fade between. The soldiers are ordinary characters without controllers, and what they leave behind (ragdolls, blood,
 * casings, trails) is the game's own; only the bullets are this actor's. It slows the whole world, but not the menu,
 * which doesn't run on the world's time. The scenes are in DefaultGame.ini, placed on the map the menu level shows.
 */
UCLASS(Config = Game, NotPlaceable, Transient)
class SWEEPSNIPE_API AMenuSkirmish : public ACameraActor
{
	GENERATED_BODY()

public:
	AMenuSkirmish(const FObjectInitializer& ObjectInitializer);

	/** Show the scenes to this player, for good. */
	void Start(APlayerController& InViewer);

	virtual void Tick(float DeltaSeconds) override;

private:
	struct FBullet
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<AShotTrailActor> Trail;
		TWeakObjectPtr<ASweepSnipeCharacter> Target;
		FVector From = FVector::ZeroVector;
		FVector To = FVector::ZeroVector;
		FVector Normal = FVector::UpVector;
		double FiredAt = 0.0;
		/** When it gets to the target, and to the wall behind. */
		float TargetSeconds = 0.f;
		float WallSeconds = 0.f;
		bool bHitsTarget = false;
		bool bHitsWall = false;
	};

	const FMenuScene& Scene() const { return Scenes[SceneIndex]; }
	void BeginScene(int32 Index);
	/** Take away everyone and everything the last scene left. */
	void ClearScene();
	void MoveDuelists();
	void Fire(const FMenuShot& Shot);
	void MoveBullets();
	void MoveCamera(float Time);

	UPROPERTY(Config)
	TArray<FMenuScene> Scenes;

	/** The fight runs this long behind the fade before a scene opens, so everyone is already in their stride. */
	UPROPERTY(Config)
	float LeadInSeconds = 0.6f;

	/** Real seconds. */
	UPROPERTY(Config)
	float FadeSeconds = 0.9f;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ASweepSnipeCharacter>> Duelists;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> BulletMesh;

	TWeakObjectPtr<APlayerController> Viewer;
	TArray<FBullet> Bullets;
	int32 SceneIndex = 0;
	int32 ShotsFired = 0;
	/** World time at which the current scene opens. */
	double OpensAt = 0.0;
	/** Real seconds since then. */
	float RealTime = 0.f;
	/** The height of the ground where the scene's Focus starts. */
	double GroundZ = 0.0;
};
