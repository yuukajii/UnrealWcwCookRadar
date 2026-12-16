// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Runtime/Launch/Resources/Version.h"
#include "WcwCookRadarTypes.h"
#if ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 5
#include "StructUtils/InstancedStruct.h"
#else
#include "InstancedStruct.h"
#endif
#include "WcwCookRadarRuleFragments.generated.h"

UENUM(BlueprintType)
enum class EWcwNameMatchMode : uint8
{
	Any        UMETA(DisplayName = "Any"),
	StartsWith UMETA(DisplayName = "Starts With (Prefix)"),
	EndsWith   UMETA(DisplayName = "Ends With (Suffix)"),
	Contains   UMETA(DisplayName = "Contains"),
	Regex      UMETA(DisplayName = "Regex")
};

UENUM(BlueprintType)
enum class EWcwMipRequirement : uint8
{
	DoNotCheck   UMETA(DisplayName = "Do Not Check (Ignore)"),
	MustBeNoMips UMETA(DisplayName = "Must Be No Mips (CookedMipCount == 1)"),
	MustHaveMips UMETA(DisplayName = "Must Have Mips (Streaming / MipCount >= 2)")
};

UENUM(BlueprintType)
enum class EWcwAlphaCheckMode : uint8
{
	DoNotCheck                    UMETA(DisplayName = "Ignore (Do Not Check)"),
	DetectConstantOrNearOpaqueDXT5 UMETA(DisplayName = "Detect Unused Alpha (Constant / Near-Opaque DXT5 Bloat)"),
	DisallowAnyAlphaDXT5          UMETA(DisplayName = "Disallow Any Alpha DXT5 (Opaque / RGB Mask Folders)")
};

UENUM(BlueprintType)
enum class EWcwNanitePolicyMode : uint8
{
	DoNotEnforce  UMETA(DisplayName = "Do Not Enforce (Material Conflicts Only)"),
	RequireNanite UMETA(DisplayName = "Require Nanite Enabled"),
	ForbidNanite  UMETA(DisplayName = "Forbid Nanite (Non-Nanite Only)")
};

// ============================================================================
// 1. Optional Advanced Selectors (Backward-Compatible & Custom C++ Extensible)
// ============================================================================

USTRUCT()
struct WCWCOOKRADAREDITOR_API FWcwRadarSelectorBase
{
	GENERATED_BODY()

	virtual ~FWcwRadarSelectorBase() = default;

	virtual bool Matches(const FWcwRadarAssetContext& Context) const
	{
		return true;
	}

	virtual bool ValidateRuleConfig(TArray<FString>& OutErrors) const
	{
		return true;
	}
};

USTRUCT(DisplayName = "Advanced: Extra Folder & Regex Filter")
struct WCWCOOKRADAREDITOR_API FWcwRadarSelector_FolderAndName : public FWcwRadarSelectorBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Folder", meta = (ContentDir))
	TArray<FDirectoryPath> IncludeFolders;

	UPROPERTY(EditAnywhere, Category = "Folder", meta = (ContentDir))
	TArray<FDirectoryPath> ExcludeFolders;

	UPROPERTY(EditAnywhere, Category = "Naming")
	EWcwNameMatchMode NameMatchMode = EWcwNameMatchMode::Any;

	UPROPERTY(EditAnywhere, Category = "Naming")
	FString NamePattern;

	virtual bool Matches(const FWcwRadarAssetContext& Context) const override;
	virtual bool ValidateRuleConfig(TArray<FString>& OutErrors) const override;
};

USTRUCT(DisplayName = "Advanced: Texture Minimum Size & Group Filter")
struct WCWCOOKRADAREDITOR_API FWcwRadarSelector_TextureAndPlatform : public FWcwRadarSelectorBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Platform",
		meta = (GetOptions = "WcwCookRadarEditor.WcwCookRadarOptionLibrary.GetTargetPlatformOptions"))
	TArray<FString> TargetPlatforms;

	UPROPERTY(EditAnywhere, Category = "Texture")
	TArray<TEnumAsByte<TextureGroup>> AllowedLODGroups;

	UPROPERTY(EditAnywhere, Category = "Texture")
	TArray<TEnumAsByte<TextureCompressionSettings>> AllowedCompressionSettings;

	UPROPERTY(EditAnywhere, Category = "Texture")
	EWcwResolutionLimit MinSourceDimension = EWcwResolutionLimit::Res_64;

	virtual bool Matches(const FWcwRadarAssetContext& Context) const override;
};

// ============================================================================
// 2. Evaluators (Audit & Advisor Blocks for Texture2D / StaticMesh / SkeletalMesh)
// ============================================================================

USTRUCT()
struct WCWCOOKRADAREDITOR_API FWcwRadarEvaluatorBase
{
	GENERATED_BODY()

	virtual ~FWcwRadarEvaluatorBase() = default;

	UPROPERTY(EditAnywhere, Category = "Common")
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, Category = "Common")
	EWcwRadarSeverity SeverityOverride = EWcwRadarSeverity::UseRuleDefault;

	EWcwRadarSeverity ResolveSeverity(EWcwRadarSeverity RuleDefault) const
	{
		return (SeverityOverride == EWcwRadarSeverity::UseRuleDefault) ? RuleDefault : SeverityOverride;
	}

	virtual EWcwRadarAssetType GetSupportedAssetType() const
	{
		return EWcwRadarAssetType::Texture2D;
	}

	virtual FString GetShortCheckLabel() const
	{
		return TEXT("Check");
	}

	virtual void Evaluate(
		const FWcwRadarAssetContext& Context,
		FName RuleId,
		EWcwRadarSeverity RuleDefaultSeverity,
		TArray<FWcwRadarFinding>& OutFindings) const
	{
	}

	virtual bool ValidateRuleConfig(TArray<FString>& OutErrors) const
	{
		return true;
	}
};

// --- Texture2D Evaluators ---

USTRUCT(DisplayName = "[Tex] Compression Drop (Unintended Uncompressed Fallback)")
struct WCWCOOKRADAREDITOR_API FWcwRadarEval_CompressionDrop : public FWcwRadarEvaluatorBase
{
	GENERATED_BODY()

	virtual EWcwRadarAssetType GetSupportedAssetType() const override { return EWcwRadarAssetType::Texture2D; }
	virtual FString GetShortCheckLabel() const override { return TEXT("CompressionDrop"); }

	virtual void Evaluate(
		const FWcwRadarAssetContext& Context,
		FName RuleId,
		EWcwRadarSeverity RuleDefaultSeverity,
		TArray<FWcwRadarFinding>& OutFindings) const override;
};

USTRUCT(DisplayName = "[Tex] Mip & Downscale Conflict")
struct WCWCOOKRADAREDITOR_API FWcwRadarEval_MipAndDownscale : public FWcwRadarEvaluatorBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Mip Policy")
	EWcwMipRequirement MipRequirement = EWcwMipRequirement::MustBeNoMips;

	UPROPERTY(EditAnywhere, Category = "Downscale Conflict")
	bool bDetectDownscaleIgnoredByMips = true;

	UPROPERTY(EditAnywhere, Category = "NPOT Mip Block")
	bool bDetectMipsBlockedByNPOT = true;

	virtual EWcwRadarAssetType GetSupportedAssetType() const override { return EWcwRadarAssetType::Texture2D; }
	virtual FString GetShortCheckLabel() const override { return TEXT("Mip/Downscale"); }

	virtual void Evaluate(
		const FWcwRadarAssetContext& Context,
		FName RuleId,
		EWcwRadarSeverity RuleDefaultSeverity,
		TArray<FWcwRadarFinding>& OutFindings) const override;
};

USTRUCT(DisplayName = "[Tex] Format Spec, Max Resolution & BC7 Advisor")
struct WCWCOOKRADAREDITOR_API FWcwRadarEval_FormatAndBC7 : public FWcwRadarEvaluatorBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Expected Spec")
	TArray<EWcwCookedFormat> AllowedFormats;

	UPROPERTY(EditAnywhere, Category = "Expected Spec", AdvancedDisplay,
		meta = (GetOptions = "WcwCookRadarEditor.WcwCookRadarOptionLibrary.GetTextureFormatOptions"))
	TArray<FName> AdditionalAllowedFormats;

	/** On ASTC platforms (mobile/portable), treat ASTC_* as valid equivalent block compression when AllowedFormats specifies DXT/BC7. */
	UPROPERTY(EditAnywhere, Category = "Format Policy")
	bool bTreatASTCAsEquivalentCompression = true;

	UPROPERTY(EditAnywhere, Category = "Expected Spec")
	EWcwResolutionLimit MaxCookedDimension = EWcwResolutionLimit::Unlimited;

	UPROPERTY(EditAnywhere, Category = "BC7 Advisor")
	bool bSuggestBC7WhenMultipleOf4Maintained = true;

	UPROPERTY(EditAnywhere, Category = "BC7 Advisor")
	EWcwRadarSeverity BC7SuggestionSeverity = EWcwRadarSeverity::Info;

	UPROPERTY(EditAnywhere, Category = "BC7 Advisor")
	EWcwResolutionLimit MinDimensionForBC7Suggestion = EWcwResolutionLimit::Res_128;

	UPROPERTY(EditAnywhere, Category = "BC7 Advisor")
	bool bAlsoNoteLargeUnalignedUncompressedUI = false;

	UPROPERTY(EditAnywhere, Category = "BC7 Advisor")
	EWcwResolutionLimit LargeUnalignedThreshold = EWcwResolutionLimit::Res_512;

	virtual EWcwRadarAssetType GetSupportedAssetType() const override { return EWcwRadarAssetType::Texture2D; }
	virtual FString GetShortCheckLabel() const override { return TEXT("Format/MaxRes/BC7"); }

	virtual void Evaluate(
		const FWcwRadarAssetContext& Context,
		FName RuleId,
		EWcwRadarSeverity RuleDefaultSeverity,
		TArray<FWcwRadarFinding>& OutFindings) const override;
};

USTRUCT(DisplayName = "[Tex] TextureGroup Policy & Unused Alpha")
struct WCWCOOKRADAREDITOR_API FWcwRadarEval_TextureGroupAndAlpha : public FWcwRadarEvaluatorBase
{
	GENERATED_BODY()

	/** When non-empty, textures outside these TextureGroups are flagged (e.g., /Game/UI must be TEXTUREGROUP_UI). */
	UPROPERTY(EditAnywhere, Category = "TextureGroup Policy")
	TArray<TEnumAsByte<TextureGroup>> ExpectedTextureGroups;

	/** When non-empty, textures assigned to these TextureGroups are flagged (e.g., forbid UI group inside /Game/Characters). */
	UPROPERTY(EditAnywhere, Category = "TextureGroup Policy")
	TArray<TEnumAsByte<TextureGroup>> ForbiddenTextureGroups;

	/** Detects DXT5 (8bpp) textures whose source Alpha is constant (e.g. all-0 black) or 99.9%+ opaque noise. */
	UPROPERTY(EditAnywhere, Category = "Unused Alpha (DXT5 -> DXT1)")
	EWcwAlphaCheckMode AlphaCheckMode = EWcwAlphaCheckMode::DetectConstantOrNearOpaqueDXT5;

	/** Alpha threshold (0-255) considered practically opaque when checking 99.9% near-opaque noise. */
	UPROPERTY(EditAnywhere, Category = "Unused Alpha (DXT5 -> DXT1)",
		meta = (ClampMin = "240", ClampMax = "255", EditCondition = "AlphaCheckMode == EWcwAlphaCheckMode::DetectConstantOrNearOpaqueDXT5", EditConditionHides))
	uint8 NearOpaqueAlphaThreshold = 252;

	/** Flags unambiguous sRGB=true mismatches on TC_Normalmap or TC_Masks textures (suffix-independent, zero false positives). */
	UPROPERTY(EditAnywhere, Category = "sRGB Consistency")
	bool bDetectSRGBMismatch = true;

	virtual EWcwRadarAssetType GetSupportedAssetType() const override { return EWcwRadarAssetType::Texture2D; }
	virtual FString GetShortCheckLabel() const override { return TEXT("Group/UnusedAlpha"); }

	virtual void Evaluate(
		const FWcwRadarAssetContext& Context,
		FName RuleId,
		EWcwRadarSeverity RuleDefaultSeverity,
		TArray<FWcwRadarFinding>& OutFindings) const override;
};

// --- StaticMesh Evaluators ---

USTRUCT(DisplayName = "[StaticMesh] Collision & Nanite Audit")
struct WCWCOOKRADAREDITOR_API FWcwRadarEval_StaticMeshCollisionAndNanite : public FWcwRadarEvaluatorBase
{
	GENERATED_BODY()

	/** Flags CTF_UseComplexAsSimple when collision mesh triangles exceed MaxComplexAsSimpleTriangles (or on Nanite meshes). */
	UPROPERTY(EditAnywhere, Category = "Chaos Collision")
	bool bDetectComplexAsSimpleCollision = true;

	/** Triangle threshold above which CTF_UseComplexAsSimple is flagged (set 0 to forbid UseComplexAsSimple completely). */
	UPROPERTY(EditAnywhere, Category = "Chaos Collision",
		meta = (ClampMin = "0", EditCondition = "bDetectComplexAsSimpleCollision", EditConditionHides))
	int32 MaxComplexAsSimpleTriangles = 2000;

	/** Always flag CTF_UseComplexAsSimple on Nanite meshes regardless of triangle count (major Chaos streaming hitch cause). */
	UPROPERTY(EditAnywhere, Category = "Chaos Collision",
		meta = (EditCondition = "bDetectComplexAsSimpleCollision", EditConditionHides))
	bool bAlwaysFlagComplexAsSimpleOnNanite = true;

	/** Maximum Simple Collision primitives (Box/Sphere/Capsule/Convex) before warning on Chaos body bloat (0 = unlimited). */
	UPROPERTY(EditAnywhere, Category = "Chaos Collision", meta = (ClampMin = "0"))
	int32 MaxSimpleCollisionPrimitives = 16;

	/** Optional folder/category Nanite requirement or prohibition. */
	UPROPERTY(EditAnywhere, Category = "Nanite Policy")
	EWcwNanitePolicyMode NanitePolicy = EWcwNanitePolicyMode::DoNotEnforce;

	/** Minimum triangles before RequireNanite warns (exempts tiny helper planes/boxes from false positives). */
	UPROPERTY(EditAnywhere, Category = "Nanite Policy",
		meta = (ClampMin = "0", EditCondition = "NanitePolicy == EWcwNanitePolicyMode::RequireNanite", EditConditionHides))
	int32 MinTrianglesForNaniteRequirement = 1000;

	/** Warns when a Nanite-enabled mesh assigns Translucent/Additive/Modulate materials unsupported by Nanite rasterization. */
	UPROPERTY(EditAnywhere, Category = "Nanite Policy")
	bool bDetectNaniteIncompatibleMaterials = true;

	/** Optional Info/Warning when a Masked (foliage/leaf) Nanite mesh has PreserveArea disabled (ShapePreservation != PreserveArea / bPreserveArea == false). */
	UPROPERTY(EditAnywhere, Category = "Nanite Policy")
	bool bWarnMaskedNaniteWithoutPreserveArea = false;

	virtual EWcwRadarAssetType GetSupportedAssetType() const override { return EWcwRadarAssetType::StaticMesh; }
	virtual FString GetShortCheckLabel() const override { return TEXT("Collision/Nanite"); }

	virtual void Evaluate(
		const FWcwRadarAssetContext& Context,
		FName RuleId,
		EWcwRadarSeverity RuleDefaultSeverity,
		TArray<FWcwRadarFinding>& OutFindings) const override;
};

USTRUCT(DisplayName = "[StaticMesh] LOD, Poly Budget & Buffers")
struct WCWCOOKRADAREDITOR_API FWcwRadarEval_StaticMeshLodAndBuffers : public FWcwRadarEvaluatorBase
{
	GENERATED_BODY()

	/** Max triangles on the target platform's cooked top LOD (after MinLOD) for Non-Nanite meshes (0 = unlimited). */
	UPROPERTY(EditAnywhere, Category = "Polygon & LOD Budget", meta = (ClampMin = "0"))
	int32 MaxNonNaniteCookedTriangles = 50000;

	/** Minimum cooked LOD levels required for Non-Nanite meshes whose triangle count >= MinTrianglesForLODRequirement (1 = no check). */
	UPROPERTY(EditAnywhere, Category = "Polygon & LOD Budget", meta = (ClampMin = "1", ClampMax = "8"))
	int32 MinCookedLODCountForNonNanite = 2;

	/** Small Non-Nanite props below this triangle count are exempted from the missing-LOD warning. */
	UPROPERTY(EditAnywhere, Category = "Polygon & LOD Budget", meta = (ClampMin = "0"))
	int32 MinTrianglesForLODRequirement = 2500;

	/** Maximum allowed material slots / draw sections (0 = unlimited). */
	UPROPERTY(EditAnywhere, Category = "DrawCalls & Buffers", meta = (ClampMin = "0"))
	int32 MaxMaterialSlots = 8;

	/** Flags unassigned (nullptr) material slots and summarizes duplicate material slots into one Info advisory per mesh. */
	UPROPERTY(EditAnywhere, Category = "DrawCalls & Buffers")
	bool bDetectNullOrDuplicateMaterials = true;

	/** Maximum allowed UV channels on cooked top LOD (0 = unlimited; >4 often indicates unused DCC UV garbage). */
	UPROPERTY(EditAnywhere, Category = "DrawCalls & Buffers", meta = (ClampMin = "0", ClampMax = "8"))
	int32 MaxUVChannels = 4;

	/** Flags bAllowCPUAccess=true which duplicates vertex/index buffers in CPU RAM in cooked builds. */
	UPROPERTY(EditAnywhere, Category = "DrawCalls & Buffers")
	bool bFlagAllowCPUAccess = true;

	UPROPERTY(EditAnywhere, Category = "DrawCalls & Buffers",
		meta = (EditCondition = "bFlagAllowCPUAccess", EditConditionHides))
	EWcwRadarSeverity AllowCPUAccessSeverity = EWcwRadarSeverity::Info;

	virtual EWcwRadarAssetType GetSupportedAssetType() const override { return EWcwRadarAssetType::StaticMesh; }
	virtual FString GetShortCheckLabel() const override { return TEXT("Poly/LOD/UV/CPU"); }

	virtual void Evaluate(
		const FWcwRadarAssetContext& Context,
		FName RuleId,
		EWcwRadarSeverity RuleDefaultSeverity,
		TArray<FWcwRadarFinding>& OutFindings) const override;
};

// --- SkeletalMesh Evaluator ---

USTRUCT(DisplayName = "[SkeletalMesh] LOD, Poly, Slots & Skinning")
struct WCWCOOKRADAREDITOR_API FWcwRadarEval_SkeletalMeshSpec : public FWcwRadarEvaluatorBase
{
	GENERATED_BODY()

	/** Max triangles on the target platform's cooked top LOD (after MinLod; 0 = unlimited). */
	UPROPERTY(EditAnywhere, Category = "Polygon & LOD Budget", meta = (ClampMin = "0"))
	int32 MaxCookedTriangles = 60000;

	/** Minimum cooked LOD count required when triangles >= MinTrianglesForLODRequirement (1 = no check). */
	UPROPERTY(EditAnywhere, Category = "Polygon & LOD Budget", meta = (ClampMin = "1", ClampMax = "8"))
	int32 MinCookedLODCount = 2;

	/** Small attachments/props below this triangle count are exempted from missing-LOD warnings. */
	UPROPERTY(EditAnywhere, Category = "Polygon & LOD Budget", meta = (ClampMin = "0"))
	int32 MinTrianglesForLODRequirement = 3000;

	/** Maximum allowed material slots (directly multiplies character draw calls; 0 = unlimited). */
	UPROPERTY(EditAnywhere, Category = "DrawCalls & Skinning", meta = (ClampMin = "0"))
	int32 MaxMaterialSlots = 8;

	/** Maximum active deforming bones in the cooked top LOD (0 = unlimited). */
	UPROPERTY(EditAnywhere, Category = "DrawCalls & Skinning", meta = (ClampMin = "0"))
	int32 MaxActiveBonesPerLOD = 180;

	/** Flags meshes using >4 bone influences per vertex (ExtraBoneInfluences 8/12-weight skinning buffer cost). */
	UPROPERTY(EditAnywhere, Category = "DrawCalls & Skinning")
	bool bFlagExtraBoneInfluencesOver4 = true;

	UPROPERTY(EditAnywhere, Category = "DrawCalls & Skinning",
		meta = (EditCondition = "bFlagExtraBoneInfluencesOver4", EditConditionHides))
	EWcwRadarSeverity ExtraBoneInfluencesSeverity = EWcwRadarSeverity::Info;

	/** Maximum allowed UV channels (0 = unlimited). */
	UPROPERTY(EditAnywhere, Category = "DrawCalls & Skinning", meta = (ClampMin = "0", ClampMax = "8"))
	int32 MaxUVChannels = 4;

	/** Maximum PhysicsAsset body count before flagging ragdoll/physics bloat (0 = unlimited). */
	UPROPERTY(EditAnywhere, Category = "PhysicsAsset", meta = (ClampMin = "0"))
	int32 MaxPhysicsBodies = 36;

	/** Flags bAllowCPUAccess=true on cooked SkeletalMesh LODs (duplicates vertex/index buffers in CPU RAM). */
	UPROPERTY(EditAnywhere, Category = "DrawCalls & Skinning")
	bool bFlagAllowCPUAccess = true;

	/** Flags bEnablePerPolyCollision=true on SkeletalMesh (high-cost per-triangle physics collision). */
	UPROPERTY(EditAnywhere, Category = "PhysicsAsset")
	bool bFlagPerPolyCollision = true;

	virtual EWcwRadarAssetType GetSupportedAssetType() const override { return EWcwRadarAssetType::SkeletalMesh; }
	virtual FString GetShortCheckLabel() const override { return TEXT("Poly/LOD/Slot/Bone"); }

	virtual void Evaluate(
		const FWcwRadarAssetContext& Context,
		FName RuleId,
		EWcwRadarSeverity RuleDefaultSeverity,
		TArray<FWcwRadarFinding>& OutFindings) const override;
};

USTRUCT(DisplayName = "[Tex] Flat Normal / Constant Color Downsize Advisor")
struct WCWCOOKRADAREDITOR_API FWcwRadarEval_TextureFlatOrConstant : public FWcwRadarEvaluatorBase
{
	GENERATED_BODY()

	/** Minimum source width/height before flagging flat/constant textures (exempts 4x4..32x32 LUTs/swatches). */
	UPROPERTY(EditAnywhere, Category = "Flat / Constant Texture", meta = (ClampMin = "16"))
	int32 MinSourceSizeToFlag = 64;

	/** Flags TC_Normalmap textures whose Mip0 pixels are completely flat (neutral tangent normal). */
	UPROPERTY(EditAnywhere, Category = "Flat / Constant Texture")
	bool bDetectFlatNormalMaps = true;

	/** Flags non-normal textures whose Mip0 pixels are uniform/constant across the entire image. */
	UPROPERTY(EditAnywhere, Category = "Flat / Constant Texture")
	bool bDetectConstantColorTextures = true;

	/** Suggested downsized target resolution when calculating estimated VRAM savings. */
	UPROPERTY(EditAnywhere, Category = "Flat / Constant Texture", meta = (ClampMin = "4"))
	int32 SuggestedTargetSize = 16;

	virtual EWcwRadarAssetType GetSupportedAssetType() const override { return EWcwRadarAssetType::Texture2D; }
	virtual FString GetShortCheckLabel() const override { return TEXT("FlatNormal/Const"); }

	virtual void Evaluate(
		const FWcwRadarAssetContext& Context,
		FName RuleId,
		EWcwRadarSeverity RuleDefaultSeverity,
		TArray<FWcwRadarFinding>& OutFindings) const override;
};

USTRUCT(DisplayName = "[StaticMesh] Lightmap UV & Resolution Audit")
struct WCWCOOKRADAREDITOR_API FWcwRadarEval_StaticMeshLightmap : public FWcwRadarEvaluatorBase
{
	GENERATED_BODY()

	/** Automatically skip Lightmap checks when project r.AllowStaticLighting == 0 (Lumen / dynamic-only projects). */
	UPROPERTY(EditAnywhere, Category = "Lightmap UV")
	bool bSkipWhenStaticLightingDisabled = true;

	/** Warn when LightMapCoordinateIndex is 0 even though the mesh has multiple UV channels (likely tiled UV0). */
	UPROPERTY(EditAnywhere, Category = "Lightmap UV")
	bool bWarnIfUsingUV0WithMultipleUVs = true;

	/** Warn when LightMapResolution is lower than BuildSettings.MinLightmapResolution (padding bleed risk). */
	UPROPERTY(EditAnywhere, Category = "Lightmap UV")
	bool bWarnIfResolutionBelowMinBuildSetting = true;

	/** Maximum LightMapResolution before warning about excessive lightmap atlas bloat (0 = unlimited). */
	UPROPERTY(EditAnywhere, Category = "Lightmap UV", meta = (ClampMin = "0"))
	int32 MaxRecommendedLightmapResolution = 512;

	/** Maximum tolerated UV overlap ratio (0.05 = 5% of sampled triangles overlapping in grid approximation). */
	UPROPERTY(EditAnywhere, Category = "Lightmap UV", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MaxAllowedOverlapRatio = 0.05f;

	/** Maximum tolerated out-of-[0,1] UV bounds ratio (0.01 = 1%). */
	UPROPERTY(EditAnywhere, Category = "Lightmap UV", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MaxAllowedOutOfBoundsRatio = 0.01f;

	virtual EWcwRadarAssetType GetSupportedAssetType() const override { return EWcwRadarAssetType::StaticMesh; }
	virtual FString GetShortCheckLabel() const override { return TEXT("LightmapUV/Res"); }

	virtual void Evaluate(
		const FWcwRadarAssetContext& Context,
		FName RuleId,
		EWcwRadarSeverity RuleDefaultSeverity,
		TArray<FWcwRadarFinding>& OutFindings) const override;
};

USTRUCT(BlueprintType, meta = (DisplayName = "Material: MPC / VertexInterpolator / Texture Samplers"))
struct WCWCOOKRADAREDITOR_API FWcwRadarEval_MaterialSpec : public FWcwRadarEvaluatorBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Material")
	bool bCheckUniqueMPCs = true;

	UPROPERTY(EditAnywhere, Category = "Material", meta = (ClampMin = "1", EditCondition = "bCheckUniqueMPCs"))
	int32 WarningUniqueMPCs = 2;

	UPROPERTY(EditAnywhere, Category = "Material", meta = (ClampMin = "1", EditCondition = "bCheckUniqueMPCs"))
	int32 MaxAllowedUniqueMPCs = 2;

	UPROPERTY(EditAnywhere, Category = "Material")
	bool bCheckVertexInterpolators = true;

	UPROPERTY(EditAnywhere, Category = "Material", meta = (ClampMin = "1", EditCondition = "bCheckVertexInterpolators"))
	int32 WarningVertexInterpolators = 2;

	UPROPERTY(EditAnywhere, Category = "Material", meta = (ClampMin = "1", EditCondition = "bCheckVertexInterpolators"))
	int32 ErrorVertexInterpolators = 6;

	UPROPERTY(EditAnywhere, Category = "Material")
	bool bCheckTextureSamplers = true;

	UPROPERTY(EditAnywhere, Category = "Material", meta = (ClampMin = "1", EditCondition = "bCheckTextureSamplers"))
	int32 WarningDedicatedSamplers = 8;

	UPROPERTY(EditAnywhere, Category = "Material", meta = (ClampMin = "1", EditCondition = "bCheckTextureSamplers"))
	int32 ErrorDedicatedSamplers = 13;

	virtual EWcwRadarAssetType GetSupportedAssetType() const override { return EWcwRadarAssetType::Material; }
	virtual FString GetShortCheckLabel() const override { return TEXT("MPC/VInterp/Samplers"); }

	virtual void Evaluate(
		const FWcwRadarAssetContext& Context,
		FName RuleId,
		EWcwRadarSeverity RuleDefaultSeverity,
		TArray<FWcwRadarFinding>& OutFindings) const override;
};
