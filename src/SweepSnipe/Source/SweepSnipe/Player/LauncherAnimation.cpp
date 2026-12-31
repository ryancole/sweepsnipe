// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/LauncherAnimation.h"
#include "Player/AnimationKeys.h"

namespace SweepSnipe::LauncherAnimation
{
	using namespace AnimationKeys;

	namespace
	{
		// ---- Feeding, in fractions of the time it takes. The tray waits for the slot, and the sleeve for the tray. ----

		const TKey<float> SleeveTurn[] = { { 0.f, 0.f }, { 0.26f, 1.f, EEase::Out }, { 0.72f, 1.f }, { 1.f, 0.f, EEase::Slam } };
		const TKey<float> TrayTurn[] = { { 0.14f, 0.f }, { 0.46f, 1.f, EEase::Slam }, { 0.56f, 1.f }, { 0.86f, 0.f } };
		/** When the tray's rocket is in the breech. */
		constexpr float FedAt = 0.46f;

		constexpr float ShotFeedStart = 0.2f;
		constexpr float ShotFeedSeconds = 0.48f;
		constexpr float ReloadFeedSeconds = 0.66f;

		// ---- Reload, in seconds ----

		/** Where the left hand's rocket is, from its place on the tray: up from below, on the left, then pushed in sideways. */
		const FVector OutOfView(-10.f, -34.f, -74.f);
		const FVector Beside(1.5f, -10.f, 1.f);
		const FVector Touching(0.f, -5.f, 0.f);

		/** One rocket's trip, by when it snaps home. */
		constexpr float BringSeconds = 0.62f;
		constexpr float LineUpSeconds = 0.22f;
		constexpr float PushSeconds = 0.1f;
		constexpr float LetGoSeconds = 0.06f;
		constexpr float WithdrawSeconds = 0.34f;

		constexpr float HandLeaves = 0.12f;
		constexpr float HandAway = 0.45f;
		constexpr float FirstHome = 1.24f;
		constexpr float SecondHome = 2.6f;
		/** With only one to bring there's no hurry. */
		constexpr float OnlyHome = 1.75f;
		constexpr float FeedAfterLoad = 0.12f;
		constexpr float HandReturns = 0.45f;

		/** Down and in, muzzle up, leaning over to show the tray. */
		const TKey<FVector> ReloadOffset[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.45f, FVector(-1.f, -11.f, -4.f) },
			{ 0.9f, FVector(0.f, -12.f, -5.f) },
			{ 2.7f, FVector(0.f, -12.f, -5.f) },
			{ 3.13f, FVector(-2.f, -1.5f, -1.5f) },
			{ 3.3f, FVector(0.f, 0.f, 0.5f) },
			{ KeyedReloadSeconds, FVector::ZeroVector },
		};
		const TKey<FVector> ReloadTurn[] = { // Roll, pitch, yaw.
			{ 0.f, FVector::ZeroVector },
			{ 0.45f, FVector(-9.f, 7.f, -13.f) },
			{ 0.9f, FVector(-11.f, 8.f, -16.f) },
			{ 2.7f, FVector(-11.f, 8.f, -16.f) },
			{ 3.13f, FVector(-1.f, 1.5f, -2.f) },
			{ 3.3f, FVector(0.5f, -0.6f, 0.f) },
			{ KeyedReloadSeconds, FVector::ZeroVector },
		};

		/** In front of the chest, clear of the head. */
		const TKey<FVector> ReloadBodyOffset[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.5f, FVector(28.f, 3.f, -17.f) },
			{ 2.7f, FVector(28.f, 3.f, -17.f) },
			{ 3.25f, FVector::ZeroVector },
		};

		// What each knock adds, in seconds after it: a rocket shoved in from the left, and one dropping into the breech.
		const TKey<FVector> LoadOffset[] = { { 0.f, FVector::ZeroVector }, { 0.05f, FVector(0.f, 2.6f, 0.4f), EEase::Out }, { 0.3f, FVector::ZeroVector } };
		const TKey<FVector> LoadTurn[] = { { 0.f, FVector::ZeroVector }, { 0.06f, FVector(5.f, 0.f, 1.5f), EEase::Out }, { 0.34f, FVector::ZeroVector } };
		const TKey<FVector> FedOffset[] = { { 0.f, FVector::ZeroVector }, { 0.05f, FVector(0.f, 0.f, -1.8f), EEase::Out }, { 0.26f, FVector::ZeroVector } };
		const TKey<FVector> FedTurn[] = { { 0.f, FVector::ZeroVector }, { 0.05f, FVector(-3.f, -1.2f, 0.f), EEase::Out }, { 0.28f, FVector::ZeroVector } };

		// ---- A shot ----

		const TKey<FVector> ShotOffset[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.05f, FVector(-13.f, 1.f, 3.f), EEase::Out },
			{ 0.22f, FVector(-4.f, 0.f, 0.f) },
			{ 0.42f, FVector(-1.f, -0.5f, -0.6f) },
			{ ShotSeconds, FVector::ZeroVector },
		};
		const TKey<FVector> ShotTurn[] = {
			{ 0.f, FVector::ZeroVector },
			{ 0.05f, FVector(-1.f, 5.f, 0.5f), EEase::Out },
			{ 0.22f, FVector(1.f, 1.f, 0.f) },
			{ 0.42f, FVector(0.5f, -0.6f, 0.f) },
			{ ShotSeconds, FVector::ZeroVector },
		};

		// ---- Changing weapons ----

		const TKey<FVector> SwitchOffset[] = { { 0.f, FVector::ZeroVector }, { 0.5f, FVector(-8.f, 6.f, -46.f) }, { 1.f, FVector::ZeroVector } };
		const TKey<FVector> SwitchTurn[] = { { 0.f, FVector::ZeroVector }, { 0.5f, FVector(12.f, -38.f, 10.f) }, { 1.f, FVector::ZeroVector } };

		/** Turned about an axis along X through a point, from Y toward Z. */
		FTransform TurnAbout(const FVector& Point, float Radians)
		{
			const FQuat Turn(FVector::XAxisVector, Radians);
			return FTransform(Turn, Point - Turn.RotateVector(Point));
		}

		/** The sleeve and the tray this far (0..1) through feeding, with its rocket. */
		void Feed(FPose& Pose, float Alpha)
		{
			Pose.Sleeve = TurnAbout(BreechAxis, Sample(SleeveTurn, Alpha) * SleeveOpen);
			Pose.Tray = TurnAbout(TrayHinge, Sample(TrayTurn, Alpha) * TrayTip);
			if (Alpha < FedAt)
			{
				Pose.bBreechRocket = true; // It's this one that will be in the breech, so it's the same one all the way.
				Pose.BreechRocket = Pose.Tray;
			}
		}

		void Knock(ReloadAnimation::FPose& Held, float Since, const TKey<FVector> (&Offset)[3], const TKey<FVector> (&Turn)[3])
		{
			if (Since > 0.f)
			{
				Held.RifleOffset += Sample(Offset, Since);
				Held.RifleTurn += ToRotator(Sample(Turn, Since));
			}
		}

		/** What a reload does, and when. */
		struct FPlan
		{
			/** When each rocket brought snaps home. */
			TArray<float, TInlineAllocator<2>> Homes;
			/** When feeding starts; negative for a breech that's full already. */
			float FeedStart = -1.f;
		};

		FPlan MakePlan(int32 From, int32 To)
		{
			FPlan Plan;
			const int32 Brought = FMath::Clamp(To - From, 0, 2);
			if (Brought == 2)
			{
				Plan.Homes = { FirstHome, SecondHome };
			}
			else if (Brought == 1)
			{
				Plan.Homes = { OnlyHome };
			}
			if (From <= 0 && Brought > 0)
			{
				Plan.FeedStart = Plan.Homes[0] + FeedAfterLoad;
			}
			return Plan;
		}

		/** The hand's way there and back for a rocket that snaps home at Home. From and to OutOfView. */
		FVector HandOffset(float Time, float Home)
		{
			const TKey<FVector> Keys[] = {
				{ Home - PushSeconds - LineUpSeconds - BringSeconds, OutOfView },
				{ Home - PushSeconds - LineUpSeconds, Beside, EEase::Out },
				{ Home - PushSeconds, Touching },
				{ Home, FVector::ZeroVector, EEase::Slam },
				{ Home + LetGoSeconds, FVector(0.f, -0.5f, 0.f) },
				{ Home + LetGoSeconds + 0.4f * WithdrawSeconds, FVector(-1.f, -13.f, -8.f) },
				{ Home + LetGoSeconds + WithdrawSeconds, OutOfView, EEase::Slam },
			};
			return Sample(Keys, Time);
		}
	}

	FPose EvaluateRest(int32 Loaded)
	{
		FPose Pose;
		Pose.bBreechRocket = Loaded > 0;
		Pose.bTrayRocket = Loaded > 1;
		Pose.BreechRocket = TurnAbout(TrayHinge, TrayTip);
		return Pose;
	}

	FPose EvaluateReload(float Fraction, int32 From, int32 To)
	{
		if (Fraction <= 0.f || Fraction >= 1.f)
		{
			return EvaluateRest(Fraction <= 0.f ? From : To);
		}
		const float Time = Fraction * KeyedReloadSeconds;
		const FPlan Plan = MakePlan(From, To);

		FPose Pose = EvaluateRest(From);
		Pose.Held.RifleOffset = SampleFlowing(ReloadOffset, Time);
		Pose.Held.RifleTurn = ToRotator(SampleFlowing(ReloadTurn, Time));
		Pose.BodyOffset = Sample(ReloadBodyOffset, Time);
		if (Plan.Homes.IsEmpty())
		{
			return Pose;
		}

		if (Plan.FeedStart >= 0.f)
		{
			const float Alpha = (Time - Plan.FeedStart) / ReloadFeedSeconds;
			Pose.bBreechRocket = Alpha > 0.f;
			Feed(Pose, FMath::Clamp(Alpha, 0.f, 1.f));
			Pose.bBreechRocket = Alpha > 0.f;
			Knock(Pose.Held, Time - (Plan.FeedStart + FedAt * ReloadFeedSeconds), FedOffset, FedTurn);
		}

		// The hand is on one rocket at a time: the last whose trip has begun.
		FVector Hand = OutOfView;
		for (const float Home : Plan.Homes)
		{
			Knock(Pose.Held, Time - (Home - 0.02f), LoadOffset, LoadTurn);
			const bool bFeeds = Home == Plan.Homes[0] && Plan.FeedStart >= 0.f;
			const float Taken = Home - PushSeconds - LineUpSeconds - BringSeconds;
			if (Time < Taken)
			{
				continue;
			}
			Hand = HandOffset(Time, Home);
			if (!bFeeds || Time <= Plan.FeedStart) // From then on it's the breech's.
			{
				Pose.bTrayRocket = true;
				Pose.TrayRocket = Time < Home ? FTransform(Hand) : FTransform::Identity;
			}
		}

		// Around the rocket from the left, ahead of the sight.
		static const FTransform RocketGrip = HandAround(RocketOnTray + FVector(1.f, -3.6f, -2.6f), FVector(0.55f, 0.1f, 0.8f), FVector(0.f, 0.85f, 0.5f), 7.5f, 3.6f, true);
		const float Back = Plan.Homes.Last() + LetGoSeconds;
		const TKey<float> Weight[] = { { HandLeaves, 0.f }, { HandAway, 1.f }, { Back, 1.f }, { Back + HandReturns, 0.f } };
		Pose.Held.LeftHand.Weight = Sample(Weight, Time);
		// After the last one it goes straight to the fore-end.
		Pose.Held.LeftHand.Grip = RocketGrip * FTransform(Time > Back ? FVector(0.f, -0.5f - 16.f * FMath::Min((Time - Back) / HandReturns, 1.f), 0.f) : Hand);
		Pose.Held.LeftHand.ForearmDirection = FVector(-0.45f, -0.6f, -0.65f);
		Pose.Held.LeftHand.Open = 0.95f * Pose.Held.LeftHand.Weight;
		return Pose;
	}

	FPose EvaluateShot(float Seconds, int32 Left)
	{
		FPose Pose = EvaluateRest(Left);
		if (Seconds < 0.f || Seconds >= ShotSeconds)
		{
			return Pose;
		}
		Pose.Held.RifleOffset = SampleFlowing(ShotOffset, Seconds);
		Pose.Held.RifleTurn = ToRotator(SampleFlowing(ShotTurn, Seconds));
		if (Left > 0)
		{
			Feed(Pose, FMath::Clamp((Seconds - ShotFeedStart) / ShotFeedSeconds, 0.f, 1.f));
			Knock(Pose.Held, Seconds - (ShotFeedStart + FedAt * ShotFeedSeconds), FedOffset, FedTurn);
		}
		return Pose;
	}

	TArray<FCue, TInlineAllocator<3>> GetReloadCues(int32 From, int32 To)
	{
		const FPlan Plan = MakePlan(From, To);
		TArray<FCue, TInlineAllocator<3>> Cues;
		for (const float Home : Plan.Homes)
		{
			Cues.Add({ ECue::Load, Home / KeyedReloadSeconds });
		}
		if (Plan.FeedStart >= 0.f)
		{
			Cues.Add({ ECue::Feed, Plan.FeedStart / KeyedReloadSeconds });
		}
		return Cues;
	}

	TArray<FCue, TInlineAllocator<3>> GetShotCues(int32 Left)
	{
		TArray<FCue, TInlineAllocator<3>> Cues;
		if (Left > 0)
		{
			Cues.Add({ ECue::Feed, ShotFeedStart });
		}
		return Cues;
	}

	FSwitchPose EvaluateSwitch(float Fraction)
	{
		FSwitchPose Pose;
		Pose.Offset = Sample(SwitchOffset, Fraction);
		Pose.Turn = ToRotator(Sample(SwitchTurn, Fraction));
		return Pose;
	}
}
