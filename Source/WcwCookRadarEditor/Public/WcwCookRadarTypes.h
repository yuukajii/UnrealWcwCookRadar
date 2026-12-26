// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#pragma once

#include "CoreMinimal.h"
#include "AssetRegistry/AssetData.h"
#include "Engine/TextureDefines.h"
#include "PixelFormat.h"
#include "WcwCookRadarTypes.generated.h"

class ITargetPlatform;

#define WCW_COOK_RADAR_VERSION_TEXT TEXT("0.5.4")

DECLARE_LOG_CATEGORY_EXTERN(LogWcwCookRadar, Log, All);

UENUM(BlueprintType)
enum class EWcwRadarAssetType : uint8
{
	Texture2D    UMETA(DisplayName = "Texture2D"),
	StaticMesh   UMETA(DisplayName = "StaticMesh"),
	SkeletalMesh UMETA(DisplayName = "SkeletalMesh"),
	Material     UMETA(DisplayName = "Material")
};

UENUM(BlueprintType)
enum class EWcwRadarLanguage : uint8
{
	Auto     UMETA(DisplayName = "Auto (Follow Editor / OS Culture)"),
	Japanese UMETA(DisplayName = "Japanese"),
	English  UMETA(DisplayName = "English")
};

UENUM(BlueprintType)
enum class EWcwRadarCookScopeMode : uint8
{
	AllProjectContent         UMETA(DisplayName = "All Project Content (Exclude NeverCook Only)"),
	AlwaysCookDirectoriesOnly UMETA(DisplayName = "AlwaysCook Directories Only (Project Packaging Settings)")
};

UENUM(BlueprintType)
enum class EWcwRadarSeverity : uint8
{
	UseRuleDefault UMETA(DisplayName = "Inherit Rule Default"),
	Info           UMETA(DisplayName = "Info (Advisory)"),
	Warning        UMETA(DisplayName = "Warning"),
	Error          UMETA(DisplayName = "Error (Fails Strict Gate)")
};

UENUM(BlueprintType)
enum class EWcwCompressionDropReason : uint8
{
	None                      UMETA(DisplayName = "None (Maintained / N/A)"),
	DownscaleBrokeMultipleOf4 UMETA(DisplayName = "Downscale Broke Multiple-of-4 (Uncompressed Fallback)"),
	SourceNotMultipleOf4      UMETA(DisplayName = "Source Not Multiple-of-4 Without Padding"),
	PlatformFallback          UMETA(DisplayName = "Platform Format Fallback to Uncompressed")
};

UENUM(BlueprintType)
enum class EWcwResolutionLimit : uint8
{
	Unlimited = 0 UMETA(DisplayName = "Unlimited"),
	Res_64        UMETA(DisplayName = "64 px"),
	Res_128       UMETA(DisplayName = "128 px"),
	Res_256       UMETA(DisplayName = "256 px"),
	Res_512       UMETA(DisplayName = "512 px"),
	Res_1024      UMETA(DisplayName = "1024 px"),
	Res_2048      UMETA(DisplayName = "2048 px"),
	Res_4096      UMETA(DisplayName = "4096 px"),
	Res_8192      UMETA(DisplayName = "8192 px")
};

UENUM(BlueprintType)
enum class EWcwCookedFormat : uint8
{
	BC7      UMETA(DisplayName = "BC7 (High-Quality RGBA / RGB)"),
	BC6H     UMETA(DisplayName = "BC6H (HDR Compressed)"),
	BC5      UMETA(DisplayName = "BC5 (NormalMap 2ch)"),
	BC4      UMETA(DisplayName = "BC4 (Single Channel Alpha/Gray)"),
	DXT1     UMETA(DisplayName = "DXT1 / BC1 (No Alpha 4bpp)"),
	DXT5     UMETA(DisplayName = "DXT5 / BC3 (RGBA 8bpp)"),
	ASTC_4x4 UMETA(DisplayName = "ASTC_4x4 (High-Quality Mobile)"),
	ASTC_6x6 UMETA(DisplayName = "ASTC_6x6 (Standard Mobile)"),
	ASTC_8x8 UMETA(DisplayName = "ASTC_8x8 (Compact Mobile)"),
	G8       UMETA(DisplayName = "G8 (1ch Uncompressed Grayscale)"),
	BGRA8    UMETA(DisplayName = "BGRA8 (4ch Uncompressed RGBA)"),
	RGBA16F  UMETA(DisplayName = "RGBA16F (Uncompressed HDR)")
};

UENUM(BlueprintType)
enum class EWcwNaniteFilterMode : uint8
{
	Any               UMETA(DisplayName = "Any (Nanite & Non-Nanite)"),
	NaniteEnabledOnly UMETA(DisplayName = "Nanite Enabled Only"),
	NonNaniteOnly     UMETA(DisplayName = "Non-Nanite Only")
};

UENUM(BlueprintType)
enum class EWcwRadarRulePreset : uint8
{
	UI_TextureStandard             UMETA(DisplayName = "UI Texture Standard (NoMips / CompressionDrop / BC7 Advisor)"),
	World3D_TextureAndAlpha        UMETA(DisplayName = "3D Texture Standard (Mips / CompressionDrop / Unused Alpha)"),
	Folder_TextureGroupPolicy      UMETA(DisplayName = "Folder TextureGroup Policy"),
	NormalMap_FormatSpec           UMETA(DisplayName = "NormalMap Standard (BC5/ASTC / Mips / Flat Normal)"),
	StaticMesh_EnvironmentStandard UMETA(DisplayName = "Environment StaticMesh Standard (Collision / Nanite / LOD / Lightmap)"),
	SkeletalMesh_CharacterStandard UMETA(DisplayName = "Character SkeletalMesh Standard (Polys / LODs / Slots / Bones)"),
	Material_HardwareAndCompile    UMETA(DisplayName = "Material Standard (Unique MPCs / VertexInterpolator / Samplers)")
};

namespace WcwCookRadarUtils
{
	inline FName CookedFormatEnumToName(EWcwCookedFormat Fmt)
	{
		switch (Fmt)
		{
		case EWcwCookedFormat::BC7:      return FName(TEXT("BC7"));
		case EWcwCookedFormat::BC6H:     return FName(TEXT("BC6H"));
		case EWcwCookedFormat::BC5:      return FName(TEXT("BC5"));
		case EWcwCookedFormat::BC4:      return FName(TEXT("BC4"));
		case EWcwCookedFormat::DXT1:     return FName(TEXT("DXT1"));
		case EWcwCookedFormat::DXT5:     return FName(TEXT("DXT5"));
		case EWcwCookedFormat::ASTC_4x4: return FName(TEXT("ASTC_4x4"));
		case EWcwCookedFormat::ASTC_6x6: return FName(TEXT("ASTC_6x6"));
		case EWcwCookedFormat::ASTC_8x8: return FName(TEXT("ASTC_8x8"));
		case EWcwCookedFormat::G8:       return FName(TEXT("G8"));
		case EWcwCookedFormat::BGRA8:    return FName(TEXT("BGRA8"));
		case EWcwCookedFormat::RGBA16F:  return FName(TEXT("RGBA16F"));
		default:                         return NAME_None;
		}
	}

	inline int32 ResolutionLimitToInt(EWcwResolutionLimit Limit)
	{
		switch (Limit)
		{
		case EWcwResolutionLimit::Res_64:   return 64;
		case EWcwResolutionLimit::Res_128:  return 128;
		case EWcwResolutionLimit::Res_256:  return 256;
		case EWcwResolutionLimit::Res_512:  return 512;
		case EWcwResolutionLimit::Res_1024: return 1024;
		case EWcwResolutionLimit::Res_2048: return 2048;
		case EWcwResolutionLimit::Res_4096: return 4096;
		case EWcwResolutionLimit::Res_8192: return 8192;
		default:                            return 0;
		}
	}

	inline FString AssetTypeToDisplayLabel(EWcwRadarAssetType Type)
	{
		switch (Type)
		{
		case EWcwRadarAssetType::Texture2D:    return TEXT("Texture2D");
		case EWcwRadarAssetType::StaticMesh:   return TEXT("StaticMesh");
		case EWcwRadarAssetType::SkeletalMesh: return TEXT("SkeletalMesh");
		case EWcwRadarAssetType::Material:     return TEXT("Material");
		default:                               return TEXT("Asset");
		}
	}
}

struct WCWCOOKRADAREDITOR_API FWcwResolvedTextureSpec
{
	// --- Source Intent ---
	int32 SourceSizeX = 0;
	int32 SourceSizeY = 0;
	int32 PaddedBaseSizeX = 0;
	int32 PaddedBaseSizeY = 0;
	TEnumAsByte<TextureGroup> LODGroup = TEXTUREGROUP_World;
	TEnumAsByte<TextureCompressionSettings> CompressionSettings = TC_Default;
	TEnumAsByte<TextureMipGenSettings> AssetMipGenSettings = TMGS_FromTextureGroup;
	TEnumAsByte<ETexturePowerOfTwoSetting::Type> PowerOfTwoMode = ETexturePowerOfTwoSetting::None;
	bool bHasSourceAlpha = false;
	bool bAutoDXTDroppedOpaqueAlpha = false;
	bool bIsFlatNormalMap = false;
	bool bIsConstantColorTexture = false;
	uint8 ColorMaxChannelSpread = 255;
	bool bCompressionNoAlpha = false;
	bool bSRGB = false;
	bool bNeverStream = false;
	bool bVirtualTextureStreaming = false;
	bool bIs2DTexture = true;

	// --- Cooked / Resolved Reality ---
	TextureMipGenSettings EffectiveMipGenSettings = TMGS_SimpleAverage;
	float ConfiguredDownscale = 1.0f;
	float AppliedDownscale = 1.0f;
	int32 CookedLODBias = 0;
	int32 EffectiveMaxLODSize = 0;
	int32 CookedSizeX = 0;
	int32 CookedSizeY = 0;
	int32 CookedMipCount = 1;

	FName PlatformReportedFormat = NAME_None;
	FName ExpectedIdealFormat = NAME_None;
	FName ActualCookedFormat = NAME_None;

	bool bPlatformUsesASTCForDefault = false;
	bool bIntendsBlock4x4Compression = false;
	bool bBaseWasMultipleOf4 = false;
	bool bMaintainsMultipleOf4 = false;
	bool bDownscaleIgnoredDueToMips = false;
	bool bForcedNoMipsDueToNPOT = false;
	bool bCompressionDropped = false;
	EWcwCompressionDropReason CompressionDropReason = EWcwCompressionDropReason::None;

	int64 EstimatedActualBytes = 0;
	int64 EstimatedBlockCompressedBytes = 0;
};

struct WCWCOOKRADAREDITOR_API FWcwResolvedStaticMeshSpec
{
	FName LODGroup = NAME_None;
	bool bNaniteEnabled = false;
	bool bNanitePreserveArea = false;
	float NaniteFallbackPercentTriangles = 1.0f;

	int32 AuthoredLODCount = 0;
	int32 PlatformMinLOD = 0;
	int32 CookedLODCount = 0;
	int32 CookedTopLODIndex = 0;

	int32 AuthoredLOD0Triangles = 0;
	int32 AuthoredLOD0Vertices = 0;
	int32 CookedTopLODTriangles = 0;
	int32 CookedTopLODVertices = 0;
	int32 CookedTopLODUVChannels = 0;
	int32 CookedTopLODSections = 0;

	int32 MaterialSlotCount = 0;
	int32 NullMaterialSlotCount = 0;
	int32 DuplicateMaterialExtraSlots = 0;
	FString DuplicateMaterialSummary;
	bool bHasNaniteIncompatibleBlendMode = false;
	bool bHasMaskedMaterial = false;
	FString IncompatibleMaterialNames;

	bool bUsesComplexAsSimpleCollision = false;
	FString CollisionComplexityLabel;
	int32 SimpleCollisionPrimitiveCount = 0;
	int32 LODForCollision = 0;
	int32 CollisionSourceTriangles = 0;
	int32 CollisionSourceVertices = 0;

	bool bAllowCPUAccess = false;
	bool bGenerateMeshDistanceField = false;
	bool bSupportRayTracing = true;

	int64 EstimatedRenderBufferBytes = 0;
	int64 EstimatedComplexCollisionBytes = 0;
	int64 EstimatedCpuDuplicateBytes = 0;

	int32 LightMapCoordinateIndex = 0;
	int32 LightMapResolution = 64;
	int32 MinLightmapResolution = 64;
	bool bGenerateLightmapUVs = false;
	bool bHasValidLightmapUVChannel = false;
	bool bProjectAllowsStaticLighting = true;
	float LightmapUVOverlapRatio = 0.0f;
	float LightmapUVOutOfBoundsRatio = 0.0f;
};

struct WCWCOOKRADAREDITOR_API FWcwResolvedSkeletalMeshSpec
{
	FName LODSettingsName = NAME_None;
	int32 AuthoredLODCount = 0;
	int32 PlatformMinLOD = 0;
	int32 CookedLODCount = 0;
	int32 CookedTopLODIndex = 0;

	int32 AuthoredLOD0Triangles = 0;
	int32 AuthoredLOD0Vertices = 0;
	int32 CookedTopLODTriangles = 0;
	int32 CookedTopLODVertices = 0;
	int32 CookedTopLODUVChannels = 0;
	int32 CookedTopLODSections = 0;

	int32 RefSkeletonTotalBones = 0;
	int32 CookedTopLODActiveBones = 0;
	int32 MaxBoneInfluences = 4;
	int32 MaterialSlotCount = 0;

	bool bHasPhysicsAsset = false;
	int32 PhysicsBodyCount = 0;
	bool bAllowCPUAccess = false;
	bool bEnablePerPolyCollision = false;

	int64 EstimatedRenderBufferBytes = 0;
	int64 EstimatedCpuDuplicateBytes = 0;
};

struct WCWCOOKRADAREDITOR_API FWcwResolvedMaterialSpec
{
	FString MaterialDomainLabel;
	FString BlendModeLabel;
	int32 UniqueMPCCount = 0;
	TArray<FString> UniqueMPCNames;
	int32 VertexInterpolatorCount = 0;
	int32 CustomizedUVCount = 0;
	int32 TotalVertexInterpolatorAndCustomUVs = 0;
	int32 TotalTextureSampleCount = 0;
	int32 DedicatedTextureSamplerCount = 0;
	int32 SharedTextureSamplerCount = 0;
	int32 CalledMaterialFunctionCount = 0;
};

struct WCWCOOKRADAREDITOR_API FWcwCachedTextureSourceScan
{
	bool bVarianceEvaluated = false;
	bool bVarianceValid = false;
	bool bIsFlatNormalMap = false;
	bool bIsConstantColorTexture = false;
	uint8 ColorMaxChannelSpread = 255;

	int32 CachedAlphaThreshold = -1;
	bool bAlphaValid = false;
	uint8 MinAlpha = 0;
	uint8 MaxAlpha = 255;
	double NearOpaqueRatio = 0.0;
};

struct WCWCOOKRADAREDITOR_API FWcwRadarAssetContext
{
	EWcwRadarAssetType AssetType = EWcwRadarAssetType::Texture2D;
	FAssetData AssetData;
	const UObject* LoadedAsset = nullptr;
	const ITargetPlatform* TargetPlatform = nullptr;
	FString PlatformName;

	TSharedPtr<FWcwResolvedTextureSpec> TextureSpec;
	TSharedPtr<FWcwResolvedStaticMeshSpec> StaticMeshSpec;
	TSharedPtr<FWcwResolvedSkeletalMeshSpec> SkeletalMeshSpec;
	TSharedPtr<FWcwResolvedMaterialSpec> MaterialSpec;
	TSharedPtr<FWcwCachedTextureSourceScan> TextureSourceCache;

	FString GetPackagePathString() const
	{
		return AssetData.PackagePath.ToString();
	}

	FString GetAssetNameString() const
	{
		return AssetData.AssetName.ToString();
	}

	FString GetObjectPathString() const
	{
		return AssetData.GetSoftObjectPath().ToString();
	}
};

USTRUCT()
struct WCWCOOKRADAREDITOR_API FWcwRadarFinding
{
	GENERATED_BODY()

	UPROPERTY()
	FName RuleId = NAME_None;

	UPROPERTY()
	FString EvaluatorTag;

	UPROPERTY()
	EWcwRadarSeverity Severity = EWcwRadarSeverity::Warning;

	UPROPERTY()
	FString AssetTypeLabel = TEXT("Texture2D");

	UPROPERTY()
	FString AssetPath;

	UPROPERTY()
	FString AssetName;

	UPROPERTY()
	FString PlatformName;

	/** TextureGroup name for textures, or LODGroup / Mesh category label for meshes. */
	UPROPERTY()
	FString TextureGroupName;

	UPROPERTY()
	FString SummaryMessage;

	UPROPERTY()
	FString IntentDetail;

	UPROPERTY()
	FString CookedDetail;

	UPROPERTY()
	FString RecommendedAction;

	UPROPERTY()
	FString SummaryMessageJa;

	UPROPERTY()
	FString SummaryMessageEn;

	UPROPERTY()
	FString RecommendedActionJa;

	UPROPERTY()
	FString RecommendedActionEn;

	UPROPERTY()
	int64 CurrentVramBytes = 0;

	UPROPERTY()
	int64 EstimatedSavedBytes = 0;
};

USTRUCT()
struct WCWCOOKRADAREDITOR_API FWcwRadarRuleMatchStat
{
	GENERATED_BODY()

	UPROPERTY()
	FName RuleId = NAME_None;

	UPROPERTY()
	FString RuleName;

	UPROPERTY()
	FString AssetTypeLabel;

	UPROPERTY()
	int32 MatchedAssetCount = 0;

	UPROPERTY()
	int32 FindingCount = 0;
};

USTRUCT()
struct WCWCOOKRADAREDITOR_API FWcwRadarFolderStat
{
	GENERATED_BODY()

	UPROPERTY()
	FString FolderPath;

	UPROPERTY()
	int32 AssetCount = 0;

	UPROPERTY()
	int64 EstimatedActualBytes = 0;

	UPROPERTY()
	int64 EstimatedSavedBytes = 0;

	UPROPERTY()
	int32 ErrorCount = 0;

	UPROPERTY()
	int32 WarningCount = 0;

	UPROPERTY()
	bool bInAlwaysCookDirectories = false;
};

USTRUCT()
struct WCWCOOKRADAREDITOR_API FWcwRadarAuditReport
{
	GENERATED_BODY()

	UPROPERTY()
	FString GeneratedAtIso8601;

	UPROPERTY()
	FString ProjectName;

	UPROPERTY()
	FString RuleSetPath;

	UPROPERTY()
	bool bUsedCookedAssetRegistry = false;

	UPROPERTY()
	bool bWarnOnZeroMatchRules = true;

	UPROPERTY()
	TArray<FString> AuditedPlatforms;

	UPROPERTY()
	int32 TotalAssetsScanned = 0;

	UPROPERTY()
	int32 ScannedTextureCount = 0;

	UPROPERTY()
	int32 ScannedStaticMeshCount = 0;

	UPROPERTY()
	int32 ScannedSkeletalMeshCount = 0;

	UPROPERTY()
	int32 ScannedMaterialCount = 0;

	UPROPERTY()
	int32 DirectLoadedAssetCount = 0;

	UPROPERTY()
	int32 ZeroLoadPrunedAssetCount = 0;

	UPROPERTY()
	int32 ErrorCount = 0;

	UPROPERTY()
	int32 WarningCount = 0;

	UPROPERTY()
	int32 InfoCount = 0;

	UPROPERTY()
	int32 ExcludedFindingCount = 0;

	UPROPERTY()
	FString LanguageCode = TEXT("ja");

	UPROPERTY()
	int64 TotalEstimatedActualBytes = 0;

	UPROPERTY()
	int64 TotalEstimatedSavedBytes = 0;

	UPROPERTY()
	TArray<FWcwRadarFolderStat> FolderStats;

	UPROPERTY()
	TArray<FWcwRadarRuleMatchStat> RuleStats;

	UPROPERTY()
	TArray<FWcwRadarFinding> Findings;
};
