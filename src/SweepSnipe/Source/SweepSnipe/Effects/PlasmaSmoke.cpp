// Copyright Epic Games, Inc. All Rights Reserved.

#include "Effects/PlasmaSmoke.h"
#include "DynamicMeshBuilder.h"
#include "Engine/World.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialRenderProxy.h"
#include "PrimitiveSceneProxy.h"
#include "RenderingThread.h"
#include "SceneInterface.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "Settings/SweepSnipeSettings.h"

using namespace SweepSnipe::PlasmaSmoke;

namespace
{
	/** Smoke this close to the eye is gone, and it's back to full by the second distance, so it never blinds you as a flat sheet. */
	constexpr float NearFadeStartCm = 15.f;
	constexpr float NearFadeEndCm = 90.f;

	class FPlasmaSmokeSceneProxy final : public FPrimitiveSceneProxy
	{
	public:
		FPlasmaSmokeSceneProxy(const UPlasmaSmokeComponent* Component, const TArray<FPuff>& InPuffs, const UMaterialInterface* Material, double InStartTime)
			: FPrimitiveSceneProxy(Component)
			, Puffs(InPuffs)
			, MaterialProxy(Material->GetRenderProxy())
			, Relevance(Material->GetRelevance_Concurrent(GetScene().GetShaderPlatform()))
			, StartTime(InStartTime)
		{
		}

		void SetPuffs_RenderThread(TArray<FPuff>&& InPuffs) { Puffs = MoveTemp(InPuffs); }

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
			const float Time = float(ViewFamily.Time.GetWorldTimeSeconds() - StartTime);
			for (int32 ViewIndex = 0; ViewIndex < Views.Num(); ++ViewIndex)
			{
				if (VisibilityMap & (1 << ViewIndex))
				{
					DrawView(*Views[ViewIndex], ViewIndex, Time, Collector);
				}
			}
		}

	private:
		struct FSprite
		{
			FPuffState State;
			float Distance = 0.f;
			int32 Shape = 0;
		};

		void DrawView(const FSceneView& View, int32 ViewIndex, float Time, FMeshElementCollector& Collector) const
		{
			const FVector3f Eye(View.ViewMatrices.GetViewOrigin() - GetLocalToWorld().GetOrigin());
			TArray<FSprite, TInlineAllocator<128>> Sprites;
			for (const FPuff& Puff : Puffs)
			{
				FSprite Sprite;
				Sprite.State = Evaluate(Puff, Time);
				Sprite.Distance = FVector3f::Dist(Sprite.State.Position, Eye);
				Sprite.Shape = Puff.Shape;
				Sprite.State.Opacity *= FMath::Clamp((Sprite.Distance - NearFadeStartCm) / (NearFadeEndCm - NearFadeStartCm), 0.f, 1.f);
				if (Sprite.State.Opacity > 0.f)
				{
					Sprites.Add(Sprite);
				}
			}
			if (Sprites.IsEmpty())
			{
				return;
			}
			// Far ones first, since they're see-through.
			Sprites.Sort([](const FSprite& A, const FSprite& B) { return A.Distance > B.Distance; });

			FDynamicMeshBuilder Builder(View.GetFeatureLevel());
			Builder.ReserveVertices(Sprites.Num() * 4);
			Builder.ReserveTriangles(Sprites.Num() * 2);
			const FVector3f ViewUp(View.GetViewUp());
			for (const FSprite& Sprite : Sprites)
			{
				const FPuffState& State = Sprite.State;
				const FVector3f Facing = (Eye - State.Position) / FMath::Max(Sprite.Distance, 1.f);
				const FVector3f Right = FVector3f::CrossProduct(ViewUp, Facing).GetSafeNormal(UE_SMALL_NUMBER, FVector3f(View.GetViewRight()));
				const FVector3f Up = FVector3f::CrossProduct(Facing, Right);
				float Sin, Cos;
				FMath::SinCos(&Sin, &Cos, State.Angle);
				const FVector3f X = (Right * Cos + Up * Sin) * State.Radius;
				const FVector3f Y = (Up * Cos - Right * Sin) * State.Radius;

				// Vertex colour is read as linear, so no sRGB conversion. The UV's whole part says which billow it is.
				FLinearColor Linear = State.Color;
				Linear.A = State.Opacity;
				const FColor Color = Linear.ToFColor(false);
				const float Low = 0.25f;
				const float High = 0.75f;
				const float Shape = float(Sprite.Shape);
				const int32 A = Builder.AddVertex(State.Position - X - Y, FVector2f(Shape + Low, Low), X, Y, Facing, Color);
				const int32 B = Builder.AddVertex(State.Position + X - Y, FVector2f(Shape + High, Low), X, Y, Facing, Color);
				const int32 C = Builder.AddVertex(State.Position + X + Y, FVector2f(Shape + High, High), X, Y, Facing, Color);
				const int32 D = Builder.AddVertex(State.Position - X + Y, FVector2f(Shape + Low, High), X, Y, Facing, Color);
				Builder.AddTriangle(A, B, C);
				Builder.AddTriangle(A, C, D);
			}
			Builder.GetMesh(GetLocalToWorld(), MaterialProxy, SDPG_World, true, false, ViewIndex, Collector);
		}

		TArray<FPuff> Puffs;
		const FMaterialRenderProxy* MaterialProxy;
		FMaterialRelevance Relevance;
		double StartTime;
	};
}

UPlasmaSmokeComponent::UPlasmaSmokeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	CastShadow = false;
	bReceivesDecals = false;
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);
}

void UPlasmaSmokeComponent::OnRegister()
{
	if (!Material && !IsTemplate())
	{
		Material = Cast<UMaterialInterface>(USweepSnipeSettings::Get().GrenadeSmokeMaterial.TryLoad());
	}
	Super::OnRegister();
	if (StartTime <= 0.0 && GetWorld())
	{
		StartTime = GetWorld()->GetTimeSeconds();
	}
}

float UPlasmaSmokeComponent::GetClock() const
{
	return GetWorld() ? float(GetWorld()->GetTimeSeconds() - StartTime) : 0.f;
}

void UPlasmaSmokeComponent::AddPuffs(TConstArrayView<FPuff> NewPuffs)
{
	const float Now = GetClock();
	Puffs.RemoveAllSwap([Now](const FPuff& Puff) { return Now >= Puff.BirthTime + Puff.Lifetime; }, EAllowShrinking::No);
	Puffs.Append(NewPuffs.GetData(), NewPuffs.Num());
	UpdateBounds();
	MarkRenderTransformDirty(); // Sends the bounds.
	MarkRenderDynamicDataDirty();
}

void UPlasmaSmokeComponent::SendRenderDynamicData_Concurrent()
{
	Super::SendRenderDynamicData_Concurrent();
	if (SceneProxy)
	{
		ENQUEUE_RENDER_COMMAND(SendPlasmaSmoke)([Proxy = static_cast<FPlasmaSmokeSceneProxy*>(SceneProxy), Copy = Puffs](FRHICommandListImmediate&) mutable
		{
			Proxy->SetPuffs_RenderThread(MoveTemp(Copy));
		});
	}
}

FPrimitiveSceneProxy* UPlasmaSmokeComponent::CreateSceneProxy()
{
	const UMaterialInterface* DrawMaterial = Material ? Material.Get() : UMaterial::GetDefaultMaterial(MD_Surface);
	return new FPlasmaSmokeSceneProxy(this, Puffs, DrawMaterial, StartTime);
}

FBoxSphereBounds UPlasmaSmokeComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	FBox3f Box(ForceInit);
	for (const FPuff& Puff : Puffs)
	{
		Box += Reach(Puff);
	}
	return Box.IsValid ? FBoxSphereBounds(FBox(Box)).TransformBy(LocalToWorld) : FBoxSphereBounds(LocalToWorld.GetLocation(), FVector::ZeroVector, 0.f);
}

void UPlasmaSmokeComponent::GetUsedMaterials(TArray<UMaterialInterface*>& OutMaterials, bool bGetDebugMaterials) const
{
	if (Material)
	{
		OutMaterials.Add(Material);
	}
}

APlasmaSmokeActor::APlasmaSmokeActor()
{
	PrimaryActorTick.bCanEverTick = false;
	SetReplicates(false);
	Smoke = CreateDefaultSubobject<UPlasmaSmokeComponent>(TEXT("Smoke"));
	RootComponent = Smoke;
}

void APlasmaSmokeActor::Setup(TConstArrayView<FPuff> Puffs)
{
	float End = 0.01f;
	for (const FPuff& Puff : Puffs)
	{
		End = FMath::Max(End, Puff.BirthTime + Puff.Lifetime);
	}
	SetLifeSpan(End + 0.1f);
	Smoke->AddPuffs(Puffs);
}
