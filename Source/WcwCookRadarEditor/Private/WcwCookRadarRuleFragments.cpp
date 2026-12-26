// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#include "WcwCookRadarRuleFragments.h"
#include "Engine/Texture.h"
#include "Internationalization/Regex.h"
#include "WcwCookRadarLocale.h"
#include "WcwTextureSpecResolver.h"

namespace WcwRuleFragmentHelpers
{
	static FString NormalizeContentFolderPrefix(const FString& RawPath)
	{
		FString Trimmed = RawPath;
		Trimmed.TrimStartAndEndInline();
		if (Trimmed.IsEmpty())
		{
			return FString();
		}
		if (!Trimmed.EndsWith(TEXT("/")))
		{
			Trimmed.AppendChar(TEXT('/'));
		}
		return Trimmed;
	}

	static FString BuildIntentSummary(const FWcwResolvedTextureSpec& Spec)
	{
		return FString::Printf(
			TEXT("Source:%dx%d | Group:%s | Comp:%s | AlphaNo:%s | Mip:%s | Downscale:%.2f"),
			Spec.SourceSizeX,
			Spec.SourceSizeY,
			*FWcwTextureSpecResolver::GetTextureGroupDisplayName(Spec.LODGroup),
			*FWcwTextureSpecResolver::GetCompressionSettingsDisplayName(Spec.CompressionSettings),
			Spec.bCompressionNoAlpha ? TEXT("ON") : TEXT("OFF"),
			*FWcwTextureSpecResolver::GetMipGenSettingsDisplayName(Spec.AssetMipGenSettings),
			Spec.ConfiguredDownscale);
	}

	static FString BuildCookedSummary(const FWcwResolvedTextureSpec& Spec)
	{
		return FString::Printf(
			TEXT("Cooked:%dx%d (Mult4:%s) | Format:%s (Ideal:%s) | Mips:%d | AppliedDownscale:%.2f | VRAM:%.2f MB"),
			Spec.CookedSizeX,
			Spec.CookedSizeY,
			Spec.bMaintainsMultipleOf4 ? TEXT("OK") : TEXT("NG"),
			*Spec.ActualCookedFormat.ToString(),
			*Spec.ExpectedIdealFormat.ToString(),
			Spec.CookedMipCount,
			Spec.AppliedDownscale,
			Spec.EstimatedActualBytes / (1024.0 * 1024.0));
	}

	static FString BuildStaticMeshIntentSummary(const FWcwResolvedStaticMeshSpec& Spec)
	{
		return FString::Printf(
			TEXT("LODGroup:%s | Nanite:%s | AuthoredLODs:%d (LOD0:%d tris) | Slots:%d | Collision:%s | CPUAccess:%s"),
			*Spec.LODGroup.ToString(),
			Spec.bNaniteEnabled ? TEXT("ON") : TEXT("OFF"),
			Spec.AuthoredLODCount,
			Spec.AuthoredLOD0Triangles,
			Spec.MaterialSlotCount,
			*Spec.CollisionComplexityLabel,
			Spec.bAllowCPUAccess ? TEXT("ON") : TEXT("OFF"));
	}

	static FString BuildStaticMeshCookedSummary(const FWcwResolvedStaticMeshSpec& Spec)
	{
		return FString::Printf(
			TEXT("MinLOD:%d -> CookedLODs:%d (TopLOD%d:%d tris, %d verts, UV:%d) | CollisionTris:%d | RenderBuf:%.2f MB"),
			Spec.PlatformMinLOD,
			Spec.CookedLODCount,
			Spec.CookedTopLODIndex,
			Spec.CookedTopLODTriangles,
			Spec.CookedTopLODVertices,
			Spec.CookedTopLODUVChannels,
			Spec.CollisionSourceTriangles,
			Spec.EstimatedRenderBufferBytes / (1024.0 * 1024.0));
	}

	static FString BuildSkeletalMeshIntentSummary(const FWcwResolvedSkeletalMeshSpec& Spec)
	{
		return FString::Printf(
			TEXT("LODSettings:%s | AuthoredLODs:%d (LOD0:%d tris) | Slots:%d | RefBones:%d | PhysBodies:%d"),
			*Spec.LODSettingsName.ToString(),
			Spec.AuthoredLODCount,
			Spec.AuthoredLOD0Triangles,
			Spec.MaterialSlotCount,
			Spec.RefSkeletonTotalBones,
			Spec.PhysicsBodyCount);
	}

	static FString BuildSkeletalMeshCookedSummary(const FWcwResolvedSkeletalMeshSpec& Spec)
	{
		return FString::Printf(
			TEXT("MinLOD:%d -> CookedLODs:%d (TopLOD%d:%d tris, ActiveBones:%d, MaxInfluences:%d, UV:%d) | RenderBuf:%.2f MB"),
			Spec.PlatformMinLOD,
			Spec.CookedLODCount,
			Spec.CookedTopLODIndex,
			Spec.CookedTopLODTriangles,
			Spec.CookedTopLODActiveBones,
			Spec.MaxBoneInfluences,
			Spec.CookedTopLODUVChannels,
			Spec.EstimatedRenderBufferBytes / (1024.0 * 1024.0));
	}
}

bool FWcwRadarSelector_FolderAndName::Matches(const FWcwRadarAssetContext& Context) const
{
	const FString PkgPathWithSlash = WcwRuleFragmentHelpers::NormalizeContentFolderPrefix(Context.GetPackagePathString());

	for (const FDirectoryPath& ExDir : ExcludeFolders)
	{
		const FString Prefix = WcwRuleFragmentHelpers::NormalizeContentFolderPrefix(ExDir.Path);
		if (!Prefix.IsEmpty() && PkgPathWithSlash.StartsWith(Prefix, ESearchCase::IgnoreCase))
		{
			return false;
		}
	}

	if (IncludeFolders.Num() > 0)
	{
		bool bMatchedInclude = false;
		int32 ValidIncludeCount = 0;
		for (const FDirectoryPath& IncDir : IncludeFolders)
		{
			const FString Prefix = WcwRuleFragmentHelpers::NormalizeContentFolderPrefix(IncDir.Path);
			if (!Prefix.IsEmpty())
			{
				++ValidIncludeCount;
				if (PkgPathWithSlash.StartsWith(Prefix, ESearchCase::IgnoreCase))
				{
					bMatchedInclude = true;
					break;
				}
			}
		}
		if (ValidIncludeCount > 0 && !bMatchedInclude)
		{
			return false;
		}
	}

	if (NameMatchMode != EWcwNameMatchMode::Any && !NamePattern.IsEmpty())
	{
		const FString AssetName = Context.GetAssetNameString();
		switch (NameMatchMode)
		{
		case EWcwNameMatchMode::StartsWith:
			if (!AssetName.StartsWith(NamePattern, ESearchCase::IgnoreCase)) return false;
			break;
		case EWcwNameMatchMode::EndsWith:
			if (!AssetName.EndsWith(NamePattern, ESearchCase::IgnoreCase)) return false;
			break;
		case EWcwNameMatchMode::Contains:
			if (!AssetName.Contains(NamePattern, ESearchCase::IgnoreCase)) return false;
			break;
		case EWcwNameMatchMode::Regex:
		{
			FRegexPattern Pattern(NamePattern);
			FRegexMatcher Matcher(Pattern, AssetName);
			if (!Matcher.FindNext())
			{
				return false;
			}
			break;
		}
		default:
			break;
		}
	}

	return true;
}

bool FWcwRadarSelector_FolderAndName::ValidateRuleConfig(TArray<FString>& OutErrors) const
{
	bool bValid = true;
	for (const FDirectoryPath& Dir : IncludeFolders)
	{
		if (!Dir.Path.IsEmpty() && !Dir.Path.StartsWith(TEXT("/")))
		{
			OutErrors.Add(FString::Printf(TEXT("IncludeFolder '%s' should start with '/Game/...'"), *Dir.Path));
			bValid = false;
		}
	}
	return bValid;
}

bool FWcwRadarSelector_TextureAndPlatform::Matches(const FWcwRadarAssetContext& Context) const
{
	if (!Context.TextureSpec.IsValid())
	{
		return false;
	}

	if (TargetPlatforms.Num() > 0)
	{
		bool bPlatformMatch = false;
		for (const FString& Candidate : TargetPlatforms)
		{
			if (Candidate.Equals(Context.PlatformName, ESearchCase::IgnoreCase))
			{
				bPlatformMatch = true;
				break;
			}
		}
		if (!bPlatformMatch)
		{
			return false;
		}
	}

	const FWcwResolvedTextureSpec& Spec = *Context.TextureSpec;

	if (AllowedLODGroups.Num() > 0 && !AllowedLODGroups.Contains(Spec.LODGroup))
	{
		return false;
	}

	if (AllowedCompressionSettings.Num() > 0 && !AllowedCompressionSettings.Contains(Spec.CompressionSettings))
	{
		return false;
	}

	const int32 MinDim = WcwCookRadarUtils::ResolutionLimitToInt(MinSourceDimension);
	if (MinDim > 0 && FMath::Max(Spec.SourceSizeX, Spec.SourceSizeY) < MinDim)
	{
		return false;
	}

	return true;
}

// ============================================================================
// Texture2D Evaluators
// ============================================================================

void FWcwRadarEval_CompressionDrop::Evaluate(
	const FWcwRadarAssetContext& Context,
	FName RuleId,
	EWcwRadarSeverity RuleDefaultSeverity,
	TArray<FWcwRadarFinding>& OutFindings) const
{
	if (!bEnabled || !Context.TextureSpec.IsValid())
	{
		return;
	}

	const FWcwResolvedTextureSpec& Spec = *Context.TextureSpec;
	if (!Spec.bIntendsBlock4x4Compression || !Spec.bCompressionDropped)
	{
		return;
	}

	FWcwRadarFinding Finding;
	Finding.RuleId = RuleId;
	Finding.EvaluatorTag = TEXT("CompressionDrop");
	Finding.Severity = ResolveSeverity(RuleDefaultSeverity);
	Finding.AssetTypeLabel = TEXT("Texture2D");
	Finding.AssetPath = Context.GetObjectPathString();
	Finding.AssetName = Context.GetAssetNameString();
	Finding.PlatformName = Context.PlatformName;
	Finding.TextureGroupName = FWcwTextureSpecResolver::GetTextureGroupDisplayName(Spec.LODGroup);
	Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
	Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
	Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
	Finding.EstimatedSavedBytes = FMath::Max<int64>(0, Spec.EstimatedActualBytes - Spec.EstimatedBlockCompressedBytes);

	if (Spec.CompressionDropReason == EWcwCompressionDropReason::DownscaleBrokeMultipleOf4)
	{
		FWcwCookRadarLocale::SetFindingText(
				Finding,
				FString::Printf(TEXT("Downscale(%.2f)適用後の解像度(%dx%d)が4の倍数から外れ、%s 圧縮が剥がれて %s にフォールバックしています"), Spec.AppliedDownscale, Spec.CookedSizeX, Spec.CookedSizeY, *Spec.ExpectedIdealFormat.ToString(), *Spec.ActualCookedFormat.ToString()),
				FString::Printf(TEXT("After Downscale(%.2f), resolution (%dx%d) is not a multiple of 4, dropping %s compression to %s."), Spec.AppliedDownscale, Spec.CookedSizeX, Spec.CookedSizeY, *Spec.ExpectedIdealFormat.ToString(), *Spec.ActualCookedFormat.ToString()),
				FString::Printf(TEXT("Downscale(%.2f)除算後も縦横が4の倍数になる解像度にするか、個別Downscale倍率を調整してください"), Spec.AppliedDownscale),
				FString::Printf(TEXT("Adjust source dimensions or per-asset Downscale(%.2f) so cooked width & height remain multiples of 4."), Spec.AppliedDownscale));
	}
	else if (Spec.CompressionDropReason == EWcwCompressionDropReason::SourceNotMultipleOf4)
	{
		const bool bClampedDiffersFromBase = (Spec.PaddedBaseSizeX != Spec.CookedSizeX) || (Spec.PaddedBaseSizeY != Spec.CookedSizeY);
		if (bClampedDiffersFromBase)
		{
			FWcwCookRadarLocale::SetFindingText(
				Finding,
				FString::Printf(TEXT("ブロック圧縮設定(%s -> %s想定)ですが、縮小前の元解像度(%dx%d)が4の倍数でないため Cook後(%dx%d)でも非圧縮 %s に変化しています"), *FWcwTextureSpecResolver::GetCompressionSettingsDisplayName(Spec.CompressionSettings), *Spec.ExpectedIdealFormat.ToString(), Spec.PaddedBaseSizeX, Spec.PaddedBaseSizeY, Spec.CookedSizeX, Spec.CookedSizeY, *Spec.ActualCookedFormat.ToString()),
				FString::Printf(TEXT("Block compression (%s -> %s) fell back to uncompressed %s because base resolution (%dx%d) before clamp is not a multiple of 4 (cooked: %dx%d)."), *FWcwTextureSpecResolver::GetCompressionSettingsDisplayName(Spec.CompressionSettings), *Spec.ExpectedIdealFormat.ToString(), *Spec.ActualCookedFormat.ToString(), Spec.PaddedBaseSizeX, Spec.PaddedBaseSizeY, Spec.CookedSizeX, Spec.CookedSizeY),
				TEXT("元画像を4の倍数へリサイズ・パディングするか、意図的な等倍非圧縮UIなら UserInterface2D (TC_EditorIcon) を明示設定してください"),
				TEXT("Resize/pad source texture to a multiple of 4, or explicitly set UserInterface2D if uncompressed UI is intentional."));
		}
		else
		{
			FWcwCookRadarLocale::SetFindingText(
				Finding,
				FString::Printf(TEXT("ブロック圧縮設定(%s -> %s想定)ですが、解像度(%dx%d)が4の倍数でないため非圧縮 %s に変化しています"), *FWcwTextureSpecResolver::GetCompressionSettingsDisplayName(Spec.CompressionSettings), *Spec.ExpectedIdealFormat.ToString(), Spec.CookedSizeX, Spec.CookedSizeY, *Spec.ActualCookedFormat.ToString()),
				FString::Printf(TEXT("Block compression (%s -> %s) fell back to uncompressed %s because resolution (%dx%d) is not a multiple of 4."), *FWcwTextureSpecResolver::GetCompressionSettingsDisplayName(Spec.CompressionSettings), *Spec.ExpectedIdealFormat.ToString(), *Spec.ActualCookedFormat.ToString(), Spec.CookedSizeX, Spec.CookedSizeY),
				TEXT("元画像を4の倍数へリサイズ・パディングするか、意図的な等倍非圧縮UIなら UserInterface2D (TC_EditorIcon) を明示設定してください"),
				TEXT("Resize/pad source texture to a multiple of 4, or explicitly set UserInterface2D if uncompressed UI is intentional."));
		}
	}
	else
	{
		FWcwCookRadarLocale::SetFindingText(
				Finding,
				FString::Printf(TEXT("圧縮設定(%s)がCook解決時に非圧縮 %s へフォールバックしています"), *Spec.ExpectedIdealFormat.ToString(), *Spec.ActualCookedFormat.ToString()),
				FString::Printf(TEXT("Compression (%s) fell back to uncompressed %s during target platform resolution."), *Spec.ExpectedIdealFormat.ToString(), *Spec.ActualCookedFormat.ToString()),
				TEXT("TargetPlatform側のテクスチャフォーマット設定とソース解像度を確認してください"),
				TEXT("Check TargetPlatform texture format settings and source dimensions."));
	}

	OutFindings.Add(MoveTemp(Finding));
}

void FWcwRadarEval_MipAndDownscale::Evaluate(
	const FWcwRadarAssetContext& Context,
	FName RuleId,
	EWcwRadarSeverity RuleDefaultSeverity,
	TArray<FWcwRadarFinding>& OutFindings) const
{
	if (!bEnabled || !Context.TextureSpec.IsValid())
	{
		return;
	}

	const FWcwResolvedTextureSpec& Spec = *Context.TextureSpec;
	const EWcwRadarSeverity EffectiveSeverity = ResolveSeverity(RuleDefaultSeverity);

	if (MipRequirement == EWcwMipRequirement::MustBeNoMips && Spec.CookedMipCount > 1)
	{
		const int64 NoMipBytes = FWcwTextureSpecResolver::EstimateTextureBytes(
			Spec.CookedSizeX, Spec.CookedSizeY, /*MipCount=*/1, Spec.ActualCookedFormat);

		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("UnwantedMips");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("Texture2D");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = FWcwTextureSpecResolver::GetTextureGroupDisplayName(Spec.LODGroup);
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
		Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
		Finding.EstimatedSavedBytes = FMath::Max<int64>(0, Spec.EstimatedActualBytes - NoMipBytes);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("Mip禁止ルール対象ですが、Cook後に %d 枚のMipが生成されています (約33%%のVRAM増)"), Spec.CookedMipCount),
			FString::Printf(TEXT("No-Mip rule violation: %d Mips generated after cook (~33%% extra VRAM)."), Spec.CookedMipCount),
			TEXT("適切な TextureGroup (UI等) に変更するか、MipGenSettings を NoMipmaps に設定してください"),
			TEXT("Assign an appropriate TextureGroup (e.g., UI) or set MipGenSettings to NoMipmaps."));
		OutFindings.Add(MoveTemp(Finding));
	}
	else if (MipRequirement == EWcwMipRequirement::MustHaveMips && Spec.CookedMipCount <= 1 && FMath::Max(Spec.CookedSizeX, Spec.CookedSizeY) >= 8)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("MissingMips");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("Texture2D");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = FWcwTextureSpecResolver::GetTextureGroupDisplayName(Spec.LODGroup);
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
		Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
		Finding.EstimatedSavedBytes = 0;

		if (Spec.bForcedNoMipsDueToNPOT)
		{
			FWcwCookRadarLocale::SetFindingText(
				Finding,
				FString::Printf(TEXT("Mip必須ですが、解像度(%dx%d)が2のべき乗でないためUE仕様によりMip生成が無効化(1枚固定・非Streaming化)されています"), Spec.PaddedBaseSizeX, Spec.PaddedBaseSizeY),
				FString::Printf(TEXT("Mips required, but non-power-of-two resolution (%dx%d) forced 1 Mip (disables Texture Streaming)."), Spec.PaddedBaseSizeX, Spec.PaddedBaseSizeY),
				TEXT("ソース解像度を2のべき乗にするか、PowerOfTwoMode (PadToPowerOfTwo) を設定してください"),
				TEXT("Resize source to power-of-two dimensions or enable PowerOfTwoMode (PadToPowerOfTwo)."));
		}
		else
		{
			FWcwCookRadarLocale::SetFindingText(
				Finding,
				TEXT("Mip必須ルール対象ですが、Cook後のMip数が 1枚 (NoMipmaps) になっておりTexture Streamingが効きません"),
				TEXT("Mips required, but cooked Mip count is 1 (NoMipmaps), disabling Texture Streaming."),
				TEXT("MipGenSettings を FromTextureGroup (または SimpleAverage) に戻してください"),
				TEXT("Set MipGenSettings back to FromTextureGroup (or SimpleAverage)."));
		}
		OutFindings.Add(MoveTemp(Finding));
	}
	else if (bDetectMipsBlockedByNPOT && Spec.bForcedNoMipsDueToNPOT && MipRequirement == EWcwMipRequirement::DoNotCheck)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("NPOTBlockedMips");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("Texture2D");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = FWcwTextureSpecResolver::GetTextureGroupDisplayName(Spec.LODGroup);
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
		Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("Mip生成設定(%s)ですが、非2のべき乗(%dx%d)のためMipが生成されず1枚固定になっています"), *FWcwTextureSpecResolver::GetMipGenSettingsDisplayName(Spec.EffectiveMipGenSettings), Spec.PaddedBaseSizeX, Spec.PaddedBaseSizeY),
			FString::Printf(TEXT("MipGen is (%s), but non-power-of-two size (%dx%d) suppressed Mip generation (1 Mip)."), *FWcwTextureSpecResolver::GetMipGenSettingsDisplayName(Spec.EffectiveMipGenSettings), Spec.PaddedBaseSizeX, Spec.PaddedBaseSizeY),
			TEXT("Mip不要なら NoMipmaps を明示し、Mipが必要なら2のべき乗サイズまたは PadToPowerOfTwo にしてください"),
			TEXT("Explicitly set NoMipmaps if Mips are unneeded, or use power-of-two / PadToPowerOfTwo."));
		OutFindings.Add(MoveTemp(Finding));
	}
	else if (bDetectMipsBlockedByNPOT && MipRequirement != EWcwMipRequirement::MustBeNoMips && Spec.LODGroup != TEXTUREGROUP_UI && Spec.bForcedNoMipsDueToNPOT && FMath::Max(Spec.CookedSizeX, Spec.CookedSizeY) >= 8)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("NPOTNoMipCheck");
		Finding.Severity = EWcwRadarSeverity::Info;
		Finding.AssetTypeLabel = TEXT("Texture2D");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = FWcwTextureSpecResolver::GetTextureGroupDisplayName(Spec.LODGroup);
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
		Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("[Check] 非UIテクスチャが非2のべき乗 (%dx%d) のため Mipmap / Texture Streaming が無効化されています"), Spec.PaddedBaseSizeX, Spec.PaddedBaseSizeY),
			FString::Printf(TEXT("[Check] Non-UI texture has non-power-of-two size (%dx%d), disabling Mipmaps & Texture Streaming."), Spec.PaddedBaseSizeX, Spec.PaddedBaseSizeY),
			TEXT("意図的にMip不要(連番・トリム等)なら問題ありませんが、通常3D用途なら2のべき乗サイズ化または PowerOfTwoMode の設定を検討してください"),
			TEXT("OK if intentionally unmipped (flipbook/trim); otherwise resize to power-of-two or set PowerOfTwoMode."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (bDetectDownscaleIgnoredByMips && Spec.bDownscaleIgnoredDueToMips)
	{
		const int32 IntendedX = FMath::Max(1, FMath::FloorToInt((double)Spec.PaddedBaseSizeX / (double)Spec.ConfiguredDownscale + 1e-4));
		const int32 IntendedY = FMath::Max(1, FMath::FloorToInt((double)Spec.PaddedBaseSizeY / (double)Spec.ConfiguredDownscale + 1e-4));
		const int64 IntendedBytes = FWcwTextureSpecResolver::EstimateTextureBytes(IntendedX, IntendedY, 1, Spec.ActualCookedFormat);

		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("DownscaleIgnored");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("Texture2D");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = FWcwTextureSpecResolver::GetTextureGroupDisplayName(Spec.LODGroup);
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
		Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
		Finding.EstimatedSavedBytes = FMath::Max<int64>(0, Spec.EstimatedActualBytes - IntendedBytes);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("Downscale(%.2f)が設定されていますが、Mip生成が有効(%d Mips)なためDownscaleが無視されています"), Spec.ConfiguredDownscale, Spec.CookedMipCount),
			FString::Printf(TEXT("Downscale(%.2f) is configured, but silently ignored because Mips are enabled (%d Mips)."), Spec.ConfiguredDownscale, Spec.CookedMipCount),
			TEXT("Downscaleは NoMipmaps 専用です。縮小したい場合は NoMipmaps にするか、Mip付きのまま縮小するなら LODBias / MaxLODSize を使ってください"),
			TEXT("Downscale only applies to NoMipmaps textures. Use NoMipmaps, or use LODBias / MaxLODSize for mipped textures."));
		OutFindings.Add(MoveTemp(Finding));
	}
}

void FWcwRadarEval_FormatAndBC7::Evaluate(
	const FWcwRadarAssetContext& Context,
	FName RuleId,
	EWcwRadarSeverity RuleDefaultSeverity,
	TArray<FWcwRadarFinding>& OutFindings) const
{
	if (!bEnabled || !Context.TextureSpec.IsValid())
	{
		return;
	}

	const FWcwResolvedTextureSpec& Spec = *Context.TextureSpec;
	const EWcwRadarSeverity EffectiveSeverity = ResolveSeverity(RuleDefaultSeverity);

	TArray<FName> CombinedAllowedFormats;
	for (EWcwCookedFormat EnumFmt : AllowedFormats)
	{
		const FName Mapped = WcwCookRadarUtils::CookedFormatEnumToName(EnumFmt);
		if (!Mapped.IsNone())
		{
			CombinedAllowedFormats.AddUnique(Mapped);
		}
	}
	for (const FName& ExtraFmt : AdditionalAllowedFormats)
	{
		if (!ExtraFmt.IsNone())
		{
			CombinedAllowedFormats.AddUnique(ExtraFmt);
		}
	}

	if (CombinedAllowedFormats.Num() > 0 && !Spec.bCompressionDropped)
	{
		bool bFormatAllowed = false;
		const FName NormActualFormat = FWcwTextureSpecResolver::NormalizeTextureFormatName(Spec.ActualCookedFormat);
		for (const FName& AllowedFmt : CombinedAllowedFormats)
		{
			const FName NormAllowed = FWcwTextureSpecResolver::NormalizeTextureFormatName(AllowedFmt);
			if (AllowedFmt.IsEqual(Spec.ActualCookedFormat, ENameCase::IgnoreCase) || NormAllowed.IsEqual(NormActualFormat, ENameCase::IgnoreCase))
			{
				bFormatAllowed = true;
				break;
			}
			if (bTreatASTCAsEquivalentCompression &&
				Spec.bPlatformUsesASTCForDefault &&
				FWcwTextureSpecResolver::IsASTCFormat(Spec.ActualCookedFormat) &&
				FWcwTextureSpecResolver::IsBlock4x4BCFormat(AllowedFmt))
			{
				bFormatAllowed = true;
				break;
			}
		}

		if (!bFormatAllowed)
		{
			TArray<FString> AllowedStrs;
			for (const FName& F : CombinedAllowedFormats)
			{
				AllowedStrs.Add(F.ToString());
			}

			FWcwRadarFinding Finding;
			Finding.RuleId = RuleId;
			Finding.EvaluatorTag = TEXT("FormatDrift");
			Finding.Severity = EffectiveSeverity;
			Finding.AssetTypeLabel = TEXT("Texture2D");
			Finding.AssetPath = Context.GetObjectPathString();
			Finding.AssetName = Context.GetAssetNameString();
			Finding.PlatformName = Context.PlatformName;
			Finding.TextureGroupName = FWcwTextureSpecResolver::GetTextureGroupDisplayName(Spec.LODGroup);
			Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
			Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
			Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
			Finding.EstimatedSavedBytes = FMath::Max<int64>(0, Spec.EstimatedActualBytes - Spec.EstimatedBlockCompressedBytes);
			FWcwCookRadarLocale::SetFindingText(
				Finding,
				FString::Printf(TEXT("Cook後フォーマット(%s)が想定フォーマット [%s] から外れています"), *Spec.ActualCookedFormat.ToString(), *FString::Join(AllowedStrs, TEXT(", "))),
				FString::Printf(TEXT("Cooked format (%s) does not match expected format(s) [%s]."), *Spec.ActualCookedFormat.ToString(), *FString::Join(AllowedStrs, TEXT(", "))),
				TEXT("CompressionSettings または CompressionNoAlpha・プラットフォーム別フォーマット設定を確認してください"),
				TEXT("Verify CompressionSettings, CompressionNoAlpha, and per-platform texture format overrides."));
			OutFindings.Add(MoveTemp(Finding));
		}
	}

	const int32 MaxAllowedDim = WcwCookRadarUtils::ResolutionLimitToInt(MaxCookedDimension);
	if (MaxAllowedDim > 0 && FMath::Max(Spec.CookedSizeX, Spec.CookedSizeY) > MaxAllowedDim)
	{
		const float Scale = (float)MaxAllowedDim / (float)FMath::Max(Spec.CookedSizeX, Spec.CookedSizeY);
		const int32 ClampedX = FMath::Max(1, FMath::FloorToInt(Spec.CookedSizeX * Scale));
		const int32 ClampedY = FMath::Max(1, FMath::FloorToInt(Spec.CookedSizeY * Scale));
		const int32 ClampedMips = (Spec.CookedMipCount > 1)
			? ((int32)FMath::FloorLog2((uint32)FMath::Max(ClampedX, ClampedY)) + 1)
			: 1;
		const int64 TargetBytes = FWcwTextureSpecResolver::EstimateTextureBytes(ClampedX, ClampedY, ClampedMips, Spec.ActualCookedFormat);

		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("OverMaxResolution");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("Texture2D");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = FWcwTextureSpecResolver::GetTextureGroupDisplayName(Spec.LODGroup);
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
		Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
		Finding.EstimatedSavedBytes = FMath::Max<int64>(0, Spec.EstimatedActualBytes - TargetBytes);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("Cook後解像度(%dx%d)が上限(%d px)を超過しています"), Spec.CookedSizeX, Spec.CookedSizeY, MaxAllowedDim),
			FString::Printf(TEXT("Cooked resolution (%dx%d) exceeds max limit (%d px)."), Spec.CookedSizeX, Spec.CookedSizeY, MaxAllowedDim),
			FString::Printf(TEXT("MaxTextureSize または DeviceProfile の MaxLODSize / LODBias で %d px 以下に制限してください"), MaxAllowedDim),
			FString::Printf(TEXT("Cap resolution to <= %d px via MaxTextureSize or DeviceProfile MaxLODSize / LODBias."), MaxAllowedDim));
		OutFindings.Add(MoveTemp(Finding));
	}

	const bool bIsUncompressedUI =
		(Spec.CompressionSettings == TC_EditorIcon) &&
		FWcwTextureSpecResolver::IsUncompressedFormat(Spec.ActualCookedFormat);

	if (bIsUncompressedUI)
	{
		const int32 MaxCookedDim = FMath::Max(Spec.CookedSizeX, Spec.CookedSizeY);
		const int32 SuggestMinDim = FMath::Max(16, WcwCookRadarUtils::ResolutionLimitToInt(MinDimensionForBC7Suggestion));

		if (bSuggestBC7WhenMultipleOf4Maintained && (Spec.bMaintainsMultipleOf4 || Spec.bPlatformUsesASTCForDefault) && MaxCookedDim >= SuggestMinDim)
		{
			const FName SuggestedFmt = Spec.bPlatformUsesASTCForDefault ? FName(TEXT("ASTC_4x4")) : FName(TEXT("BC7"));
			const int64 CompressedBytes = FWcwTextureSpecResolver::EstimateTextureBytes(
				Spec.CookedSizeX, Spec.CookedSizeY, Spec.CookedMipCount, SuggestedFmt);
			const int64 SavedBytes = FMath::Max<int64>(0, Spec.EstimatedActualBytes - CompressedBytes);

			if (SavedBytes > 0)
			{
				FWcwRadarFinding Finding;
				Finding.RuleId = RuleId;
				Finding.EvaluatorTag = TEXT("BC7Advisor");
				Finding.Severity = (BC7SuggestionSeverity == EWcwRadarSeverity::UseRuleDefault)
					? EWcwRadarSeverity::Info
					: BC7SuggestionSeverity;
				Finding.AssetTypeLabel = TEXT("Texture2D");
				Finding.AssetPath = Context.GetObjectPathString();
				Finding.AssetName = Context.GetAssetNameString();
				Finding.PlatformName = Context.PlatformName;
				Finding.TextureGroupName = FWcwTextureSpecResolver::GetTextureGroupDisplayName(Spec.LODGroup);
				Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
				Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
				Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
				Finding.EstimatedSavedBytes = SavedBytes;
				FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("非圧縮 %s (%dx%d, 4の倍数維持済み) です。%s へ変更するだけでリサイズ無しで約 %.2f MB (75%%) 削減可能です"), *Spec.ActualCookedFormat.ToString(), Spec.CookedSizeX, Spec.CookedSizeY, *SuggestedFmt.ToString(), SavedBytes / (1024.0 * 1024.0)),
			FString::Printf(TEXT("Uncompressed %s (%dx%d, mult-of-4). Switching to %s saves ~%.2f MB (75%%) with no resize."), *Spec.ActualCookedFormat.ToString(), Spec.CookedSizeX, Spec.CookedSizeY, *SuggestedFmt.ToString(), SavedBytes / (1024.0 * 1024.0)),
			Spec.bPlatformUsesASTCForDefault ? TEXT("グラデーション破綻がなければ CompressionSettings を Default / BC7 (ASTC変換) に変更することを検討してください") : TEXT("高画質アルファ維持のまま圧縮できる BC7 (TC_BC7) への変更を検討してください"),
			Spec.bPlatformUsesASTCForDefault ? TEXT("Consider switching CompressionSettings to Default / BC7 (ASTC) if no banding occurs.") : TEXT("Consider switching CompressionSettings to BC7 (TC_BC7) to compress with high alpha fidelity."));
				OutFindings.Add(MoveTemp(Finding));
			}
		}
		else if (bAlsoNoteLargeUnalignedUncompressedUI && !Spec.bMaintainsMultipleOf4 && !Spec.bPlatformUsesASTCForDefault)
		{
			const int32 LargeMin = FMath::Max(64, WcwCookRadarUtils::ResolutionLimitToInt(LargeUnalignedThreshold));
			if (MaxCookedDim >= LargeMin)
			{
				const int64 HypotheticalBC7Bytes = FWcwTextureSpecResolver::EstimateTextureBytes(
					(Spec.CookedSizeX + 3) & ~3,
					(Spec.CookedSizeY + 3) & ~3,
					Spec.CookedMipCount,
					FName(TEXT("BC7")));

				FWcwRadarFinding Finding;
				Finding.RuleId = RuleId;
				Finding.EvaluatorTag = TEXT("LargeUnalignedUI");
				Finding.Severity = EWcwRadarSeverity::Info;
				Finding.AssetTypeLabel = TEXT("Texture2D");
				Finding.AssetPath = Context.GetObjectPathString();
				Finding.AssetName = Context.GetAssetNameString();
				Finding.PlatformName = Context.PlatformName;
				Finding.TextureGroupName = FWcwTextureSpecResolver::GetTextureGroupDisplayName(Spec.LODGroup);
				Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
				Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
				Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
				Finding.EstimatedSavedBytes = FMath::Max<int64>(0, Spec.EstimatedActualBytes - HypotheticalBC7Bytes);
				FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("大型の非圧縮UI (%dx%d, 非4倍数) です。意図的な等倍素材でなければ4の倍数パディング+BC7化で %.2f MB 削減余地があります"), Spec.CookedSizeX, Spec.CookedSizeY, Finding.EstimatedSavedBytes / (1024.0 * 1024.0)),
			FString::Printf(TEXT("Large uncompressed non-mult-of-4 UI (%dx%d). Padding to mult-of-4 + BC7 could save ~%.2f MB."), Spec.CookedSizeX, Spec.CookedSizeY, Finding.EstimatedSavedBytes / (1024.0 * 1024.0)),
			TEXT("9スライス等の意図的サイズなら維持、背景一枚絵なら4の倍数サイズ+BC7化を検討してください"),
			TEXT("Keep if 9-slice/pixel-exact; for full-screen backgrounds, pad to multiple-of-4 and use BC7."));
				OutFindings.Add(MoveTemp(Finding));
			}
		}
	}
}

void FWcwRadarEval_TextureGroupAndAlpha::Evaluate(
	const FWcwRadarAssetContext& Context,
	FName RuleId,
	EWcwRadarSeverity RuleDefaultSeverity,
	TArray<FWcwRadarFinding>& OutFindings) const
{
	if (!bEnabled || !Context.TextureSpec.IsValid())
	{
		return;
	}

	const FWcwResolvedTextureSpec& Spec = *Context.TextureSpec;
	const EWcwRadarSeverity EffectiveSeverity = ResolveSeverity(RuleDefaultSeverity);
	const FString CurrentGroupName = FWcwTextureSpecResolver::GetTextureGroupDisplayName(Spec.LODGroup);

	if (bDetectSRGBMismatch && Spec.bSRGB && (Spec.CompressionSettings == TC_Normalmap || Spec.CompressionSettings == TC_Masks))
	{
		const TCHAR* CompName = (Spec.CompressionSettings == TC_Normalmap) ? TEXT("TC_Normalmap") : TEXT("TC_Masks");
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("SRGBCompressionMismatch");
		Finding.Severity = EWcwRadarSeverity::Warning;
		Finding.AssetTypeLabel = TEXT("Texture2D");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = CurrentGroupName;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
		Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("CompressionSettings が %s ですが sRGB が ON になっています (ガンマ補正で法線/マスク値が破綻します)"), CompName),
			FString::Printf(TEXT("CompressionSettings is %s while sRGB is enabled (gamma curve corrupts normal/mask values)."), CompName),
			TEXT("Texture エディタで sRGB のチェックを外してください"),
			TEXT("Uncheck sRGB in the Texture Editor."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (ExpectedTextureGroups.Num() > 0 && !ExpectedTextureGroups.Contains(Spec.LODGroup))
	{
		TArray<FString> ExpectedNames;
		for (TEnumAsByte<TextureGroup> G : ExpectedTextureGroups)
		{
			ExpectedNames.Add(FWcwTextureSpecResolver::GetTextureGroupDisplayName(G));
		}

		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("TextureGroupMismatch");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("Texture2D");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = CurrentGroupName;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
		Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
		FWcwCookRadarLocale::SetFindingText(
				Finding,
				FString::Printf(TEXT("TextureGroup が '%s' のままになっています (期待グループ: [%s])"), *CurrentGroupName, *FString::Join(ExpectedNames, TEXT(", "))),
				FString::Printf(TEXT("TextureGroup is '%s', expected [%s]."), *CurrentGroupName, *FString::Join(ExpectedNames, TEXT(", "))),
				FString::Printf(TEXT("フォルダ・用途に合わせて TextureGroup を [%s] に設定してください"), *FString::Join(ExpectedNames, TEXT(" / "))),
				FString::Printf(TEXT("Assign TextureGroup [%s] to match folder/asset policy."), *FString::Join(ExpectedNames, TEXT(" / "))));
		OutFindings.Add(MoveTemp(Finding));
	}
	else if (ForbiddenTextureGroups.Num() > 0 && ForbiddenTextureGroups.Contains(Spec.LODGroup))
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("ForbiddenTextureGroup");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("Texture2D");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = CurrentGroupName;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
		Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("このルール対象で禁止されている TextureGroup '%s' が設定されています"), *CurrentGroupName),
			FString::Printf(TEXT("Forbidden TextureGroup '%s' is assigned for this rule scope."), *CurrentGroupName),
			TEXT("用途に合った適切な TextureGroup (Character / World / UI 等) に変更してください"),
			TEXT("Change to an allowed TextureGroup (Character / World / UI, etc.)."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (AlphaCheckMode != EWcwAlphaCheckMode::DoNotCheck &&
		FWcwTextureSpecResolver::NormalizeTextureFormatName(Spec.ActualCookedFormat).IsEqual(TEXT("DXT5"), ENameCase::IgnoreCase) &&
		!Spec.bCompressionNoAlpha)
	{
		const int64 Dxt1Bytes = FWcwTextureSpecResolver::EstimateTextureBytes(
			Spec.CookedSizeX, Spec.CookedSizeY, Spec.CookedMipCount, FName(TEXT("DXT1")));
		const int64 SavedBytes = FMath::Max<int64>(0, Spec.EstimatedActualBytes - Dxt1Bytes);

		if (AlphaCheckMode == EWcwAlphaCheckMode::DisallowAnyAlphaDXT5)
		{
			FWcwRadarFinding Finding;
			Finding.RuleId = RuleId;
			Finding.EvaluatorTag = TEXT("AlphaDisallowedDXT5");
			Finding.Severity = EffectiveSeverity;
			Finding.AssetTypeLabel = TEXT("Texture2D");
			Finding.AssetPath = Context.GetObjectPathString();
			Finding.AssetName = Context.GetAssetNameString();
			Finding.PlatformName = Context.PlatformName;
			Finding.TextureGroupName = CurrentGroupName;
			Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
			Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
			Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
			Finding.EstimatedSavedBytes = SavedBytes;
			FWcwCookRadarLocale::SetFindingText(
				Finding,
				FString::Printf(TEXT("Alpha禁止対象ですが DXT5 (8bpp) でクックされ VRAM が倍増しています (DXT1化で %.2f MB 削減)"), Finding.EstimatedSavedBytes / (1024.0 * 1024.0)),
				FString::Printf(TEXT("Alpha disallowed here, yet cooked as DXT5 (8bpp), doubling VRAM (DXT1 saves %.2f MB)."), SavedBytes / (1024.0 * 1024.0)),
				TEXT("Compress Without Alpha (CompressionNoAlpha) にチェックを入れて DXT1 (4bpp) にしてください"),
				TEXT("Enable Compress Without Alpha (CompressionNoAlpha) to cook as DXT1 (4bpp)."));
			OutFindings.Add(MoveTemp(Finding));
		}
		else if (AlphaCheckMode == EWcwAlphaCheckMode::DetectConstantOrNearOpaqueDXT5)
		{
			const UTexture* TexObj = Cast<UTexture>(Context.LoadedAsset);
			uint8 MinA = 0;
			uint8 MaxA = 255;
			double NearOpaqueRatio = 0.0;
			if (FWcwTextureSpecResolver::InspectSourceAlphaStats(TexObj, NearOpaqueAlphaThreshold, MinA, MaxA, NearOpaqueRatio, 4096, Context.TextureSourceCache.Get()))
			{
				if (MinA == MaxA)
				{
					FWcwRadarFinding Finding;
					Finding.RuleId = RuleId;
					Finding.EvaluatorTag = TEXT("UnusedConstantAlpha");
					Finding.Severity = EffectiveSeverity;
					Finding.AssetTypeLabel = TEXT("Texture2D");
					Finding.AssetPath = Context.GetObjectPathString();
					Finding.AssetName = Context.GetAssetNameString();
					Finding.PlatformName = Context.PlatformName;
					Finding.TextureGroupName = CurrentGroupName;
					Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
					Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
					Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
					Finding.EstimatedSavedBytes = SavedBytes;
					FWcwCookRadarLocale::SetFindingText(
					Finding,
					FString::Printf(TEXT("Alphaが全ピクセル一定値(%d)で情報量ゼロですが、DXT5(8bpp)でクックされVRAMが倍増しています (%.2f MB 無駄)"), (int32)MinA, SavedBytes / (1024.0 * 1024.0)),
					FString::Printf(TEXT("Unused constant Alpha (%d across all pixels) doubled VRAM as DXT5 (8bpp), wasting %.2f MB."), (int32)MinA, SavedBytes / (1024.0 * 1024.0)),
					TEXT("Compress Without Alpha にチェックを入れるか、元画像を24bit RGBで書き出して DXT1(4bpp) 化してください"),
					TEXT("Enable Compress Without Alpha or re-export source as 24-bit RGB for DXT1 (4bpp)."));
					OutFindings.Add(MoveTemp(Finding));
				}
				else if (NearOpaqueRatio >= 0.999)
				{
					FWcwRadarFinding Finding;
					Finding.RuleId = RuleId;
					Finding.EvaluatorTag = TEXT("NearOpaqueNoiseAlpha");
					Finding.Severity = EffectiveSeverity;
					Finding.AssetTypeLabel = TEXT("Texture2D");
					Finding.AssetPath = Context.GetObjectPathString();
					Finding.AssetName = Context.GetAssetNameString();
					Finding.PlatformName = Context.PlatformName;
					Finding.TextureGroupName = CurrentGroupName;
					Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
					Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
					Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
					Finding.EstimatedSavedBytes = SavedBytes;
					FWcwCookRadarLocale::SetFindingText(
					Finding,
					FString::Printf(TEXT("99.9%%以上のピクセルが不透明(Alpha>=%d, 最小=%d)です。端の微細ノイズでDXT5(8bpp)に倍増している疑いがあります"), (int32)NearOpaqueAlphaThreshold, (int32)MinA),
					FString::Printf(TEXT(">99.9%% opaque pixels (Alpha>=%d, min=%d); stray edge noise likely doubled VRAM to DXT5 (8bpp)."), (int32)NearOpaqueAlphaThreshold, (int32)MinA),
					TEXT("不透明テクスチャであれば Compress Without Alpha をONにすると VRAM が半減 (50%削減) します"),
					TEXT("Enable Compress Without Alpha if opaque to cut VRAM by 50%%."));
					OutFindings.Add(MoveTemp(Finding));
				}
			}
		}
	}
}

// ============================================================================
// StaticMesh Evaluators
// ============================================================================

void FWcwRadarEval_StaticMeshCollisionAndNanite::Evaluate(
	const FWcwRadarAssetContext& Context,
	FName RuleId,
	EWcwRadarSeverity RuleDefaultSeverity,
	TArray<FWcwRadarFinding>& OutFindings) const
{
	if (!bEnabled || !Context.StaticMeshSpec.IsValid())
	{
		return;
	}

	const FWcwResolvedStaticMeshSpec& Spec = *Context.StaticMeshSpec;
	const EWcwRadarSeverity EffectiveSeverity = ResolveSeverity(RuleDefaultSeverity);
	const FString GroupLabel = Spec.LODGroup.IsNone() ? TEXT("StaticMesh (None)") : FString::Printf(TEXT("SM (%s)"), *Spec.LODGroup.ToString());

	if (MaxSimpleCollisionPrimitives > 0 && Spec.SimpleCollisionPrimitiveCount > MaxSimpleCollisionPrimitives)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("ExcessSimpleCollision");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("StaticMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("Simple Collision プリミティブ数が %d 個あり上限(%d 個)を超過しています (Chaos 負荷増)"), Spec.SimpleCollisionPrimitiveCount, MaxSimpleCollisionPrimitives),
			FString::Printf(TEXT("Simple Collision primitive count (%d) exceeds cap (%d), increasing Chaos physics overhead."), Spec.SimpleCollisionPrimitiveCount, MaxSimpleCollisionPrimitives),
			TEXT("Auto Convex 分解の精度を下げるか、Box/Capsule 等で簡易形状に統合してください"),
			TEXT("Lower Auto Convex hull count or simplify to fewer Box/Capsule primitives."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (bDetectComplexAsSimpleCollision && Spec.bUsesComplexAsSimpleCollision)
	{
		const bool bTriggeredByNanite = bAlwaysFlagComplexAsSimpleOnNanite && Spec.bNaniteEnabled;
		const bool bTriggeredByTriCount = Spec.CollisionSourceTriangles >= MaxComplexAsSimpleTriangles;

		if (bTriggeredByNanite || bTriggeredByTriCount)
		{
			FWcwRadarFinding Finding;
			Finding.RuleId = RuleId;
			Finding.EvaluatorTag = TEXT("ComplexAsSimpleCollision");
			Finding.Severity = bTriggeredByNanite ? EWcwRadarSeverity::Error : EffectiveSeverity;
			Finding.AssetTypeLabel = TEXT("StaticMesh");
			Finding.AssetPath = Context.GetObjectPathString();
			Finding.AssetName = Context.GetAssetNameString();
			Finding.PlatformName = Context.PlatformName;
			Finding.TextureGroupName = GroupLabel;
			Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
			Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
			Finding.CurrentVramBytes = Spec.EstimatedRenderBufferBytes + Spec.EstimatedComplexCollisionBytes;
			Finding.EstimatedSavedBytes = Spec.EstimatedComplexCollisionBytes;
			FWcwCookRadarLocale::SetFindingText(
				Finding,
				FString::Printf(TEXT("Collision Complexity が UseComplexAsSimple (%d tris%s) です。Chaos物理メモリ肥大とストリーミング登録ヒッチの原因になります"), Spec.CollisionSourceTriangles, Spec.bNaniteEnabled ? TEXT(" / Nanite有効") : TEXT("")),
				FString::Printf(TEXT("Collision Complexity is UseComplexAsSimple (%d tris%s), causing Chaos memory bloat & streaming hitches."), Spec.CollisionSourceTriangles, Spec.bNaniteEnabled ? TEXT(" / Nanite ON") : TEXT("")),
				TEXT("Simple Collision (Box/Capsule/Convex) を作成して UseSimpleAsComplex (または ProjectDefault) に変更するか、不要ならコリジョンを無効化してください"),
				TEXT("Author Simple Collision (Box/Capsule/Convex) and switch to UseSimpleAsComplex/ProjectDefault, or disable collision."));
			OutFindings.Add(MoveTemp(Finding));
		}
	}

	if (bDetectNaniteIncompatibleMaterials && Spec.bNaniteEnabled && Spec.bHasNaniteIncompatibleBlendMode)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("NaniteIncompatibleMaterial");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("StaticMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("Naniteが有効ですが、Nanite非対応の半透明系マテリアル [%s] が割り当てられておりFallback描画になります"), *Spec.IncompatibleMaterialNames),
			FString::Printf(TEXT("Nanite enabled, but incompatible translucent material [%s] forces Fallback rendering."), *Spec.IncompatibleMaterialNames),
			TEXT("不透明部分と半透明部分を別メッシュに分離するか、このメッシュの Nanite を無効化して通常LODを設定してください"),
			TEXT("Split translucent parts into a separate mesh or disable Nanite and configure standard LODs."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (bWarnMaskedNaniteWithoutPreserveArea && Spec.bNaniteEnabled && Spec.bHasMaskedMaterial && !Spec.bNanitePreserveArea)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("NaniteMaskedNoPreserveArea");
		Finding.Severity = EWcwRadarSeverity::Info;
		Finding.AssetTypeLabel = TEXT("StaticMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			TEXT("Maskedマテリアルを持つNaniteメッシュで Preserve Area がOFFです (遠景で植生・抜きポリゴンが急に消える原因)"),
			TEXT("Nanite mesh with Masked material has Preserve Area disabled (causes foliage/cutouts to thin out at distance)."),
			TEXT("植生やフェンス等の抜きメッシュの場合は Nanite Settings の Preserve Area を ON にすることを検討してください"),
			TEXT("Enable Preserve Area in Nanite Settings for foliage/fence meshes."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (NanitePolicy == EWcwNanitePolicyMode::RequireNanite &&
		!Spec.bNaniteEnabled &&
		!Spec.bHasNaniteIncompatibleBlendMode &&
		Spec.AuthoredLOD0Triangles >= MinTrianglesForNaniteRequirement)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("NaniteRequiredMissing");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("StaticMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("Nanite必須ルール対象 (%d tris) ですが Nanite が無効のままです (VSMキャッシュ負荷の原因)"), Spec.AuthoredLOD0Triangles),
			FString::Printf(TEXT("Mesh (%d tris) is under RequireNanite policy, but Nanite is disabled."), Spec.AuthoredLOD0Triangles),
			TEXT("StaticMesh の Enable Nanite Support を有効にしてください"),
			TEXT("Enable Nanite Support in StaticMesh Settings."));
		OutFindings.Add(MoveTemp(Finding));
	}
	else if (NanitePolicy == EWcwNanitePolicyMode::ForbidNanite && Spec.bNaniteEnabled)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("NaniteForbidden");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("StaticMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			TEXT("Nanite禁止ルール対象ですが Enable Nanite Support が有効になっています"),
			TEXT("Enable Nanite Support is ON, but this folder/rule forbids Nanite."),
			TEXT("Nanite を無効化し、適切な LODGroup または手動LODを設定してください"),
			TEXT("Disable Nanite and configure an appropriate LODGroup or manual LODs."));
		OutFindings.Add(MoveTemp(Finding));
	}
}

void FWcwRadarEval_StaticMeshLodAndBuffers::Evaluate(
	const FWcwRadarAssetContext& Context,
	FName RuleId,
	EWcwRadarSeverity RuleDefaultSeverity,
	TArray<FWcwRadarFinding>& OutFindings) const
{
	if (!bEnabled || !Context.StaticMeshSpec.IsValid())
	{
		return;
	}

	const FWcwResolvedStaticMeshSpec& Spec = *Context.StaticMeshSpec;
	const EWcwRadarSeverity EffectiveSeverity = ResolveSeverity(RuleDefaultSeverity);
	const FString GroupLabel = Spec.LODGroup.IsNone() ? TEXT("StaticMesh (None)") : FString::Printf(TEXT("SM (%s)"), *Spec.LODGroup.ToString());

	if (!Spec.bNaniteEnabled)
	{
		if (MaxNonNaniteCookedTriangles > 0 && Spec.CookedTopLODTriangles > MaxNonNaniteCookedTriangles)
		{
			FWcwRadarFinding Finding;
			Finding.RuleId = RuleId;
			Finding.EvaluatorTag = TEXT("StaticMeshOverPolyBudget");
			Finding.Severity = EffectiveSeverity;
			Finding.AssetTypeLabel = TEXT("StaticMesh");
			Finding.AssetPath = Context.GetObjectPathString();
			Finding.AssetName = Context.GetAssetNameString();
			Finding.PlatformName = Context.PlatformName;
			Finding.TextureGroupName = GroupLabel;
			Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
			Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
			FWcwCookRadarLocale::SetFindingText(
				Finding,
				FString::Printf(TEXT("非Nanite StaticMesh のCook後トップLOD(LOD%d: %d tris)が上限(%d tris)を超過しています"), Spec.CookedTopLODIndex, Spec.CookedTopLODTriangles, MaxNonNaniteCookedTriangles),
				FString::Printf(TEXT("Non-Nanite StaticMesh cooked top LOD (LOD%d: %d tris) exceeds budget (%d tris)."), Spec.CookedTopLODIndex, Spec.CookedTopLODTriangles, MaxNonNaniteCookedTriangles),
				TEXT("メッシュのリダクション・プラットフォーム別 MinLOD 引き上げ・または Nanite 有効化を検討してください"),
				TEXT("Reduce mesh triangles, raise per-platform MinLOD, or enable Nanite."));
			OutFindings.Add(MoveTemp(Finding));
		}

		if (MinCookedLODCountForNonNanite > 1 &&
			Spec.CookedTopLODTriangles >= MinTrianglesForLODRequirement &&
			Spec.CookedLODCount < MinCookedLODCountForNonNanite)
		{
			FWcwRadarFinding Finding;
			Finding.RuleId = RuleId;
			Finding.EvaluatorTag = TEXT("StaticMeshMissingLODs");
			Finding.Severity = EffectiveSeverity;
			Finding.AssetTypeLabel = TEXT("StaticMesh");
			Finding.AssetPath = Context.GetObjectPathString();
			Finding.AssetName = Context.GetAssetNameString();
			Finding.PlatformName = Context.PlatformName;
			Finding.TextureGroupName = GroupLabel;
			Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
			Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
			FWcwCookRadarLocale::SetFindingText(
				Finding,
				FString::Printf(TEXT("非Nanite StaticMesh (%d tris) のCook有効LOD数が %d 段しかありません (推奨 %d 段以上)"), Spec.CookedTopLODTriangles, Spec.CookedLODCount, MinCookedLODCountForNonNanite),
				FString::Printf(TEXT("Non-Nanite StaticMesh (%d tris) has only %d cooked LOD(s) (recommended >= %d)."), Spec.CookedTopLODTriangles, Spec.CookedLODCount, MinCookedLODCountForNonNanite),
				TEXT("LODGroup (SmallProp / LargeProp / LevelArchitecture 等) を設定して自動LODを生成してください"),
				TEXT("Assign an LODGroup (SmallProp / LargeProp / LevelArchitecture) to auto-generate LODs."));
			OutFindings.Add(MoveTemp(Finding));
		}
	}

	if (MaxMaterialSlots > 0 && Spec.MaterialSlotCount > MaxMaterialSlots)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("StaticMeshTooManySlots");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("StaticMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("マテリアルスロット数が %d 個あり上限(%d 個)を超えています (DrawCall増加の原因)"), Spec.MaterialSlotCount, MaxMaterialSlots),
			FString::Printf(TEXT("Material slot count (%d) exceeds cap (%d), increasing draw calls."), Spec.MaterialSlotCount, MaxMaterialSlots),
			TEXT("DCC側またはUEのMesh Merge / UV統合でマテリアルスロットを統合してください"),
			TEXT("Consolidate material slots via DCC/UV atlasing or UE Mesh Merge."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (bDetectNullOrDuplicateMaterials)
	{
		if (Spec.NullMaterialSlotCount > 0)
		{
			FWcwRadarFinding Finding;
			Finding.RuleId = RuleId;
			Finding.EvaluatorTag = TEXT("NullMaterialSlot");
			Finding.Severity = EWcwRadarSeverity::Warning;
			Finding.AssetTypeLabel = TEXT("StaticMesh");
			Finding.AssetPath = Context.GetObjectPathString();
			Finding.AssetName = Context.GetAssetNameString();
			Finding.PlatformName = Context.PlatformName;
			Finding.TextureGroupName = GroupLabel;
			Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
			Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
			FWcwCookRadarLocale::SetFindingText(
				Finding,
				FString::Printf(TEXT("マテリアル未割り当て(None)スロットが %d 箇所あります (実行時に WorldGridMaterial が適用されます)"), Spec.NullMaterialSlotCount),
				FString::Printf(TEXT("%d material slot(s) are unassigned (None), falling back to WorldGridMaterial."), Spec.NullMaterialSlotCount),
				TEXT("StaticMesh に正しいマテリアルを割り当てるか、不要スロットを削除してください"),
				TEXT("Assign valid materials or remove unused material slots."));
			OutFindings.Add(MoveTemp(Finding));
		}

		if (Spec.DuplicateMaterialExtraSlots > 0)
		{
			FWcwRadarFinding Finding;
			Finding.RuleId = RuleId;
			Finding.EvaluatorTag = TEXT("DuplicateMaterialSlots");
			Finding.Severity = EWcwRadarSeverity::Info;
			Finding.AssetTypeLabel = TEXT("StaticMesh");
			Finding.AssetPath = Context.GetObjectPathString();
			Finding.AssetName = Context.GetAssetNameString();
			Finding.PlatformName = Context.PlatformName;
			Finding.TextureGroupName = GroupLabel;
			Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
			Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
			FWcwCookRadarLocale::SetFindingText(
				Finding,
				FString::Printf(TEXT("同一マテリアルが複数スロットに重複割り当てされており +%d DrawCall (セクション分割) が発生しています [%s]"), Spec.DuplicateMaterialExtraSlots, *Spec.DuplicateMaterialSummary),
				FString::Printf(TEXT("Duplicate material slots cause +%d extra DrawCall(s) / section splits [%s]."), Spec.DuplicateMaterialExtraSlots, *Spec.DuplicateMaterialSummary),
				TEXT("意図的なランタイム個別差し替えでなければ、DCC側で同一マテリアルIDを統合してください"),
				TEXT("Merge identical material IDs in DCC unless slots are swapped independently at runtime."));
			OutFindings.Add(MoveTemp(Finding));
		}
	}

	if (MaxUVChannels > 0 && Spec.CookedTopLODUVChannels > MaxUVChannels)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("StaticMeshExcessUVs");
		Finding.Severity = EWcwRadarSeverity::Info;
		Finding.AssetTypeLabel = TEXT("StaticMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("UVチャンネルが %d 個存在します (上限目安 %d 個)。未使用UVによる頂点バッファ肥大の可能性があります"), Spec.CookedTopLODUVChannels, MaxUVChannels),
			FString::Printf(TEXT("UV channel count (%d) exceeds cap (%d); unused UV sets bloat vertex buffers."), Spec.CookedTopLODUVChannels, MaxUVChannels),
			TEXT("StaticMesh Editor の UV > Remove Selected または元FBXから不要なUVチャンネルを削除してください"),
			TEXT("Remove unused UV channels in StaticMesh Editor or source FBX."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (bFlagAllowCPUAccess && Spec.bAllowCPUAccess)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("StaticMeshAllowCPUAccess");
		Finding.Severity = (AllowCPUAccessSeverity == EWcwRadarSeverity::UseRuleDefault) ? EffectiveSeverity : AllowCPUAccessSeverity;
		Finding.AssetTypeLabel = TEXT("StaticMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
		Finding.CurrentVramBytes = Spec.EstimatedRenderBufferBytes + Spec.EstimatedCpuDuplicateBytes;
		Finding.EstimatedSavedBytes = Spec.EstimatedCpuDuplicateBytes;
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("Allow CPU Access がONのため、Cook後も頂点/インデックスバッファがCPUメモリに二重常駐します (約 %.2f MB)"), Spec.EstimatedCpuDuplicateBytes / (1024.0 * 1024.0)),
			FString::Printf(TEXT("Allow CPU Access is ON, duplicating vertex/index buffers in CPU RAM (~%.2f MB)."), Spec.EstimatedCpuDuplicateBytes / (1024.0 * 1024.0)),
			TEXT("Niagaraメッシュスポーンやランタイム頂点読み取りに使っていない場合は Allow CPU Access をOFFにしてください"),
			TEXT("Disable Allow CPU Access unless needed by Niagara mesh sampling or runtime vertex reads."));
		OutFindings.Add(MoveTemp(Finding));
	}
}

// ============================================================================
// SkeletalMesh Evaluator
// ============================================================================

void FWcwRadarEval_SkeletalMeshSpec::Evaluate(
	const FWcwRadarAssetContext& Context,
	FName RuleId,
	EWcwRadarSeverity RuleDefaultSeverity,
	TArray<FWcwRadarFinding>& OutFindings) const
{
	if (!bEnabled || !Context.SkeletalMeshSpec.IsValid())
	{
		return;
	}

	const FWcwResolvedSkeletalMeshSpec& Spec = *Context.SkeletalMeshSpec;
	const EWcwRadarSeverity EffectiveSeverity = ResolveSeverity(RuleDefaultSeverity);
	const FString GroupLabel = Spec.LODSettingsName.IsNone()
		? TEXT("SkeletalMesh")
		: FString::Printf(TEXT("SKM (%s)"), *Spec.LODSettingsName.ToString());

	if (MaxCookedTriangles > 0 && Spec.CookedTopLODTriangles > MaxCookedTriangles)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("SkeletalMeshOverPolyBudget");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("SkeletalMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("SkeletalMesh のCook後トップLOD(LOD%d: %d tris)が上限(%d tris)を超過しています"), Spec.CookedTopLODIndex, Spec.CookedTopLODTriangles, MaxCookedTriangles),
			FString::Printf(TEXT("SkeletalMesh cooked top LOD (LOD%d: %d tris) exceeds budget (%d tris)."), Spec.CookedTopLODIndex, Spec.CookedTopLODTriangles, MaxCookedTriangles),
			TEXT("SkeletalMesh Reduction / LODSettings またはプラットフォーム別 MinLod 設定で調整してください"),
			TEXT("Adjust via SkeletalMesh Reduction / LODSettings or per-platform MinLod."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (MinCookedLODCount > 1 &&
		Spec.CookedTopLODTriangles >= MinTrianglesForLODRequirement &&
		Spec.CookedLODCount < MinCookedLODCount)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("SkeletalMeshMissingLODs");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("SkeletalMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("SkeletalMesh (%d tris) のCook有効LOD数が %d 段しかありません (推奨 %d 段以上)"), Spec.CookedTopLODTriangles, Spec.CookedLODCount, MinCookedLODCount),
			FString::Printf(TEXT("SkeletalMesh (%d tris) has only %d cooked LOD(s) (recommended >= %d)."), Spec.CookedTopLODTriangles, Spec.CookedLODCount, MinCookedLODCount),
			TEXT("SkeletalMeshLODSettings DataAsset を割り当てるか、LODを生成してください"),
			TEXT("Assign a SkeletalMeshLODSettings DataAsset or generate additional LODs."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (MaxMaterialSlots > 0 && Spec.MaterialSlotCount > MaxMaterialSlots)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("SkeletalMeshTooManySlots");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("SkeletalMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("SkeletalMesh のマテリアルスロット数が %d 個あり上限(%d 個)を超えています"), Spec.MaterialSlotCount, MaxMaterialSlots),
			FString::Printf(TEXT("SkeletalMesh material slot count (%d) exceeds cap (%d)."), Spec.MaterialSlotCount, MaxMaterialSlots),
			TEXT("キャラクター1体あたりのDrawCall削減のためマテリアルスロット統合を検討してください"),
			TEXT("Consolidate material slots to reduce per-character draw calls."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (MaxActiveBonesPerLOD > 0 && Spec.CookedTopLODActiveBones > MaxActiveBonesPerLOD)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("SkeletalMeshTooManyBones");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("SkeletalMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("Cook後トップLODのアクティブボーン数が %d 本あり上限(%d 本)を超えています (総骨数:%d)"), Spec.CookedTopLODActiveBones, MaxActiveBonesPerLOD, Spec.RefSkeletonTotalBones),
			FString::Printf(TEXT("Cooked top LOD active bones (%d) exceeds cap (%d) (Skeleton total: %d)."), Spec.CookedTopLODActiveBones, MaxActiveBonesPerLOD, Spec.RefSkeletonTotalBones),
			TEXT("LOD Info の Bones to Remove 設定や補助骨整理で変形ボーン数を削減してください"),
			TEXT("Prune unused helper bones via LOD Info > Bones to Remove."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (bFlagExtraBoneInfluencesOver4 && Spec.MaxBoneInfluences > 4)
	{
		const int64 ExtraSkinBytes = (int64)Spec.CookedTopLODVertices * 8;
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("SkeletalMeshExtraInfluences");
		Finding.Severity = (ExtraBoneInfluencesSeverity == EWcwRadarSeverity::UseRuleDefault) ? EffectiveSeverity : ExtraBoneInfluencesSeverity;
		Finding.AssetTypeLabel = TEXT("SkeletalMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshCookedSummary(Spec);
		Finding.CurrentVramBytes = Spec.EstimatedRenderBufferBytes;
		Finding.EstimatedSavedBytes = ExtraSkinBytes;
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("最大ボーン影響数が %d ウェイト (4超のExtraBoneInfluences) になっており、スキニング負荷と頂点メモリが増加しています"), Spec.MaxBoneInfluences),
			FString::Printf(TEXT("Max bone influences is %d (>4 ExtraBoneInfluences), increasing skinning cost & vertex memory."), Spec.MaxBoneInfluences),
			TEXT("フェイシャル等の必須部位以外は Max Bone Influences を 4 以下に制限することを検討してください"),
			TEXT("Limit Max Bone Influences to <= 4 except where facial/hero deformation requires more."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (MaxUVChannels > 0 && Spec.CookedTopLODUVChannels > MaxUVChannels)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("SkeletalMeshExcessUVs");
		Finding.Severity = EWcwRadarSeverity::Info;
		Finding.AssetTypeLabel = TEXT("SkeletalMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("SkeletalMesh のUVチャンネルが %d 個存在します (上限目安 %d 個)"), Spec.CookedTopLODUVChannels, MaxUVChannels),
			FString::Printf(TEXT("SkeletalMesh has %d UV channels (recommended cap: %d)."), Spec.CookedTopLODUVChannels, MaxUVChannels),
			TEXT("DCC出力時の未使用UVセットが残っていないか確認してください"),
			TEXT("Remove unused UV sets in DCC export."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (bFlagAllowCPUAccess && Spec.bAllowCPUAccess)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("SkeletalMeshAllowCPUAccess");
		Finding.Severity = EWcwRadarSeverity::Info;
		Finding.AssetTypeLabel = TEXT("SkeletalMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshCookedSummary(Spec);
		Finding.CurrentVramBytes = Spec.EstimatedRenderBufferBytes + Spec.EstimatedCpuDuplicateBytes;
		Finding.EstimatedSavedBytes = Spec.EstimatedCpuDuplicateBytes;
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("SkeletalMesh の Allow CPU Access が ON のため、頂点バッファがCPUメモリに二重常駐します (約 %.2f MB)"), Spec.EstimatedCpuDuplicateBytes / (1024.0 * 1024.0)),
			FString::Printf(TEXT("SkeletalMesh Allow CPU Access is ON, duplicating vertex/index buffers in CPU RAM (~%.2f MB)."), Spec.EstimatedCpuDuplicateBytes / (1024.0 * 1024.0)),
			TEXT("Niagaraメッシュサンプリング等でランタイム参照しない場合は LOD Info の Allow CPU Access を OFF にしてください"),
			TEXT("Disable Allow CPU Access in LOD Info unless used by Niagara mesh sampling or runtime vertex reads."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (bFlagPerPolyCollision && Spec.bEnablePerPolyCollision)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("SkeletalMeshPerPolyCollision");
		Finding.Severity = EWcwRadarSeverity::Warning;
		Finding.AssetTypeLabel = TEXT("SkeletalMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			TEXT("SkeletalMesh で Enable Per Poly Collision が ON になっています (物理コリジョン負荷が大幅に増加します)"),
			TEXT("Enable Per Poly Collision is ON for this SkeletalMesh (high per-triangle physics collision cost)."),
			TEXT("通常のキャラクター/プロップであれば OFF にし、PhysicsAsset の簡易コリジョンを使用してください"),
			TEXT("Disable Enable Per Poly Collision and use PhysicsAsset primitive bodies instead."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (MaxPhysicsBodies > 0 && Spec.PhysicsBodyCount > MaxPhysicsBodies)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("SkeletalMeshExcessPhysBodies");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("SkeletalMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildSkeletalMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(TEXT("PhysicsAsset のボディ数が %d 個あり上限(%d 個)を超えています (自動生成時の指・揺れ骨ボディ残りの疑い)"), Spec.PhysicsBodyCount, MaxPhysicsBodies),
			FString::Printf(TEXT("PhysicsAsset body count (%d) exceeds cap (%d) (possible leftover finger/secondary bodies)."), Spec.PhysicsBodyCount, MaxPhysicsBodies),
			TEXT("PhysicsAsset を開き、ラグドールやヒット判定に不要な小骨のボディを削除・統合してください"),
			TEXT("Open PhysicsAsset and remove/merge unnecessary small-bone bodies."));
		OutFindings.Add(MoveTemp(Finding));
	}
}

void FWcwRadarEval_TextureFlatOrConstant::Evaluate(
	const FWcwRadarAssetContext& Context,
	FName RuleId,
	EWcwRadarSeverity RuleDefaultSeverity,
	TArray<FWcwRadarFinding>& OutFindings) const
{
	if (!bEnabled || !Context.TextureSpec.IsValid())
	{
		return;
	}

	FWcwResolvedTextureSpec& MutableSpec = *Context.TextureSpec;
	const int32 MaxSourceDim = FMath::Max(MutableSpec.SourceSizeX, MutableSpec.SourceSizeY);
	if (MaxSourceDim < MinSourceSizeToFlag)
	{
		return;
	}
	FWcwTextureSpecResolver::EnsureSourceContentVariance(
		Cast<UTexture>(Context.LoadedAsset),
		MutableSpec,
		Context.TextureSourceCache.Get());
	const FWcwResolvedTextureSpec& Spec = MutableSpec;

	const EWcwRadarSeverity EffectiveSeverity = ResolveSeverity(RuleDefaultSeverity);
	const FString GroupLabel = FWcwTextureSpecResolver::GetTextureGroupDisplayName(Spec.LODGroup);

	if (bDetectFlatNormalMaps && Spec.bIsFlatNormalMap)
	{
		const int32 TargetDim = FMath::Clamp(SuggestedTargetSize, 4, MaxSourceDim);
		const int64 SmallBytes = FWcwTextureSpecResolver::EstimateTextureBytes(
			TargetDim, TargetDim, 5, Spec.ActualCookedFormat);

		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("FlatNormalMap");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("Texture2D");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
		Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
		Finding.EstimatedSavedBytes = FMath::Max<int64>(0, Spec.EstimatedActualBytes - SmallBytes);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(
				TEXT("完全フラットのNormalMap (%dx%d -> %dx%d) です。意図的であれば小サイズ化または定数化を推奨します"),
				Spec.SourceSizeX, Spec.SourceSizeY, Spec.CookedSizeX, Spec.CookedSizeY),
			FString::Printf(
				TEXT("Completely flat NormalMap (%dx%d -> %dx%d). Downsize to %dx%d or replace with a material constant if intentional."),
				Spec.SourceSizeX, Spec.SourceSizeY, Spec.CookedSizeX, Spec.CookedSizeY, TargetDim, TargetDim),
			FString::Printf(
				TEXT("%dx%d へリサイズするか、マテリアル側で Constant3Vector(0,0,1) に置き換えてください"),
				TargetDim, TargetDim),
			FString::Printf(
				TEXT("Resize source texture to %dx%d or replace with Constant3Vector(0,0,1) in the Material."),
				TargetDim, TargetDim));
		OutFindings.Add(MoveTemp(Finding));
	}
	else if (bDetectConstantColorTextures && Spec.bIsConstantColorTexture)
	{
		const int32 TargetDim = FMath::Clamp(SuggestedTargetSize, 4, MaxSourceDim);
		const int64 SmallBytes = FWcwTextureSpecResolver::EstimateTextureBytes(
			TargetDim, TargetDim, 5, Spec.ActualCookedFormat);

		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("ConstantColorTexture");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("Texture2D");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildCookedSummary(Spec);
		Finding.CurrentVramBytes = Spec.EstimatedActualBytes;
		Finding.EstimatedSavedBytes = FMath::Max<int64>(0, Spec.EstimatedActualBytes - SmallBytes);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(
				TEXT("全面ほぼ単色(最大色差 %u)のテクスチャ (%dx%d) です。解像度削減またはパラメータ化の余地があります"),
				Spec.ColorMaxChannelSpread, Spec.CookedSizeX, Spec.CookedSizeY),
			FString::Printf(
				TEXT("Uniform/constant-color texture (max channel spread %u, %dx%d). Consider downsizing or replacing with a Material Parameter."),
				Spec.ColorMaxChannelSpread, Spec.CookedSizeX, Spec.CookedSizeY),
			FString::Printf(
				TEXT("意図的な単色であれば %dx%d へ縮小するか、マテリアルパラメータに置き換えてください"),
				TargetDim, TargetDim),
			FString::Printf(
				TEXT("Downsize to %dx%d if intentional, or replace with a Material Constant/Vector Parameter."),
				TargetDim, TargetDim));
		OutFindings.Add(MoveTemp(Finding));
	}
}

void FWcwRadarEval_StaticMeshLightmap::Evaluate(
	const FWcwRadarAssetContext& Context,
	FName RuleId,
	EWcwRadarSeverity RuleDefaultSeverity,
	TArray<FWcwRadarFinding>& OutFindings) const
{
	if (!bEnabled || !Context.StaticMeshSpec.IsValid())
	{
		return;
	}

	const FWcwResolvedStaticMeshSpec& Spec = *Context.StaticMeshSpec;
	if (bSkipWhenStaticLightingDisabled && !Spec.bProjectAllowsStaticLighting)
	{
		return;
	}

	const EWcwRadarSeverity EffectiveSeverity = ResolveSeverity(RuleDefaultSeverity);
	const FString GroupLabel = Spec.LODGroup.IsNone() ? TEXT("StaticMesh") : Spec.LODGroup.ToString();

	if (!Spec.bHasValidLightmapUVChannel)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("LightmapUVMissing");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("StaticMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(
				TEXT("LightMapCoordinateIndex (%d) が存在しないUVチャンネルを指しています (UV数: %d)"),
				Spec.LightMapCoordinateIndex, Spec.CookedTopLODUVChannels),
			FString::Printf(
				TEXT("LightMapCoordinateIndex (%d) points to a non-existent UV channel (UV count: %d)."),
				Spec.LightMapCoordinateIndex, Spec.CookedTopLODUVChannels),
			TEXT("StaticMesh設定で Generate Lightmap UVs を有効化するか、正しい LightMapCoordinateIndex を指定してください"),
			TEXT("Enable Generate Lightmap UVs or assign a valid LightMapCoordinateIndex in StaticMesh Build Settings."));
		OutFindings.Add(MoveTemp(Finding));
		return;
	}

	if (bWarnIfUsingUV0WithMultipleUVs && Spec.LightMapCoordinateIndex == 0 && Spec.CookedTopLODUVChannels > 1)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("LightmapUsingUV0");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("StaticMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(
				TEXT("複数UV (%d ch) があるにもかかわらず LightMapCoordinateIndex が 0 (テクスチャ用UV) のままです"),
				Spec.CookedTopLODUVChannels),
			FString::Printf(
				TEXT("LightMapCoordinateIndex is 0 (texture UV) even though %d UV channels exist."),
				Spec.CookedTopLODUVChannels),
			TEXT("Lightmap専用の UV1 以降を LightMapCoordinateIndex に割り当ててください"),
			TEXT("Assign the dedicated non-overlapping Lightmap UV channel (UV1+) to LightMapCoordinateIndex."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (bWarnIfResolutionBelowMinBuildSetting && Spec.bGenerateLightmapUVs && Spec.LightMapResolution < Spec.MinLightmapResolution)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("LightmapResBelowMin");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("StaticMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(
				TEXT("LightMapResolution (%d) が MinLightmapResolution (%d) より小さく、パディング不足によるライトリークの恐れがあります"),
				Spec.LightMapResolution, Spec.MinLightmapResolution),
			FString::Printf(
				TEXT("LightMapResolution (%d) is below BuildSettings.MinLightmapResolution (%d), risking UV padding bleed/light leaks."),
				Spec.LightMapResolution, Spec.MinLightmapResolution),
			TEXT("LightMapResolution を MinLightmapResolution 以上に引き上げるか、UVを再パックしてください"),
			TEXT("Raise LightMapResolution to >= MinLightmapResolution or repack Lightmap UVs."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (MaxRecommendedLightmapResolution > 0 && Spec.LightMapResolution > MaxRecommendedLightmapResolution)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("LightmapResExcessive");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("StaticMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(
				TEXT("LightMapResolution (%d) が推奨上限 (%d) を超過しています (Lightmap Atlas肥大化の原因)"),
				Spec.LightMapResolution, MaxRecommendedLightmapResolution),
			FString::Printf(
				TEXT("LightMapResolution (%d) exceeds recommended cap (%d), inflating Lightmap Atlas memory."),
				Spec.LightMapResolution, MaxRecommendedLightmapResolution),
			TEXT("メッシュ分割または LightMapResolution の引き下げを検討してください"),
			TEXT("Consider lowering LightMapResolution or splitting overly large meshes."));
		OutFindings.Add(MoveTemp(Finding));
	}

	if (Spec.LightmapUVOverlapRatio > MaxAllowedOverlapRatio || Spec.LightmapUVOutOfBoundsRatio > MaxAllowedOutOfBoundsRatio)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = TEXT("LightmapUVOverlap");
		Finding.Severity = EffectiveSeverity;
		Finding.AssetTypeLabel = TEXT("StaticMesh");
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.AssetName = Context.GetAssetNameString();
		Finding.PlatformName = Context.PlatformName;
		Finding.TextureGroupName = GroupLabel;
		Finding.IntentDetail = WcwRuleFragmentHelpers::BuildStaticMeshIntentSummary(Spec);
		Finding.CookedDetail = WcwRuleFragmentHelpers::BuildStaticMeshCookedSummary(Spec);
		FWcwCookRadarLocale::SetFindingText(
			Finding,
			FString::Printf(
				TEXT("Lightmap UV (Ch%d) に重なり (約%.1f%%) または [0,1]範囲外 (約%.1f%%) が検出されました"),
				Spec.LightMapCoordinateIndex,
				Spec.LightmapUVOverlapRatio * 100.0f,
				Spec.LightmapUVOutOfBoundsRatio * 100.0f),
			FString::Printf(
				TEXT("Lightmap UV (Ch%d) has overlapping UVs (~%.1f%%) or out-of-[0,1] bounds (~%.1f%%)."),
				Spec.LightMapCoordinateIndex,
				Spec.LightmapUVOverlapRatio * 100.0f,
				Spec.LightmapUVOutOfBoundsRatio * 100.0f),
			TEXT("StaticMesh エディタの UV 表示で重なり・はみ出しを確認し、Lightmap UV を再展開してください"),
			TEXT("Inspect Lightmap UV channel in StaticMesh Editor and re-unwrap/repack non-overlapping UVs."));
		OutFindings.Add(MoveTemp(Finding));
	}
}

static FString BuildMaterialIntentDetails(const FWcwResolvedMaterialSpec& Spec)
{
	return FString::Printf(
		TEXT("Domain:%s | Blend:%s | MaterialFunctions:%d | CustomUVs:%d"),
		*Spec.MaterialDomainLabel,
		*Spec.BlendModeLabel,
		Spec.CalledMaterialFunctionCount,
		Spec.CustomizedUVCount);
}

static FString BuildMaterialCookedDetails(const FWcwResolvedMaterialSpec& Spec)
{
	const FString MPCJoin = Spec.UniqueMPCNames.Num() > 0 ? FString::Join(Spec.UniqueMPCNames, TEXT(", ")) : TEXT("None");
	return FString::Printf(
		TEXT("UniqueMPCs:%d (%s) | VertexInterp+CustomUV:%d (%d+%d) | Samplers Dedicated:%d / Shared:%d / Total:%d"),
		Spec.UniqueMPCCount,
		*MPCJoin,
		Spec.TotalVertexInterpolatorAndCustomUVs,
		Spec.VertexInterpolatorCount,
		Spec.CustomizedUVCount,
		Spec.DedicatedTextureSamplerCount,
		Spec.SharedTextureSamplerCount,
		Spec.TotalTextureSampleCount);
}

void FWcwRadarEval_MaterialSpec::Evaluate(
	const FWcwRadarAssetContext& Context,
	FName RuleId,
	EWcwRadarSeverity RuleDefaultSeverity,
	TArray<FWcwRadarFinding>& OutFindings) const
{
	if (!bEnabled || !Context.MaterialSpec.IsValid())
	{
		return;
	}

	const FWcwResolvedMaterialSpec& Spec = *Context.MaterialSpec;
	const FString GroupLabel = FString::Printf(TEXT("%s (%s)"), *Spec.MaterialDomainLabel, *Spec.BlendModeLabel);
	const FString IntentStr = BuildMaterialIntentDetails(Spec);
	const FString CookedStr = BuildMaterialCookedDetails(Spec);

	auto EmitFinding = [&](EWcwRadarSeverity DefaultSev, const TCHAR* EvalTag, const FString& MsgJa, const FString& MsgEn, const FString& ActJa, const FString& ActEn)
	{
		FWcwRadarFinding Finding;
		Finding.RuleId = RuleId;
		Finding.EvaluatorTag = EvalTag;
		Finding.AssetTypeLabel = TEXT("Material");
		Finding.Severity = (SeverityOverride != EWcwRadarSeverity::UseRuleDefault) ? SeverityOverride : DefaultSev;
		Finding.PlatformName = Context.PlatformName;
		Finding.AssetName = Context.GetAssetNameString();
		Finding.AssetPath = Context.GetObjectPathString();
		Finding.TextureGroupName = GroupLabel;
		Finding.SummaryMessageJa = MsgJa;
		Finding.SummaryMessageEn = MsgEn;
		Finding.SummaryMessage = FWcwCookRadarLocale::Pick(MsgJa, MsgEn);
		Finding.IntentDetail = IntentStr;
		Finding.CookedDetail = CookedStr;
		Finding.RecommendedActionJa = ActJa;
		Finding.RecommendedActionEn = ActEn;
		Finding.RecommendedAction = FWcwCookRadarLocale::Pick(ActJa, ActEn);
		OutFindings.Add(MoveTemp(Finding));
	};

	if (bCheckUniqueMPCs)
	{
		if (Spec.UniqueMPCCount > MaxAllowedUniqueMPCs)
		{
			EmitFinding(
				EWcwRadarSeverity::Error,
				TEXT("MPC_LimitExceeded"),
				FString::Printf(TEXT("ユニークな MaterialParameterCollection 参照数が %d 種類で上限 (%d) を超過しています"), Spec.UniqueMPCCount, MaxAllowedUniqueMPCs),
				FString::Printf(TEXT("Unique MaterialParameterCollection references (%d) exceed the UE limit (%d), risking shader compile errors."), Spec.UniqueMPCCount, MaxAllowedUniqueMPCs),
				TEXT("MaterialFunction 経由を含め参照している MPC を統合し、2 種類以下に減らしてください"),
				TEXT("Consolidate referenced MPCs (including inside MaterialFunctions) to <= 2 unique collections."));
		}
		else if (Spec.UniqueMPCCount >= WarningUniqueMPCs)
		{
			EmitFinding(
				EWcwRadarSeverity::Warning,
				TEXT("MPC_AtLimit"),
				FString::Printf(TEXT("ユニークな MaterialParameterCollection 参照数が %d 種類で上限 (%d) に達しています（関数/スイッチ追加で超過注意）"), Spec.UniqueMPCCount, MaxAllowedUniqueMPCs),
				FString::Printf(TEXT("Unique MaterialParameterCollection references (%d) are at the limit (%d); adding switches/functions may break compilation."), Spec.UniqueMPCCount, MaxAllowedUniqueMPCs),
				TEXT("不要な MPC 参照を統合するか、MaterialFunction 側の MPC 依存を確認してください"),
				TEXT("Consolidate MPC references or audit nested MaterialFunction MPC dependencies."));
		}
	}

	if (bCheckVertexInterpolators && Spec.TotalVertexInterpolatorAndCustomUVs >= WarningVertexInterpolators)
	{
		const EWcwRadarSeverity Sev = (Spec.TotalVertexInterpolatorAndCustomUVs >= ErrorVertexInterpolators) ? EWcwRadarSeverity::Error : EWcwRadarSeverity::Warning;
		EmitFinding(
			Sev,
			TEXT("VertexInterpolatorCount"),
			FString::Printf(TEXT("VertexInterpolator + CustomUV 使用数が %d 本あります（コンソール LDS / インターポレータ圧迫）"), Spec.TotalVertexInterpolatorAndCustomUVs),
			FString::Printf(TEXT("High VertexInterpolator + CustomUV usage (%d), increasing console LDS / parameter cache pressure."), Spec.TotalVertexInterpolatorAndCustomUVs),
			TEXT("不要な VertexInterpolator を削減するか、float4 パッキングで本数を抑えてください"),
			TEXT("Reduce VertexInterpolator / CustomUV count or pack channels into fewer float4 interpolators."));
	}

	if (bCheckTextureSamplers && Spec.DedicatedTextureSamplerCount >= WarningDedicatedSamplers)
	{
		const EWcwRadarSeverity Sev = (Spec.DedicatedTextureSamplerCount >= ErrorDedicatedSamplers) ? EWcwRadarSeverity::Error : EWcwRadarSeverity::Warning;
		EmitFinding(
			Sev,
			TEXT("DedicatedSamplerCount"),
			FString::Printf(TEXT("非共有 Texture Sampler (From Texture Asset) を %d 個消費しています（全サンプル %d / 上限 16 圧迫）"), Spec.DedicatedTextureSamplerCount, Spec.TotalTextureSampleCount),
			FString::Printf(TEXT("Using %d dedicated Texture Samplers (From Texture Asset; %d total samples), approaching hardware limit (16)."), Spec.DedicatedTextureSamplerCount, Spec.TotalTextureSampleCount),
			TEXT("Sampler Source を Shared: Wrap / Shared: Clamp に切り替えてサンプラを共有してください"),
			TEXT("Change Sampler Source to Shared: Wrap or Shared: Clamp where possible."));
	}
}
