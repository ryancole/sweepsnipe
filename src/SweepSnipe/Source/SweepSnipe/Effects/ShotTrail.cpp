// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/ShotTrail.h"
#include "DynamicMeshBuilder.h"
#include "Engine/World.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialRenderProxy.h"
#include "PrimitiveSceneProxy.h"
#include "SceneInterface.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "Settings/SweepSnipeSettings.h"

using namespace SweepSnipe::ShotTrail;

namespace
{
	class FShotTrailSceneProxy final : public FPrimitiveSceneProxy
	{
	public:
		FShotTrailSceneProxy(const UShotTrailComponent* Component, const TArray<FTrailPoint>& InPoints, const FParams& InParams, const UMaterialInterface* Material, double InStartTime)
			: FPrimitiveSceneProxy(Component)
			, Points(InPoints)
			, Params(InParams)
			, MaterialProxy(Material->GetRenderProxy())
			, Relevance(Material->GetRelevance_Concurrent(GetScene().GetShaderPlatform()))
			, StartTime(InStartTime)
		{
			const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
			StartOpacity = Settings.TrailOpacity;
			LodDistance = Settings.TrailLodDistanceCm;
			MinWidthPixels = Settings.TrailMinWidthPixels;
		}

		virtual SIZE_T GetTypeHash() const override
		{
			static size_t UniquePointer;
			return reinterpret_cast<size_t>(&UniquePointer);
		}

		virtual uint32 GetMemoryFootprint() const override
		{
			return sizeof(*this) + GetAllocatedSize() + Points.GetAllocatedSize();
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
			const float Age = float(ViewFamily.Time.GetWorldTimeSeconds() - StartTime);
			for (int32 ViewIndex = 0; ViewIndex < Views.Num(); ++ViewIndex)
			{
				if (VisibilityMap & (1 << ViewIndex))
				{
					DrawView(*Views[ViewIndex], ViewIndex, Age, Collector);
				}
			}
		}

	private:
		void DrawView(const FSceneView& View, int32 ViewIndex, float Age, FMeshElementCollector& Collector) const
		{
			const FVector3f Eye(View.ViewMatrices.GetViewOrigin() - GetLocalToWorld().GetOrigin());
			const FVector3f ViewRight(View.GetViewRight());
			// Zooming in counts as getting closer: this is 1 at 90 degrees and grows with magnification.
			const float Magnification = FMath::Max(float(View.ViewMatrices.GetViewToClip().M[0][0]), 0.01f);
			const float PixelsAtUnitDistance = Magnification * 0.5f * FMath::Max(View.UnscaledViewRect.Width(), 1);

			TArray<FPointState> States;
			EvaluateTrail(Points, Params, Age, States);
			if (States.IsEmpty())
			{
				return;
			}
			FDynamicMeshBuilder Builder(View.GetFeatureLevel());
			Builder.ReserveVertices(States.Num() * 2);
			Builder.ReserveTriangles(States.Num() * 2);

			bool bAny = false;
			FVector3f Right = ViewRight;
			for (int32 Index = 0; Index < States.Num(); ++Index)
			{
				const FPointState& State = States[Index];
				const FVector3f ToEye = Eye - State.Position;
				const float Distance = FMath::Max(ToEye.Size(), 1.f);
				const FVector3f Facing = ToEye / Distance;

				// Turn the ribbon about its own direction to face the eye. Seen end-on it has none, so keep the last one.
				const FVector3f Tangent = (States[FMath::Min(Index + 1, States.Num() - 1)].Position - States[FMath::Max(Index - 1, 0)].Position).GetSafeNormal();
				Right = FVector3f::CrossProduct(Tangent, Facing).GetSafeNormal(UE_SMALL_NUMBER, Right);
				const FVector3f Along = FVector3f::CrossProduct(Facing, Right);
				const float HalfWidth = FMath::Max(State.HalfWidth, 0.5f * MinWidthPixels * Distance / PixelsAtUnitDistance);

				// Vertex colour carries two numbers to the material: opacity in A, edge softness in R.
				const float Softness = LodSoftness(Distance / Magnification, LodDistance);
				const float Alpha = FMath::Clamp(StartOpacity * State.Alpha, 0.f, 1.f);
				const FColor Color(uint8(FMath::RoundToInt(Softness * 255.f)), 0, 0, uint8(FMath::RoundToInt(Alpha * 255.f)));

				// V stays at the middle of the material's streak, where it's solid along its length.
				Builder.AddVertex(State.Position - Right * HalfWidth, FVector2f(0.f, 0.5f), Right, Along, Facing, Color);
				Builder.AddVertex(State.Position + Right * HalfWidth, FVector2f(1.f, 0.5f), Right, Along, Facing, Color);
				if (Index > 0 && (State.Alpha > 0.f || States[Index - 1].Alpha > 0.f))
				{
					const int32 Base = 2 * (Index - 1);
					Builder.AddTriangle(Base, Base + 1, Base + 3);
					Builder.AddTriangle(Base, Base + 3, Base + 2);
					bAny = true;
				}
			}
			if (bAny)
			{
				Builder.GetMesh(GetLocalToWorld(), MaterialProxy, SDPG_World, true, false, ViewIndex, Collector);
			}
		}

		const TArray<FTrailPoint> Points;
		const FParams Params;
		const FMaterialRenderProxy* MaterialProxy;
		FMaterialRelevance Relevance;
		double StartTime;
		float StartOpacity;
		float LodDistance;
		float MinWidthPixels;
	};
}

UShotTrailComponent::UShotTrailComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	CastShadow = false;
	bReceivesDecals = false;
}

void UShotTrailComponent::SetPoints(TArray<FTrailPoint> InPoints, const FParams& InParams, UMaterialInterface* InMaterial)
{
	Points = MoveTemp(InPoints);
	Params = InParams;
	Material = InMaterial;
	StartTime = GetWorld()->GetTimeSeconds();
	LocalBox = FBox(ForceInit);
	for (const FTrailPoint& Point : Points)
	{
		// Room for both ends of its drift, at its widest.
		const FVector Extent(Point.HalfWidth * FMath::Max(Params.Spread, 1.f));
		LocalBox += FBox::BuildAABB(FVector(Point.Position), Extent);
		LocalBox += FBox::BuildAABB(FVector(Point.Position + Point.Drift), Extent);
	}
	UpdateBounds();
	MarkRenderStateDirty();
}

void UShotTrailComponent::EndAt(float AlongCm)
{
	EndPointsAt(Points, AlongCm);
	MarkRenderStateDirty(); // The bounds still hold what's left.
}

FPrimitiveSceneProxy* UShotTrailComponent::CreateSceneProxy()
{
	if (Points.Num() < 2)
	{
		return nullptr;
	}
	const UMaterialInterface* DrawMaterial = Material ? Material.Get() : UMaterial::GetDefaultMaterial(MD_Surface);
	return new FShotTrailSceneProxy(this, Points, Params, DrawMaterial, StartTime);
}

FBoxSphereBounds UShotTrailComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	return LocalBox.IsValid ? FBoxSphereBounds(LocalBox).TransformBy(LocalToWorld) : FBoxSphereBounds(LocalToWorld.GetLocation(), FVector::ZeroVector, 0.f);
}

void UShotTrailComponent::GetUsedMaterials(TArray<UMaterialInterface*>& OutMaterials, bool bGetDebugMaterials) const
{
	if (Material)
	{
		OutMaterials.Add(Material);
	}
}

AShotTrailActor::AShotTrailActor()
{
	PrimaryActorTick.bCanEverTick = false;
	SetReplicates(false);
	Trail = CreateDefaultSubobject<UShotTrailComponent>(TEXT("Trail"));
	RootComponent = Trail;
}

void AShotTrailActor::Setup(TArray<FTrailPoint> Points, const FParams& Params, UMaterialInterface* Material)
{
	SetLifeSpan(FMath::Max(TrailDuration(Points, Params), 0.01f) + USweepSnipeSettings::Get().SimTickSeconds());
	Trail->SetPoints(MoveTemp(Points), Params, Material);
}

void AShotTrailActor::EndAt(float AlongCm)
{
	Trail->EndAt(AlongCm);
}
