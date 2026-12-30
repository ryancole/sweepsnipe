// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/Announcer.h"
#include "Effects/ShotAudio.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Settings/PlayerSettings.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogSweepSnipeAnnouncer, Log, All);

void FAnnouncer::Say(AActor& Owner, EAnnouncement What, float DelaySeconds)
{
	const FAnnouncerLines* Lines = USweepSnipeSettings::Get().AnnouncerLines.Find(What);
	if (!Lines || Lines->Sounds.IsEmpty())
	{
		return;
	}
	const int32 Num = Lines->Sounds.Num();
	const int32* Last = LastLines.Find(What);
	// Any but the last one.
	const int32 Line = Last && Num > 1 ? (*Last + FMath::RandRange(1, Num - 1)) % Num : FMath::RandHelper(Num);
	LastLines.Add(What, Line);
	auto Play = [this, World = Owner.GetWorld(), Sound = Lines->Sounds[Line], Asked = Round]()
	{
		if (Asked != Round)
		{
			return;
		}
		const float Volume = USweepSnipeSettings::Get().AnnouncerVolume * UPlayerSettings::Get().GetAnnouncerVolume();
		UE_LOG(LogSweepSnipeAnnouncer, Log, TEXT("%s, at volume %.2f"), *Sound.GetAssetName(), Volume);
		ShotAudio::Play2D(World, Sound, Volume);
	};
	if (DelaySeconds <= 0.f)
	{
		Play();
		return;
	}
	FTimerHandle Handle; // Each its own: when two come together, the sounds' concurrency picks.
	Owner.GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(&Owner, Play), DelaySeconds, false);
}
