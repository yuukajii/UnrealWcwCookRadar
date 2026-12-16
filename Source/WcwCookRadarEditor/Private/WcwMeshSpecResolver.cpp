// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#include "WcwMeshSpecResolver.h"
#include "Runtime/Launch/Resources/Version.h"
#include "Engine/EngineTypes.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshLODSettings.h"
#include "Engine/StaticMesh.h"
#include "Interfaces/ITargetPlatform.h"
#include "Materials/MaterialInterface.h"
#if ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 5
#include "UObject/PerPlatformProperties.h"
#else
#include "PerPlatformProperties.h"
#endif
#include "PhysicsEngine/BodySetup.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "StaticMeshResources.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UnrealType.h"

namespace WcwMeshResolverInternal
{
	static int32 EvaluatePerPlatformIntStruct(const FPerPlatformInt& Prop, const ITargetPlatform* Platform)
	{
#if WITH_EDITORONLY_DATA
		if (Platform)
		{
			const FName PlatformIniName(*Platform->IniPlatformName());
			if (const int32* FoundIni = Prop.PerPlatform.Find(PlatformIniName))
			{
				return *FoundIni;
			}
			const FName FullPlatformName(*Platform->PlatformName());
			if (const int32* FoundFull = Prop.PerPlatform.Find(FullPlatformName))
			{
				return *FoundFull;
			}
		}
#endif
		return Prop.Default;
	}

	/** Reads FPerPlatformInt property via reflection to stay immune to UE 5.3-5.8 getter/member deprecations. */
	static int32 ReadObjectPerPlatformInt(const UObject* Obj, FName PropName, const ITargetPlatform* Platform, int32 FallbackValue = 0)
	{
		if (!Obj)
		{
			return FallbackValue;
		}
		if (const FStructProperty* StructProp = CastField<FStructProperty>(Obj->GetClass()->FindPropertyByName(PropName)))
		{
			if (StructProp->Struct == TBaseStructure<FPerPlatformInt>::Get())
			{
				const FPerPlatformInt* Ptr = StructProp->ContainerPtrToValuePtr<FPerPlatformInt>(Obj);
				if (Ptr)
				{
					return FMath::Max(0, EvaluatePerPlatformIntStruct(*Ptr, Platform));
				}
			}
		}
		return FallbackValue;
	}

	static bool ReadObjectBoolProperty(const UObject* Obj, FName PropName, bool bFallback = false)
	{
		if (!Obj)
		{
			return bFallback;
		}
		if (const FBoolProperty* BoolProp = CastField<FBoolProperty>(Obj->GetClass()->FindPropertyByName(PropName)))
		{
			return BoolProp->GetPropertyValue_InContainer(Obj);
		}
		return bFallback;
	}

	static int32 ReadObjectIntProperty(const UObject* Obj, FName PropName, int32 Fallback = 0)
	{
		if (!Obj)
		{
			return Fallback;
		}
		if (const FIntProperty* IntProp = CastField<FIntProperty>(Obj->GetClass()->FindPropertyByName(PropName)))
		{
			return IntProp->GetPropertyValue_InContainer(Obj);
		}
		return Fallback;
	}

	/** Reads array element count via reflection (avoids MinimalAPI linker dependencies on UPhysicsAsset). */
	static int32 ReadObjectArrayPropertyCount(const UObject* Obj, FName PropName)
	{
		if (!Obj)
		{
			return 0;
		}
		if (const FArrayProperty* ArrayProp = CastField<FArrayProperty>(Obj->GetClass()->FindPropertyByName(PropName)))
		{
			FScriptArrayHelper Helper(ArrayProp, ArrayProp->ContainerPtrToValuePtr<void>(Obj));
			return Helper.Num();
		}
		return 0;
	}

	static FString DescribeCollisionTraceFlag(ECollisionTraceFlag Flag)
	{
		switch (Flag)
		{
		case CTF_UseDefault:          return TEXT("ProjectDefault");
		case CTF_UseSimpleAndComplex: return TEXT("SimpleAndComplex");
		case CTF_UseSimpleAsComplex:  return TEXT("UseSimpleAsComplex");
		case CTF_UseComplexAsSimple:  return TEXT("UseComplexAsSimple");
		default:                      return TEXT("Unknown");
		}
	}

	/**
	 * Reads Nanite PreserveArea across UE 5.3-5.8+:
	 * - UE 5.6+/5.8: FMeshNaniteSettings::ShapePreservation == ENaniteShapePreservation::PreserveArea
	 * - UE 5.3-5.5:  FMeshNaniteSettings::bPreserveArea
	 * Uses UObject property reflection on UStaticMesh::NaniteSettings to avoid version-specific compile errors.
	 */
	static bool ResolveNanitePreserveArea(const UStaticMesh* StaticMesh, const FMeshNaniteSettings& Nanite)
	{
		if (!StaticMesh)
		{
			return false;
		}
		const FStructProperty* NaniteProp = CastField<FStructProperty>(StaticMesh->GetClass()->FindPropertyByName(TEXT("NaniteSettings")));
		if (!NaniteProp || !NaniteProp->Struct)
		{
			return false;
		}
		if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(NaniteProp->Struct->FindPropertyByName(TEXT("ShapePreservation"))))
		{
			const FNumericProperty* Underlying = EnumProp->GetUnderlyingProperty();
			const UEnum* Enum = EnumProp->GetEnum();
			if (Underlying && Enum)
			{
				const int64 Val = Underlying->GetSignedIntPropertyValue(EnumProp->ContainerPtrToValuePtr<void>(&Nanite));
				const FString Name = Enum->GetNameStringByValue(Val);
				return Name.Equals(TEXT("PreserveArea"), ESearchCase::IgnoreCase)
					|| Name.EndsWith(TEXT("::PreserveArea"), ESearchCase::IgnoreCase);
			}
		}
		if (const FByteProperty* ByteProp = CastField<FByteProperty>(NaniteProp->Struct->FindPropertyByName(TEXT("ShapePreservation"))))
		{
			if (const UEnum* Enum = ByteProp->GetIntPropertyEnum())
			{
				const uint8 Val = ByteProp->GetPropertyValue_InContainer(&Nanite);
				const FString Name = Enum->GetNameStringByValue(Val);
				return Name.Equals(TEXT("PreserveArea"), ESearchCase::IgnoreCase)
					|| Name.EndsWith(TEXT("::PreserveArea"), ESearchCase::IgnoreCase);
			}
		}
		if (const FBoolProperty* BoolProp = CastField<FBoolProperty>(NaniteProp->Struct->FindPropertyByName(TEXT("bPreserveArea"))))
		{
			return BoolProp->GetPropertyValue_InContainer(&Nanite);
		}
		return false;
	}

	static bool IsNaniteIncompatibleBlendMode(EBlendMode Mode)
	{
		switch (Mode)
		{
		case BLEND_Translucent:
		case BLEND_Additive:
		case BLEND_Modulate:
		case BLEND_AlphaComposite:
		case BLEND_AlphaHoldout:
			return true;
		default:
			return false;
		}
	}
}

TSharedPtr<FWcwResolvedStaticMeshSpec> FWcwMeshSpecResolver::ResolveStaticMesh(
	const UStaticMesh* StaticMesh,
	const ITargetPlatform* TargetPlatform)
{
	if (!StaticMesh)
	{
		return nullptr;
	}

	const FStaticMeshRenderData* RenderData = StaticMesh->GetRenderData();
	if (!RenderData || RenderData->LODResources.Num() == 0)
	{
		return nullptr;
	}

	TSharedPtr<FWcwResolvedStaticMeshSpec> Spec = MakeShared<FWcwResolvedStaticMeshSpec>();
#if ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 7
	Spec->LODGroup = StaticMesh->GetLODGroup();
#else
	Spec->LODGroup = StaticMesh->LODGroup;
#endif

#if ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 7
	const FMeshNaniteSettings& Nanite = StaticMesh->GetNaniteSettings();
#else
	const FMeshNaniteSettings& Nanite = StaticMesh->NaniteSettings;
#endif
	Spec->bNaniteEnabled = (Nanite.bEnabled != 0);
	Spec->bNanitePreserveArea = WcwMeshResolverInternal::ResolveNanitePreserveArea(StaticMesh, Nanite);
	Spec->NaniteFallbackPercentTriangles = Nanite.FallbackPercentTriangles;

	Spec->AuthoredLODCount = RenderData->LODResources.Num();
	const int32 RawMinLOD = WcwMeshResolverInternal::ReadObjectPerPlatformInt(StaticMesh, TEXT("MinLOD"), TargetPlatform, 0);
	Spec->PlatformMinLOD = FMath::Clamp(RawMinLOD, 0, Spec->AuthoredLODCount - 1);
	Spec->CookedTopLODIndex = Spec->PlatformMinLOD;
	Spec->CookedLODCount = FMath::Max(1, Spec->AuthoredLODCount - Spec->PlatformMinLOD);

	const FStaticMeshLODResources& LOD0 = RenderData->LODResources[0];
	Spec->AuthoredLOD0Triangles = LOD0.GetNumTriangles();
	Spec->AuthoredLOD0Vertices = LOD0.GetNumVertices();

	const FStaticMeshLODResources& TopLOD = RenderData->LODResources[Spec->CookedTopLODIndex];
	Spec->CookedTopLODTriangles = TopLOD.GetNumTriangles();
	Spec->CookedTopLODVertices = TopLOD.GetNumVertices();
	Spec->CookedTopLODUVChannels = TopLOD.GetNumTexCoords();
	Spec->CookedTopLODSections = TopLOD.Sections.Num();

	const TArray<FStaticMaterial>& StaticMats = StaticMesh->GetStaticMaterials();
	Spec->MaterialSlotCount = StaticMats.Num();

	TArray<FString> IncompatibleMatList;
	TMap<const UMaterialInterface*, TArray<int32>> MatSlotMap;
	for (int32 SlotIdx = 0; SlotIdx < StaticMats.Num(); ++SlotIdx)
	{
		const FStaticMaterial& Slot = StaticMats[SlotIdx];
		if (const UMaterialInterface* Mat = Slot.MaterialInterface)
		{
			MatSlotMap.FindOrAdd(Mat).Add(SlotIdx);
			const EBlendMode Blend = Mat->GetBlendMode();
			if (WcwMeshResolverInternal::IsNaniteIncompatibleBlendMode(Blend))
			{
				Spec->bHasNaniteIncompatibleBlendMode = true;
				IncompatibleMatList.AddUnique(Mat->GetName());
			}
			else if (Blend == BLEND_Masked)
			{
				Spec->bHasMaskedMaterial = true;
			}
		}
		else
		{
			Spec->NullMaterialSlotCount++;
		}
	}
	TArray<FString> DupParts;
	for (const TPair<const UMaterialInterface*, TArray<int32>>& Pair : MatSlotMap)
	{
		if (Pair.Value.Num() > 1 && Pair.Key)
		{
			Spec->DuplicateMaterialExtraSlots += (Pair.Value.Num() - 1);
			TArray<FString> IdxStrs;
			for (int32 Idx : Pair.Value) { IdxStrs.Add(FString::FromInt(Idx)); }
			DupParts.Add(FString::Printf(TEXT("%s (Slots %s)"), *Pair.Key->GetName(), *FString::Join(IdxStrs, TEXT(","))));
		}
	}
	Spec->DuplicateMaterialSummary = FString::Join(DupParts, TEXT("; "));
	Spec->IncompatibleMaterialNames = FString::Join(IncompatibleMatList, TEXT(", "));

	Spec->bAllowCPUAccess = WcwMeshResolverInternal::ReadObjectBoolProperty(StaticMesh, TEXT("bAllowCPUAccess"), false);
	Spec->bGenerateMeshDistanceField = WcwMeshResolverInternal::ReadObjectBoolProperty(StaticMesh, TEXT("bGenerateMeshDistanceField"), false);
	Spec->bSupportRayTracing = WcwMeshResolverInternal::ReadObjectBoolProperty(StaticMesh, TEXT("bSupportRayTracing"), false);
	Spec->LODForCollision = FMath::Clamp(
		WcwMeshResolverInternal::ReadObjectIntProperty(StaticMesh, TEXT("LODForCollision"), 0),
		0,
		Spec->AuthoredLODCount - 1);

	const FStaticMeshLODResources& CollisionLOD = RenderData->LODResources[Spec->LODForCollision];
	Spec->CollisionSourceTriangles = CollisionLOD.GetNumTriangles();
	Spec->CollisionSourceVertices = CollisionLOD.GetNumVertices();

	if (const UBodySetup* BodySetup = StaticMesh->GetBodySetup())
	{
		const ECollisionTraceFlag TraceFlag = BodySetup->CollisionTraceFlag;
		Spec->bUsesComplexAsSimpleCollision = (TraceFlag == CTF_UseComplexAsSimple);
		Spec->CollisionComplexityLabel = WcwMeshResolverInternal::DescribeCollisionTraceFlag(TraceFlag);
		Spec->SimpleCollisionPrimitiveCount = BodySetup->AggGeom.GetElementCount();
	}
	else
	{
		Spec->CollisionComplexityLabel = TEXT("NoBodySetup");
	}

	// Approximate cooked render buffer bytes across active cooked LODs (~28 bytes/vert + 4 bytes*UV + index bytes)
	int64 TotalRenderBytes = 0;
	for (int32 LodIdx = Spec->CookedTopLODIndex; LodIdx < Spec->AuthoredLODCount; ++LodIdx)
	{
		const FStaticMeshLODResources& L = RenderData->LODResources[LodIdx];
		const int64 BytesPerVert = 24 + (int64)L.GetNumTexCoords() * 4;
		const int64 BytesPerIndex = (L.GetNumVertices() > 65535) ? 4 : 2;
		TotalRenderBytes += (int64)L.GetNumVertices() * BytesPerVert + (int64)L.GetNumTriangles() * 3 * BytesPerIndex;
	}
	// LightmapUV & LightmapResolution + fast grid-based overlap/OOB approximation
	if (const IConsoleVariable* StaticLightingCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AllowStaticLighting")))
	{
		Spec->bProjectAllowsStaticLighting = (StaticLightingCVar->GetInt() != 0);
	}
	Spec->LightMapCoordinateIndex = WcwMeshResolverInternal::ReadObjectIntProperty(StaticMesh, TEXT("LightMapCoordinateIndex"), 0);
	Spec->LightMapResolution = WcwMeshResolverInternal::ReadObjectIntProperty(StaticMesh, TEXT("LightMapResolution"), 64);
#if WITH_EDITOR
	if (StaticMesh->GetNumSourceModels() > 0)
	{
		const FMeshBuildSettings& BuildSettings = StaticMesh->GetSourceModel(0).BuildSettings;
		Spec->bGenerateLightmapUVs = BuildSettings.bGenerateLightmapUVs;
		Spec->MinLightmapResolution = BuildSettings.MinLightmapResolution;
	}
#endif
	Spec->bHasValidLightmapUVChannel = (Spec->LightMapCoordinateIndex >= 0 && Spec->LightMapCoordinateIndex < (int32)LOD0.GetNumTexCoords());

	if (Spec->bProjectAllowsStaticLighting && Spec->bHasValidLightmapUVChannel && LOD0.GetNumTriangles() > 0 && LOD0.GetNumTriangles() <= 150000)
	{
		const int32 GridRes = FMath::Clamp(Spec->LightMapResolution, 32, 128);
		TArray<int32> CellOwnerTri;
		CellOwnerTri.Init(INDEX_NONE, GridRes * GridRes);

		const FIndexArrayView Indices = LOD0.IndexBuffer.GetArrayView();
		const uint32 NumVerts = LOD0.GetNumVertices();
		const uint32 UVCh = (uint32)Spec->LightMapCoordinateIndex;
		const int32 NumTris = Indices.Num() / 3;

		int32 OverlappingTris = 0;
		int32 OutOfBoundsTris = 0;

		for (int32 TriIdx = 0; TriIdx < NumTris; ++TriIdx)
		{
			const uint32 I0 = Indices[TriIdx * 3 + 0];
			const uint32 I1 = Indices[TriIdx * 3 + 1];
			const uint32 I2 = Indices[TriIdx * 3 + 2];
			if (I0 >= NumVerts || I1 >= NumVerts || I2 >= NumVerts)
			{
				continue;
			}

			const FVector2f UV0 = LOD0.VertexBuffers.StaticMeshVertexBuffer.GetVertexUV(I0, UVCh);
			const FVector2f UV1 = LOD0.VertexBuffers.StaticMeshVertexBuffer.GetVertexUV(I1, UVCh);
			const FVector2f UV2 = LOD0.VertexBuffers.StaticMeshVertexBuffer.GetVertexUV(I2, UVCh);

			const bool bOOB =
				UV0.X < -0.001f || UV0.X > 1.001f || UV0.Y < -0.001f || UV0.Y > 1.001f ||
				UV1.X < -0.001f || UV1.X > 1.001f || UV1.Y < -0.001f || UV1.Y > 1.001f ||
				UV2.X < -0.001f || UV2.X > 1.001f || UV2.Y < -0.001f || UV2.Y > 1.001f;
			if (bOOB)
			{
				OutOfBoundsTris++;
			}

			// Sample centroid and 3 interior points (barycentric) to avoid shared-edge vertex false positives
			const FVector2f Samples[4] = {
				(UV0 + UV1 + UV2) / 3.0f,
				(UV0 * 0.6f + UV1 * 0.2f + UV2 * 0.2f),
				(UV0 * 0.2f + UV1 * 0.6f + UV2 * 0.2f),
				(UV0 * 0.2f + UV1 * 0.2f + UV2 * 0.6f)
			};

			bool bTriOverlapped = false;
			for (int32 S = 0; S < 4; ++S)
			{
				const int32 GX = FMath::Clamp(FMath::FloorToInt(Samples[S].X * (float)GridRes), 0, GridRes - 1);
				const int32 GY = FMath::Clamp(FMath::FloorToInt(Samples[S].Y * (float)GridRes), 0, GridRes - 1);
				const int32 CellIdx = GY * GridRes + GX;
				if (CellOwnerTri[CellIdx] == INDEX_NONE)
				{
					CellOwnerTri[CellIdx] = TriIdx;
				}
				else if (CellOwnerTri[CellIdx] != TriIdx)
				{
					bTriOverlapped = true;
				}
			}
			if (bTriOverlapped)
			{
				OverlappingTris++;
			}
		}

		if (NumTris > 0)
		{
			Spec->LightmapUVOverlapRatio = (float)OverlappingTris / (float)NumTris;
			Spec->LightmapUVOutOfBoundsRatio = (float)OutOfBoundsTris / (float)NumTris;
		}
	}

	Spec->EstimatedRenderBufferBytes = TotalRenderBytes;

	if (Spec->bAllowCPUAccess)
	{
		Spec->EstimatedCpuDuplicateBytes = TotalRenderBytes;
	}

	if (Spec->bUsesComplexAsSimpleCollision)
	{
		// Approximate Chaos TriMesh memory footprint (vertices + triangle indices + BVH node overhead)
		Spec->EstimatedComplexCollisionBytes =
			(int64)Spec->CollisionSourceVertices * 12 +
			(int64)Spec->CollisionSourceTriangles * 28;
	}

	return Spec;
}

TSharedPtr<FWcwResolvedSkeletalMeshSpec> FWcwMeshSpecResolver::ResolveSkeletalMesh(
	const USkeletalMesh* SkeletalMesh,
	const ITargetPlatform* TargetPlatform)
{
	if (!SkeletalMesh)
	{
		return nullptr;
	}

	const FSkeletalMeshRenderData* RenderData = SkeletalMesh->GetResourceForRendering();
	if (!RenderData || RenderData->LODRenderData.Num() == 0)
	{
		return nullptr;
	}

	TSharedPtr<FWcwResolvedSkeletalMeshSpec> Spec = MakeShared<FWcwResolvedSkeletalMeshSpec>();
	if (const USkeletalMeshLODSettings* LODSettings = SkeletalMesh->GetLODSettings())
	{
		Spec->LODSettingsName = LODSettings->GetFName();
	}

	Spec->AuthoredLODCount = RenderData->LODRenderData.Num();
	int32 RawMinLOD = WcwMeshResolverInternal::ReadObjectPerPlatformInt(SkeletalMesh, TEXT("MinLod"), TargetPlatform, -1);
	if (RawMinLOD < 0)
	{
		RawMinLOD = WcwMeshResolverInternal::ReadObjectPerPlatformInt(SkeletalMesh, TEXT("MinLOD"), TargetPlatform, 0);
	}
	Spec->PlatformMinLOD = FMath::Clamp(RawMinLOD, 0, Spec->AuthoredLODCount - 1);
	Spec->CookedTopLODIndex = Spec->PlatformMinLOD;
	Spec->CookedLODCount = FMath::Max(1, Spec->AuthoredLODCount - Spec->PlatformMinLOD);

	const FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
	Spec->AuthoredLOD0Triangles = LOD0.GetTotalFaces();
	Spec->AuthoredLOD0Vertices = LOD0.GetNumVertices();

	const FSkeletalMeshLODRenderData& TopLOD = RenderData->LODRenderData[Spec->CookedTopLODIndex];
	Spec->CookedTopLODTriangles = TopLOD.GetTotalFaces();
	Spec->CookedTopLODVertices = TopLOD.GetNumVertices();
	Spec->CookedTopLODUVChannels = TopLOD.GetNumTexCoords();
	Spec->CookedTopLODSections = TopLOD.RenderSections.Num();
	Spec->CookedTopLODActiveBones = TopLOD.ActiveBoneIndices.Num();

	int32 MaxInfluences = 0;
	for (const FSkelMeshRenderSection& Sec : TopLOD.RenderSections)
	{
		MaxInfluences = FMath::Max(MaxInfluences, Sec.MaxBoneInfluences);
	}
	Spec->MaxBoneInfluences = FMath::Max(1, MaxInfluences);

	Spec->RefSkeletonTotalBones = SkeletalMesh->GetRefSkeleton().GetNum();
	Spec->MaterialSlotCount = SkeletalMesh->GetMaterials().Num();

	if (const UObject* PhysAssetObj = reinterpret_cast<const UObject*>(SkeletalMesh->GetPhysicsAsset()))
	{
		Spec->bHasPhysicsAsset = true;
		Spec->PhysicsBodyCount = WcwMeshResolverInternal::ReadObjectArrayPropertyCount(PhysAssetObj, TEXT("SkeletalBodySetups"));
	}

	int64 TotalRenderBytes = 0;
	for (int32 LodIdx = Spec->CookedTopLODIndex; LodIdx < Spec->AuthoredLODCount; ++LodIdx)
	{
		const FSkeletalMeshLODRenderData& L = RenderData->LODRenderData[LodIdx];
		int32 LodMaxInf = 4;
		for (const FSkelMeshRenderSection& Sec : L.RenderSections)
		{
			LodMaxInf = FMath::Max(LodMaxInf, Sec.MaxBoneInfluences);
		}
		const int64 SkinWeightBytes = (LodMaxInf > 4) ? 16 : 8;
		const int64 BytesPerVert = 28 + SkinWeightBytes + (int64)L.GetNumTexCoords() * 4;
		const int64 BytesPerIndex = (L.GetNumVertices() > 65535) ? 4 : 2;
		TotalRenderBytes += (int64)L.GetNumVertices() * BytesPerVert + (int64)L.GetTotalFaces() * 3 * BytesPerIndex;
	}
	Spec->EstimatedRenderBufferBytes = TotalRenderBytes;
	Spec->bEnablePerPolyCollision = SkeletalMesh->GetEnablePerPolyCollision();
	for (int32 LODIdx = Spec->PlatformMinLOD; LODIdx < SkeletalMesh->GetLODNum(); ++LODIdx)
	{
		if (const FSkeletalMeshLODInfo* LODInfo = SkeletalMesh->GetLODInfo(LODIdx))
		{
			if (LODInfo->bAllowCPUAccess)
			{
				Spec->bAllowCPUAccess = true;
				break;
			}
		}
	}
	Spec->EstimatedCpuDuplicateBytes = Spec->bAllowCPUAccess ? Spec->EstimatedRenderBufferBytes : 0;

	return Spec;
}
