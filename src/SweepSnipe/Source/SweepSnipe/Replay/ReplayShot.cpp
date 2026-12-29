// Copyright Epic Games, Inc. All Rights Reserved.

#include "Replay/ReplayShot.h"
#include "Combat/BallisticsMath.h"
#include "DynamicMeshBuilder.h"
#include "Engine/World.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialRenderProxy.h"
#include "PrimitiveSceneProxy.h"
#include "Replay/MatchReplay.h"
#include "SceneInterface.h"
#include "SceneManagement.h"
#include "SceneView.h"

namespace
{
	using FCorner = UReplayShotComponent::FCorner;
	using FLine = UReplayShotComponent::FLine;

	const TCHAR* MaterialPath = TEXT("/Game/SweepSnipe/Effects/M_ReplayShot.M_ReplayShot");

	const FColor SweptColor(255, 200, 40, 60);
	const FColor PrevAimColor(200, 200, 200, 200);
	const FColor AimColor(255, 200, 40, 255);
	const FColor PathColor(255, 255, 255, 255);
	const FColor GhostColor(60, 190, 255, 70);
	const FColor HitColor(255, 40, 20, 170);

	/** The share of its time a shot starts to fade at. */
	constexpr float FadeFrom = 0.7f;

	class FReplayShotSceneProxy final : public FPrimitiveSceneProxy
	{
	public:
		FReplayShotSceneProxy(const UReplayShotComponent* Component, const TArray<FCorner>& InTriangles, const TArray<FLine>& InLines, const UMaterialInterface* Material, double InStartTime, float InSeconds)
			: FPrimitiveSceneProxy(Component)
			, Triangles(InTriangles)
			, Lines(InLines)
			, MaterialProxy(Material->GetRenderProxy())
			, Relevance(Material->GetRelevance_Concurrent(GetScene().GetShaderPlatform()))
			, StartTime(InStartTime)
			, Seconds(InSeconds)
		{
		}

		virtual SIZE_T GetTypeHash() const override
		{
			static size_t UniquePointer;
			return reinterpret_cast<size_t>(&UniquePointer);
		}

		virtual uint32 GetMemoryFootprint() const override
		{
			return sizeof(*this) + GetAllocatedSize() + Triangles.GetAllocatedSize() + Lines.GetAllocatedSize();
		}

		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
		{
			FPrimitiveViewRelevance Result;
			Result.bDrawRelevance = IsShown(View);
			Result.bDynamicRelevance = true;
			Result.bRenderInMainPass = ShouldRenderInMainPass();
			Relevance.SetPrimitiveViewRelevance(Result);
			return Result;
		}

		virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& ViewFamily, uint32 VisibilityMap, FMeshElementCollector& Collector) const override
		{
			const float Age = float(ViewFamily.Time.GetWorldTimeSeconds() - StartTime) / Seconds;
			const float Opacity = 1.f - FMath::Clamp((Age - FadeFrom) / (1.f - FadeFrom), 0.f, 1.f);
			if (Opacity <= 0.f)
			{
				return;
			}
			for (int32 ViewIndex = 0; ViewIndex < Views.Num(); ++ViewIndex)
			{
				if (VisibilityMap & (1 << ViewIndex))
				{
					DrawView(*Views[ViewIndex], ViewIndex, Opacity, Collector);
				}
			}
		}

	private:
		static FColor Faded(FColor Color, float Opacity)
		{
			Color.A = uint8(FMath::RoundToInt(Color.A * Opacity));
			return Color;
		}

		void DrawView(const FSceneView& View, int32 ViewIndex, float Opacity, FMeshElementCollector& Collector) const
		{
			FDynamicMeshBuilder Builder(View.GetFeatureLevel());
			Builder.ReserveVertices(Triangles.Num() + Lines.Num() * 4);
			Builder.ReserveTriangles(Triangles.Num() / 3 + Lines.Num() * 2);
			const auto Add = [&Builder, Opacity](const FVector3f& Position, FColor Color)
			{
				return Builder.AddVertex(Position, FVector2f::ZeroVector, FVector3f::XAxisVector, FVector3f::YAxisVector, FVector3f::ZAxisVector, Faded(Color, Opacity));
			};
			for (int32 Index = 0; Index + 2 < Triangles.Num(); Index += 3)
			{
				const int32 A = Add(Triangles[Index].Position, Triangles[Index].Color);
				const int32 B = Add(Triangles[Index + 1].Position, Triangles[Index + 1].Color);
				const int32 C = Add(Triangles[Index + 2].Position, Triangles[Index + 2].Color);
				Builder.AddTriangle(A, B, C);
			}

			const FVector3f Eye(View.ViewMatrices.GetViewOrigin() - GetLocalToWorld().GetOrigin());
			const float PixelsAtUnitDistance = FMath::Max(float(View.ViewMatrices.GetViewToClip().M[0][0]), 0.01f) * 0.5f * FMath::Max(View.UnscaledViewRect.Width(), 1);
			for (const FLine& Line : Lines)
			{
				const FVector3f Along = (Line.To - Line.From).GetSafeNormal();
				const auto Side = [&](const FVector3f& At)
				{
					const FVector3f ToEye = Eye - At;
					const float HalfWidth = 0.5f * Line.Pixels * FMath::Max(ToEye.Size(), 1.f) / PixelsAtUnitDistance;
					return FVector3f::CrossProduct(Along, ToEye).GetSafeNormal(UE_SMALL_NUMBER, FVector3f(View.GetViewRight())) * HalfWidth;
				};
				const FVector3f FromSide = Side(Line.From);
				const FVector3f ToSide = Side(Line.To);
				const int32 Base = Add(Line.From - FromSide, Line.Color);
				Add(Line.From + FromSide, Line.Color);
				Add(Line.To + ToSide, Line.Color);
				Add(Line.To - ToSide, Line.Color);
				Builder.AddTriangle(Base, Base + 1, Base + 2);
				Builder.AddTriangle(Base, Base + 2, Base + 3);
			}
			Builder.GetMesh(GetLocalToWorld(), MaterialProxy, SDPG_World, true, false, ViewIndex, Collector);
		}

		const TArray<FCorner> Triangles;
		const TArray<FLine> Lines;
		const FMaterialRenderProxy* MaterialProxy;
		FMaterialRelevance Relevance;
		double StartTime;
		float Seconds;
	};

	/** A capsule's surface, as rings from one end to the other. */
	void AddCapsule(TArray<FCorner>& Out, const FVector3f& A, const FVector3f& B, float Radius, FColor Color)
	{
		constexpr int32 Sides = 12;
		constexpr int32 CapRings = 4;
		const FVector3f Axis = (B - A).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector);
		FVector3f X, Y;
		Axis.FindBestAxisVectors(X, Y);

		TArray<TPair<FVector3f, float>> Rings; // Middle and radius.
		for (int32 Index = 0; Index <= CapRings; ++Index)
		{
			const float Angle = UE_HALF_PI * Index / CapRings;
			Rings.Emplace(A - Axis * Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle));
		}
		for (int32 Index = CapRings; Index >= 0; --Index)
		{
			const float Angle = UE_HALF_PI * Index / CapRings;
			Rings.Emplace(B + Axis * Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle));
		}
		const auto Point = [&](int32 Ring, int32 Side)
		{
			const float Angle = UE_TWO_PI * Side / Sides;
			return FCorner{ Rings[Ring].Key + (X * FMath::Cos(Angle) + Y * FMath::Sin(Angle)) * Rings[Ring].Value, Color };
		};
		for (int32 Ring = 0; Ring + 1 < Rings.Num(); ++Ring)
		{
			for (int32 Side = 0; Side < Sides; ++Side)
			{
				Out.Append({ Point(Ring, Side), Point(Ring + 1, Side), Point(Ring + 1, Side + 1), Point(Ring, Side), Point(Ring + 1, Side + 1), Point(Ring, Side + 1) });
			}
		}
	}
}

UReplayShotComponent::UReplayShotComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	CastShadow = false;
	bReceivesDecals = false;
}

void UReplayShotComponent::Setup(TArray<FCorner> InTriangles, TArray<FLine> InLines, UMaterialInterface* InMaterial, float InSeconds)
{
	Triangles = MoveTemp(InTriangles);
	Lines = MoveTemp(InLines);
	Material = InMaterial;
	Seconds = InSeconds;
	StartTime = GetWorld()->GetTimeSeconds();
	LocalBox = FBox(ForceInit);
	for (const FCorner& Corner : Triangles)
	{
		LocalBox += FVector(Corner.Position);
	}
	for (const FLine& Line : Lines)
	{
		LocalBox += FVector(Line.From);
		LocalBox += FVector(Line.To);
	}
	UpdateBounds();
	MarkRenderStateDirty();
}

FPrimitiveSceneProxy* UReplayShotComponent::CreateSceneProxy()
{
	if (Triangles.IsEmpty() && Lines.IsEmpty())
	{
		return nullptr;
	}
	return new FReplayShotSceneProxy(this, Triangles, Lines, Material ? Material.Get() : UMaterial::GetDefaultMaterial(MD_Surface), StartTime, Seconds);
}

FBoxSphereBounds UReplayShotComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	return LocalBox.IsValid ? FBoxSphereBounds(LocalBox).TransformBy(LocalToWorld) : FBoxSphereBounds(LocalToWorld.GetLocation(), FVector::ZeroVector, 0.f);
}

void UReplayShotComponent::GetUsedMaterials(TArray<UMaterialInterface*>& OutMaterials, bool bGetDebugMaterials) const
{
	if (Material)
	{
		OutMaterials.Add(Material);
	}
}

AReplayShotActor::AReplayShotActor()
{
	PrimaryActorTick.bCanEverTick = false;
	SetReplicates(false);
	Shape = CreateDefaultSubobject<UReplayShotComponent>(TEXT("Shape"));
	RootComponent = Shape;
}

void AReplayShotActor::Draw(UWorld& World, const FRecordedShot& Shot)
{
	if (Shot.Path.Num() < 2)
	{
		return;
	}
	const FVector Origin = Shot.CurOrigin;
	const auto Local = [&Origin](const FVector& Point) { return FVector3f(Point - Origin); };
	TArray<FCorner> Triangles;
	TArray<FLine> Lines;

	// What it swept, as far as the bullet got.
	SweepSnipe::Ballistics::FSweepSurface Surface;
	Surface.Prev = { Shot.PrevOrigin, FVector(Shot.PrevDirection).GetSafeNormal() };
	Surface.Cur = { Shot.CurOrigin, FVector(Shot.CurDirection).GetSafeNormal() };
	const double Reach = FVector::Dist(Shot.Path[0], Shot.Path[1]);
	constexpr int32 Steps = 24;
	for (int32 Index = 0; Index < Steps; ++Index)
	{
		const float From = float(Index) / Steps;
		const float To = float(Index + 1) / Steps;
		const FVector3f NearA = Local(Surface.OriginAt(From));
		const FVector3f NearB = Local(Surface.OriginAt(To));
		const FVector3f FarA = Local(Surface.OriginAt(From) + Surface.DirectionAt(From) * Reach);
		const FVector3f FarB = Local(Surface.OriginAt(To) + Surface.DirectionAt(To) * Reach);
		Triangles.Append({ { NearA, SweptColor }, { FarA, SweptColor }, { FarB, SweptColor }, { NearA, SweptColor }, { FarB, SweptColor }, { NearB, SweptColor } });
		Lines.Add({ FarA, FarB, AimColor, 3.f });
	}
	Lines.Add({ Local(Surface.Prev.Origin), Local(Surface.Prev.Origin + Surface.Prev.Direction * Reach), PrevAimColor, 1.5f });
	Lines.Add({ Local(Surface.Cur.Origin), Local(Surface.Cur.Origin + Surface.Cur.Direction * Reach), AimColor, 1.5f });
	for (int32 Index = 0; Index + 1 < Shot.Path.Num(); ++Index)
	{
		Lines.Add({ Local(Shot.Path[Index]), Local(Shot.Path[Index + 1]), PathColor, 2.5f });
	}
	for (const FRecordedSection& Section : Shot.Sections)
	{
		AddCapsule(Triangles, Local(Section.A), Local(Section.B), Section.Radius, Section.bHit ? HitColor : GhostColor);
	}

	if (AReplayShotActor* Actor = World.SpawnActor<AReplayShotActor>(Origin, FRotator::ZeroRotator))
	{
		static TWeakObjectPtr<UMaterialInterface> Material;
		if (!Material.IsValid())
		{
			Material = LoadObject<UMaterialInterface>(nullptr, MaterialPath);
		}
		Actor->SetLifeSpan(ShownSeconds);
		Actor->Shape->Setup(MoveTemp(Triangles), MoveTemp(Lines), Material.Get(), ShownSeconds);
	}
}
