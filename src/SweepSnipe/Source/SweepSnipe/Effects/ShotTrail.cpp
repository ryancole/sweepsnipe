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
		FShotTrailSceneProxy(const UShotTrailComponent* Component, const TArray<FPuff>& InPuffs, const UMaterialInterface* Material, double InStartTime)
			: FPrimitiveSceneProxy(Component)
			, Puffs(InPuffs)
			, MaterialProxy(Material->GetRenderProxy())
			, Relevance(Material->GetRelevance_Concurrent(GetScene().GetShaderPlatform()))
			, StartTime(InStartTime)
		{
			const USweepSnipeSettings& Settings = USweepSnipeSettings::Get();
			StartOpacity = Settings.TrailOpacity;
			StepSeconds = Settings.SimTickSeconds();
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
			return sizeof(*this) + GetAllocatedSize() + Puffs.GetAllocatedSize();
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

			FDynamicMeshBuilder Builder(View.GetFeatureLevel());
			Builder.ReserveVertices(Puffs.Num() * 4);
			Builder.ReserveTriangles(Puffs.Num() * 2);
			bool bAny = false;
			for (const FPuff& Puff : Puffs)
			{
				const float Alpha = StartOpacity * PuffAlpha(Puff, Age, StepSeconds);
				if (Alpha <= 0.f)
				{
					continue;
				}
				const FVector3f ToEye = Eye - Puff.Position;
				const float Distance = FMath::Max(ToEye.Size(), 1.f);
				const FVector3f Facing = ToEye / Distance;

				// Turn the sprite about the bullet's path to face the eye.
				const FVector3f Right = FVector3f::CrossProduct(Puff.Axis, Facing).GetSafeNormal(UE_SMALL_NUMBER, ViewRight);
				const FVector3f Along = FVector3f::CrossProduct(Facing, Right);
				const float HalfWidth = FMath::Max(Puff.HalfWidth, 0.5f * MinWidthPixels * Distance / PixelsAtUnitDistance);
				const FVector3f X = Right * HalfWidth;
				// Seen end-on the stretched sprite has no length left, so it's always at least a round puff.
				const FVector3f Y = Puff.Axis * Puff.HalfLength + Along * HalfWidth;

				// Vertex colour carries two numbers to the material: opacity in A, edge softness in R.
				const float Softness = LodSoftness(Distance / Magnification, LodDistance);
				const FColor Color(uint8(FMath::RoundToInt(Softness * 255.f)), 0, 0, uint8(FMath::RoundToInt(FMath::Min(Alpha, 1.f) * 255.f)));

				auto AddCorner = [&](const FVector3f& Position, float U, float V)
				{
					return Builder.AddVertex(Position, FVector2f(U, V), Right, Along, Facing, Color);
				};
				const int32 A = AddCorner(Puff.Position - X - Y, 0.f, 0.f);
				const int32 B = AddCorner(Puff.Position + X - Y, 1.f, 0.f);
				const int32 C = AddCorner(Puff.Position + X + Y, 1.f, 1.f);
				const int32 D = AddCorner(Puff.Position - X + Y, 0.f, 1.f);
				Builder.AddTriangle(A, B, C);
				Builder.AddTriangle(A, C, D);
				bAny = true;
			}
			if (bAny)
			{
				Builder.GetMesh(GetLocalToWorld(), MaterialProxy, SDPG_World, true, false, ViewIndex, Collector);
			}
		}

		const TArray<FPuff> Puffs;
		const FMaterialRenderProxy* MaterialProxy;
		FMaterialRelevance Relevance;
		double StartTime;
		float StartOpacity;
		float StepSeconds;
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

void UShotTrailComponent::SetPuffs(TArray<FPuff> InPuffs, UMaterialInterface* InMaterial)
{
	Puffs = MoveTemp(InPuffs);
	Material = InMaterial;
	StartTime = GetWorld()->GetTimeSeconds();
	LocalBox = FBox(ForceInit);
	for (const FPuff& Puff : Puffs)
	{
		LocalBox += FBox::BuildAABB(FVector(Puff.Position), FVector(Puff.HalfLength + Puff.HalfWidth));
	}
	UpdateBounds();
	MarkRenderStateDirty();
}

FPrimitiveSceneProxy* UShotTrailComponent::CreateSceneProxy()
{
	if (Puffs.IsEmpty())
	{
		return nullptr;
	}
	const UMaterialInterface* DrawMaterial = Material ? Material.Get() : UMaterial::GetDefaultMaterial(MD_Surface);
	return new FShotTrailSceneProxy(this, Puffs, DrawMaterial, StartTime);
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

void AShotTrailActor::Setup(TArray<FPuff> Puffs, UMaterialInterface* Material)
{
	SetLifeSpan(FMath::Max(TrailDuration(Puffs), 0.01f) + USweepSnipeSettings::Get().SimTickSeconds());
	Trail->SetPuffs(MoveTemp(Puffs), Material);
}
