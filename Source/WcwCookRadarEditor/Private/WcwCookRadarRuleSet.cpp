// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#include "WcwCookRadarRuleSet.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "FileHelpers.h"
#include "HAL/PlatformProcess.h"
#include "Internationalization/Regex.h"
#include "Logging/MessageLog.h"
#include "Logging/TokenizedMessage.h"
#include "Misc/DataValidation.h"
#include "Misc/MessageDialog.h"
#include "Misc/PackageName.h"
#include "ScopedTransaction.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"
#include "WcwCookRadarEngine.h"
#include "WcwCookRadarLocale.h"
#include "WcwCookRadarReporter.h"
#include "WcwCookRadarSettings.h"
#include "WcwTextureSpecResolver.h"

#define LOCTEXT_NAMESPACE "WcwCookRadarRuleSet"

namespace WcwRuleSetInternal
{
	static FString NormalizeFolderPrefix(const FString& RawPath)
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

	static FString SeverityShortLabel(EWcwRadarSeverity Sev)
	{
		switch (Sev)
		{
		case EWcwRadarSeverity::Error:   return TEXT("Error");
		case EWcwRadarSeverity::Warning: return TEXT("Warn");
		case EWcwRadarSeverity::Info:    return TEXT("Info");
		default:                         return TEXT("Warn");
		}
	}
}

static bool MatchAssetNamePattern(const FString& AssetName, EWcwNameMatchMode Mode, const FString& PatternText)
{
	if (Mode == EWcwNameMatchMode::Any || PatternText.IsEmpty())
	{
		return true;
	}
	switch (Mode)
	{
	case EWcwNameMatchMode::StartsWith:
		return AssetName.StartsWith(PatternText, ESearchCase::IgnoreCase);
	case EWcwNameMatchMode::EndsWith:
		return AssetName.EndsWith(PatternText, ESearchCase::IgnoreCase);
	case EWcwNameMatchMode::Contains:
		return AssetName.Contains(PatternText, ESearchCase::IgnoreCase);
	case EWcwNameMatchMode::Regex:
	{
		static TMap<FString, TSharedPtr<FRegexPattern>> GCompiledRegexCache;
		TSharedPtr<FRegexPattern>& Cached = GCompiledRegexCache.FindOrAdd(PatternText);
		if (!Cached.IsValid())
		{
			Cached = MakeShared<FRegexPattern>(PatternText);
		}
		FRegexMatcher Matcher(*Cached, AssetName);
		return Matcher.FindNext();
	}
	default:
		return true;
	}
}

static bool MatchFolderFilterList(const FString& PkgPathWithSlash, const TArray<FDirectoryPath>& IncludeDirs, const TArray<FDirectoryPath>& ExcludeDirs)
{
	for (const FDirectoryPath& ExDir : ExcludeDirs)
	{
		const FString Prefix = WcwRuleSetInternal::NormalizeFolderPrefix(ExDir.Path);
		if (!Prefix.IsEmpty() && PkgPathWithSlash.StartsWith(Prefix, ESearchCase::IgnoreCase))
		{
			return false;
		}
	}

	if (IncludeDirs.Num() > 0)
	{
		bool bMatchedInclude = false;
		int32 ValidIncludeCount = 0;
		for (const FDirectoryPath& IncDir : IncludeDirs)
		{
			const FString Prefix = WcwRuleSetInternal::NormalizeFolderPrefix(IncDir.Path);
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

	return true;
}

bool FWcwCookRadarRule::MayMatchPreLoad(
	const FAssetData& AssetData,
	EWcwRadarAssetType AssetType,
	const FString& PlatformName,
	bool bAllowTagPruning) const
{
	if (!bEnabled || TargetAssetType != AssetType)
	{
		return false;
	}

	if (TargetPlatforms.Num() > 0)
	{
		bool bPlatMatched = false;
		for (const FString& Plat : TargetPlatforms)
		{
			if (Plat.Equals(PlatformName, ESearchCase::IgnoreCase))
			{
				bPlatMatched = true;
				break;
			}
		}
		if (!bPlatMatched)
		{
			return false;
		}
	}

	const FString PkgPathWithSlash = WcwRuleSetInternal::NormalizeFolderPrefix(AssetData.PackagePath.ToString());
	if (!MatchFolderFilterList(PkgPathWithSlash, IncludeFolders, ExcludeFolders))
	{
		return false;
	}

	const FString AssetName = AssetData.AssetName.ToString();
	if (!MatchAssetNamePattern(AssetName, NameMatchMode, NamePattern))
	{
		return false;
	}

	// Evaluate legacy / advanced selectors that only need path/name/platform or conservative AssetRegistry tags
	for (const TInstancedStruct<FWcwRadarSelectorBase>& SelStruct : Selectors)
	{
		if (const FWcwRadarSelector_FolderAndName* FolderSel = SelStruct.GetPtr<FWcwRadarSelector_FolderAndName>())
		{
			if (!MatchFolderFilterList(PkgPathWithSlash, FolderSel->IncludeFolders, FolderSel->ExcludeFolders))
			{
				return false;
			}
			if (!MatchAssetNamePattern(AssetName, FolderSel->NameMatchMode, FolderSel->NamePattern))
			{
				return false;
			}
		}
		else if (const FWcwRadarSelector_TextureAndPlatform* TexSel = SelStruct.GetPtr<FWcwRadarSelector_TextureAndPlatform>())
		{
			if (TexSel->TargetPlatforms.Num() > 0)
			{
				bool bPlatOk = false;
				for (const FString& P : TexSel->TargetPlatforms)
				{
					if (P.Equals(PlatformName, ESearchCase::IgnoreCase))
					{
						bPlatOk = true;
						break;
					}
				}
				if (!bPlatOk)
				{
					return false;
				}
			}

			if (bAllowTagPruning && AssetType == EWcwRadarAssetType::Texture2D)
			{
				TextureGroup TagGroup = TEXTUREGROUP_World;
				if (TexSel->AllowedLODGroups.Num() > 0 &&
					FWcwTextureSpecResolver::TryParseTextureGroupTag(AssetData, TagGroup) &&
					!TexSel->AllowedLODGroups.Contains(TagGroup))
				{
					return false;
				}

				TextureCompressionSettings TagComp = TC_Default;
				if (TexSel->AllowedCompressionSettings.Num() > 0 &&
					FWcwTextureSpecResolver::TryParseCompressionSettingsTag(AssetData, TagComp) &&
					!TexSel->AllowedCompressionSettings.Contains(TagComp))
				{
					return false;
				}

				const int32 MinPixels = WcwCookRadarUtils::ResolutionLimitToInt(TexSel->MinSourceDimension);
				int32 DimX = 0, DimY = 0;
				if (MinPixels > 0 &&
					FWcwTextureSpecResolver::TryParseDimensionsTag(AssetData, DimX, DimY) &&
					FMath::Max(DimX, DimY) < MinPixels)
				{
					return false;
				}
			}
		}
	}

	// Conservative Stage-1 AssetRegistry tag checks (ONLY on unloaded disk assets; missing/ambiguous tags fall through to Stage 2)
	if (bAllowTagPruning)
	{
		if (AssetType == EWcwRadarAssetType::Texture2D)
		{
			TextureGroup TagGroup = TEXTUREGROUP_World;
			if (TargetTextureGroups.Num() > 0 &&
				FWcwTextureSpecResolver::TryParseTextureGroupTag(AssetData, TagGroup) &&
				!TargetTextureGroups.Contains(TagGroup))
			{
				return false;
			}

			TextureCompressionSettings TagComp = TC_Default;
			if (TargetCompressionSettings.Num() > 0 &&
				FWcwTextureSpecResolver::TryParseCompressionSettingsTag(AssetData, TagComp) &&
				!TargetCompressionSettings.Contains(TagComp))
			{
				return false;
			}
		}
		else if (AssetType == EWcwRadarAssetType::StaticMesh)
		{
			if (TargetStaticMeshLODGroups.Num() > 0)
			{
				FString GroupTag;
				if (AssetData.GetTagValue(FName(TEXT("LODGroup")), GroupTag))
				{
					GroupTag.TrimStartAndEndInline();
					if (!GroupTag.IsEmpty() && !TargetStaticMeshLODGroups.Contains(FName(*GroupTag)))
					{
						return false;
					}
				}
			}

			if (NaniteFilter != EWcwNaniteFilterMode::Any)
			{
				FString NaniteTag;
				if (AssetData.GetTagValue(FName(TEXT("NaniteEnabled")), NaniteTag))
				{
					NaniteTag.TrimStartAndEndInline();
					if (NaniteTag.Equals(TEXT("True"), ESearchCase::IgnoreCase))
					{
						if (NaniteFilter == EWcwNaniteFilterMode::NonNaniteOnly)
						{
							return false;
						}
					}
					else if (NaniteTag.Equals(TEXT("False"), ESearchCase::IgnoreCase))
					{
						if (NaniteFilter == EWcwNaniteFilterMode::NaniteEnabledOnly)
						{
							return false;
						}
					}
				}
			}
		}
	}

	return true;
}

bool FWcwCookRadarRule::MatchesAsset(const FWcwRadarAssetContext& Context) const
{
	if (!bEnabled)
	{
		return false;
	}

	if (Context.AssetType != TargetAssetType)
	{
		return false;
	}

	if (TargetPlatforms.Num() > 0)
	{
		bool bPlatMatched = false;
		for (const FString& Plat : TargetPlatforms)
		{
			if (Plat.Equals(Context.PlatformName, ESearchCase::IgnoreCase))
			{
				bPlatMatched = true;
				break;
			}
		}
		if (!bPlatMatched)
		{
			return false;
		}
	}

	const FString PkgPathWithSlash = WcwRuleSetInternal::NormalizeFolderPrefix(Context.GetPackagePathString());

	for (const FDirectoryPath& ExDir : ExcludeFolders)
	{
		const FString Prefix = WcwRuleSetInternal::NormalizeFolderPrefix(ExDir.Path);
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
			const FString Prefix = WcwRuleSetInternal::NormalizeFolderPrefix(IncDir.Path);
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

	if (TargetAssetType == EWcwRadarAssetType::Texture2D)
	{
		if (!Context.TextureSpec.IsValid())
		{
			return false;
		}
		const FWcwResolvedTextureSpec& Spec = *Context.TextureSpec;
		if (TargetTextureGroups.Num() > 0 && !TargetTextureGroups.Contains(Spec.LODGroup))
		{
			return false;
		}
		if (TargetCompressionSettings.Num() > 0 && !TargetCompressionSettings.Contains(Spec.CompressionSettings))
		{
			return false;
		}
	}
	else if (TargetAssetType == EWcwRadarAssetType::StaticMesh)
	{
		if (!Context.StaticMeshSpec.IsValid())
		{
			return false;
		}
		const FWcwResolvedStaticMeshSpec& Spec = *Context.StaticMeshSpec;
		if (TargetStaticMeshLODGroups.Num() > 0 && !TargetStaticMeshLODGroups.Contains(Spec.LODGroup))
		{
			return false;
		}
		if (NaniteFilter == EWcwNaniteFilterMode::NaniteEnabledOnly && !Spec.bNaniteEnabled)
		{
			return false;
		}
		if (NaniteFilter == EWcwNaniteFilterMode::NonNaniteOnly && Spec.bNaniteEnabled)
		{
			return false;
		}
	}
	else if (TargetAssetType == EWcwRadarAssetType::SkeletalMesh)
	{
		if (!Context.SkeletalMeshSpec.IsValid())
		{
			return false;
		}
	}

	// Optional legacy / custom C++ selectors
	for (const TInstancedStruct<FWcwRadarSelectorBase>& SelStruct : Selectors)
	{
		if (const FWcwRadarSelectorBase* Selector = SelStruct.GetPtr<FWcwRadarSelectorBase>())
		{
			if (!Selector->Matches(Context))
			{
				return false;
			}
		}
	}

	return true;
}

void FWcwCookRadarRule::RebuildSummary()
{
	const FString StateTag = bEnabled ? TEXT("ON") : TEXT("OFF");
	const FString SevTag = WcwRuleSetInternal::SeverityShortLabel(DefaultSeverity);
	const FString TypeTag = WcwCookRadarUtils::AssetTypeToDisplayLabel(TargetAssetType);

	FString FolderDesc = FWcwCookRadarLocale::Pick(TEXT("全フォルダ"), TEXT("All Folders"));
	TArray<FString> ValidFolders;
	for (const FDirectoryPath& Dir : IncludeFolders)
	{
		if (!Dir.Path.IsEmpty())
		{
			ValidFolders.Add(Dir.Path);
		}
	}
	if (ValidFolders.Num() == 0)
	{
		for (const TInstancedStruct<FWcwRadarSelectorBase>& Sel : Selectors)
		{
			if (const FWcwRadarSelector_FolderAndName* LegacyFolder = Sel.GetPtr<FWcwRadarSelector_FolderAndName>())
			{
				for (const FDirectoryPath& Dir : LegacyFolder->IncludeFolders)
				{
					if (!Dir.Path.IsEmpty()) { ValidFolders.Add(Dir.Path); }
				}
			}
		}
	}
	if (ValidFolders.Num() == 1)
	{
		FolderDesc = ValidFolders[0];
	}
	else if (ValidFolders.Num() > 1)
	{
		FolderDesc = FString::Printf(TEXT("%s +%d"), *ValidFolders[0], ValidFolders.Num() - 1);
	}

	TArray<TEnumAsByte<TextureGroup>> EffectiveGroups = TargetTextureGroups;
	if (EffectiveGroups.Num() == 0)
	{
		for (const TInstancedStruct<FWcwRadarSelectorBase>& Sel : Selectors)
		{
			if (const FWcwRadarSelector_TextureAndPlatform* LegacyTex = Sel.GetPtr<FWcwRadarSelector_TextureAndPlatform>())
			{
				EffectiveGroups.Append(LegacyTex->AllowedLODGroups);
			}
		}
	}

	FString ScopeExtra;
	if (TargetAssetType == EWcwRadarAssetType::Texture2D && EffectiveGroups.Num() > 0)
	{
		const FString FirstGrp = FWcwTextureSpecResolver::GetTextureGroupDisplayName(EffectiveGroups[0]);
		ScopeExtra = (EffectiveGroups.Num() == 1)
			? FString::Printf(TEXT(" | Group:%s"), *FirstGrp)
			: FString::Printf(TEXT(" | Group:%s+%d"), *FirstGrp, EffectiveGroups.Num() - 1);
	}
	else if (TargetAssetType == EWcwRadarAssetType::StaticMesh && NaniteFilter != EWcwNaniteFilterMode::Any)
	{
		ScopeExtra = (NaniteFilter == EWcwNaniteFilterMode::NaniteEnabledOnly)
			? FWcwCookRadarLocale::Pick(TEXT(" | Naniteのみ"), TEXT(" | NaniteOnly"))
			: FWcwCookRadarLocale::Pick(TEXT(" | 非Naniteのみ"), TEXT(" | NonNaniteOnly"));
	}

	TArray<FString> CheckLabels;
	for (const TInstancedStruct<FWcwRadarEvaluatorBase>& Eval : Evaluators)
	{
		if (const FWcwRadarEvaluatorBase* Ptr = Eval.GetPtr<FWcwRadarEvaluatorBase>())
		{
			if (Ptr->bEnabled)
			{
				CheckLabels.Add(Ptr->GetShortCheckLabel());
			}
		}
	}
	const FString ChecksText = (CheckLabels.Num() > 0)
		? FString::Join(CheckLabels, TEXT(", "))
		: FWcwCookRadarLocale::Pick(TEXT("検査未設定"), TEXT("No Checks"));

	DisplaySummary = FString::Printf(
		TEXT("[%s][%s] %s (%s | %s%s) -> %s"),
		*StateTag,
		*SevTag,
		RuleName.IsEmpty() ? *RuleId.ToString() : *RuleName,
		*TypeTag,
		*FolderDesc,
		*ScopeExtra,
		*ChecksText);
}

FWcwCookRadarRule UWcwCookRadarRuleSet::MakePresetRule(EWcwRadarRulePreset Preset, int32 UniqueSuffixIndex)
{
	const FString Suffix = (UniqueSuffixIndex > 0) ? FString::Printf(TEXT("_%d"), UniqueSuffixIndex) : TEXT("");
	FWcwCookRadarRule Rule;

	switch (Preset)
	{
	case EWcwRadarRulePreset::UI_TextureStandard:
	{
		Rule.RuleId = FName(*(FString(TEXT("UI_TextureStandard")) + Suffix));
		Rule.RuleName = FWcwCookRadarLocale::Pick(TEXT("UIテクスチャ: Mip混入禁止・Downscale圧縮剥がれ・BC7移行提案"), TEXT("UI Texture: NoMips / CompressionDrop / BC7 Advisor"));
		Rule.DefaultSeverity = EWcwRadarSeverity::Error;
		Rule.TargetAssetType = EWcwRadarAssetType::Texture2D;
		Rule.TargetTextureGroups = { TEXTUREGROUP_UI };

		TInstancedStruct<FWcwRadarEvaluatorBase> EvalDrop;
		EvalDrop.InitializeAs<FWcwRadarEval_CompressionDrop>();
		Rule.Evaluators.Add(MoveTemp(EvalDrop));

		TInstancedStruct<FWcwRadarEvaluatorBase> EvalMip;
		EvalMip.InitializeAs<FWcwRadarEval_MipAndDownscale>();
		EvalMip.GetMutable<FWcwRadarEval_MipAndDownscale>().MipRequirement = EWcwMipRequirement::MustBeNoMips;
		EvalMip.GetMutable<FWcwRadarEval_MipAndDownscale>().bDetectDownscaleIgnoredByMips = true;
		EvalMip.GetMutable<FWcwRadarEval_MipAndDownscale>().SeverityOverride = EWcwRadarSeverity::Warning;
		Rule.Evaluators.Add(MoveTemp(EvalMip));

		TInstancedStruct<FWcwRadarEvaluatorBase> EvalBC7;
		EvalBC7.InitializeAs<FWcwRadarEval_FormatAndBC7>();
		EvalBC7.GetMutable<FWcwRadarEval_FormatAndBC7>().bSuggestBC7WhenMultipleOf4Maintained = true;
		EvalBC7.GetMutable<FWcwRadarEval_FormatAndBC7>().BC7SuggestionSeverity = EWcwRadarSeverity::Info;
		Rule.Evaluators.Add(MoveTemp(EvalBC7));
		break;
	}
	case EWcwRadarRulePreset::World3D_TextureAndAlpha:
	{
		Rule.RuleId = FName(*(FString(TEXT("World3D_TextureAndAlpha")) + Suffix));
		Rule.RuleName = FWcwCookRadarLocale::Pick(TEXT("3Dモデル用テクスチャ: Mip必須・圧縮剥がれ・無駄Alpha倍増検知"), TEXT("3D Texture: Mips / CompressionDrop / Unused Alpha"));
		Rule.DefaultSeverity = EWcwRadarSeverity::Warning;
		Rule.TargetAssetType = EWcwRadarAssetType::Texture2D;
		Rule.TargetTextureGroups = {
			TEXTUREGROUP_World,
			TEXTUREGROUP_WorldNormalMap,
			TEXTUREGROUP_WorldSpecular,
			TEXTUREGROUP_Character,
			TEXTUREGROUP_CharacterNormalMap,
			TEXTUREGROUP_CharacterSpecular,
			TEXTUREGROUP_Weapon,
			TEXTUREGROUP_WeaponNormalMap
		};

		TInstancedStruct<FWcwRadarEvaluatorBase> EvalDrop;
		EvalDrop.InitializeAs<FWcwRadarEval_CompressionDrop>();
		EvalDrop.GetMutable<FWcwRadarEval_CompressionDrop>().SeverityOverride = EWcwRadarSeverity::Error;
		Rule.Evaluators.Add(MoveTemp(EvalDrop));

		TInstancedStruct<FWcwRadarEvaluatorBase> EvalMip;
		EvalMip.InitializeAs<FWcwRadarEval_MipAndDownscale>();
		EvalMip.GetMutable<FWcwRadarEval_MipAndDownscale>().MipRequirement = EWcwMipRequirement::MustHaveMips;
		Rule.Evaluators.Add(MoveTemp(EvalMip));

		TInstancedStruct<FWcwRadarEvaluatorBase> EvalAlpha;
		EvalAlpha.InitializeAs<FWcwRadarEval_TextureGroupAndAlpha>();
		EvalAlpha.GetMutable<FWcwRadarEval_TextureGroupAndAlpha>().AlphaCheckMode = EWcwAlphaCheckMode::DetectConstantOrNearOpaqueDXT5;
		Rule.Evaluators.Add(MoveTemp(EvalAlpha));
		break;
	}
	case EWcwRadarRulePreset::Folder_TextureGroupPolicy:
	{
		Rule.RuleId = FName(*(FString(TEXT("Folder_UIGroupPolicy")) + Suffix));
		Rule.RuleName = FWcwCookRadarLocale::Pick(TEXT("フォルダ別Group縛り例: UIフォルダ内のTextureGroup設定漏れ検知"), TEXT("Folder TextureGroup Policy: UI Folder"));
		Rule.DefaultSeverity = EWcwRadarSeverity::Warning;
		Rule.TargetAssetType = EWcwRadarAssetType::Texture2D;
		FDirectoryPath SampleDir;
		SampleDir.Path = TEXT("/Game/UI");
		Rule.IncludeFolders.Add(SampleDir);

		TInstancedStruct<FWcwRadarEvaluatorBase> EvalGroup;
		EvalGroup.InitializeAs<FWcwRadarEval_TextureGroupAndAlpha>();
		EvalGroup.GetMutable<FWcwRadarEval_TextureGroupAndAlpha>().ExpectedTextureGroups = { TEXTUREGROUP_UI };
		EvalGroup.GetMutable<FWcwRadarEval_TextureGroupAndAlpha>().AlphaCheckMode = EWcwAlphaCheckMode::DoNotCheck;
		Rule.Evaluators.Add(MoveTemp(EvalGroup));
		break;
	}
	case EWcwRadarRulePreset::NormalMap_FormatSpec:
	{
		Rule.RuleId = FName(*(FString(TEXT("NormalMap_FormatPolicy")) + Suffix));
		Rule.RuleName = FWcwCookRadarLocale::Pick(TEXT("法線マップ: BC5 / ASTC 想定フォーマット逸脱チェック"), TEXT("NormalMap: BC5 / ASTC Format & Flat Normal"));
		Rule.DefaultSeverity = EWcwRadarSeverity::Warning;
		Rule.TargetAssetType = EWcwRadarAssetType::Texture2D;
		Rule.TargetTextureGroups = {
			TEXTUREGROUP_WorldNormalMap,
			TEXTUREGROUP_CharacterNormalMap,
			TEXTUREGROUP_WeaponNormalMap
		};

		TInstancedStruct<FWcwRadarEvaluatorBase> EvalFmt;
		EvalFmt.InitializeAs<FWcwRadarEval_FormatAndBC7>();
		EvalFmt.GetMutable<FWcwRadarEval_FormatAndBC7>().AllowedFormats = {
			EWcwCookedFormat::BC5,
			EWcwCookedFormat::ASTC_4x4,
			EWcwCookedFormat::ASTC_6x6
		};
		EvalFmt.GetMutable<FWcwRadarEval_FormatAndBC7>().bSuggestBC7WhenMultipleOf4Maintained = false;
		Rule.Evaluators.Add(MoveTemp(EvalFmt));
		break;
	}
	case EWcwRadarRulePreset::StaticMesh_EnvironmentStandard:
	{
		Rule.RuleId = FName(*(FString(TEXT("StaticMesh_StandardAudit")) + Suffix));
		Rule.RuleName = FWcwCookRadarLocale::Pick(TEXT("StaticMesh標準: 高ポリComplexCollision・Nanite矛盾・LOD漏れ・CPUAccess"), TEXT("StaticMesh Standard: Collision / Nanite / LOD / Lightmap"));
		Rule.DefaultSeverity = EWcwRadarSeverity::Warning;
		Rule.TargetAssetType = EWcwRadarAssetType::StaticMesh;

		TInstancedStruct<FWcwRadarEvaluatorBase> EvalColNanite;
		EvalColNanite.InitializeAs<FWcwRadarEval_StaticMeshCollisionAndNanite>();
		Rule.Evaluators.Add(MoveTemp(EvalColNanite));

		TInstancedStruct<FWcwRadarEvaluatorBase> EvalLodBuf;
		EvalLodBuf.InitializeAs<FWcwRadarEval_StaticMeshLodAndBuffers>();
		Rule.Evaluators.Add(MoveTemp(EvalLodBuf));

		TInstancedStruct<FWcwRadarEvaluatorBase> EvalLightmap;
		EvalLightmap.InitializeAs<FWcwRadarEval_StaticMeshLightmap>();
		Rule.Evaluators.Add(MoveTemp(EvalLightmap));
		break;
	}
	case EWcwRadarRulePreset::Material_HardwareAndCompile:
	{
		Rule.RuleId = FName(*(FString(TEXT("Material_StandardAudit")) + Suffix));
		Rule.RuleName = FWcwCookRadarLocale::Pick(TEXT("Material標準: MPC上限・VertexInterpolator・Sampler共有"), TEXT("Material Standard: Unique MPCs / VertexInterpolator / Samplers"));
		Rule.DefaultSeverity = EWcwRadarSeverity::Warning;
		Rule.TargetAssetType = EWcwRadarAssetType::Material;

		TInstancedStruct<FWcwRadarEvaluatorBase> EvalMat;
		EvalMat.InitializeAs<FWcwRadarEval_MaterialSpec>();
		Rule.Evaluators.Add(MoveTemp(EvalMat));
		break;
	}
	case EWcwRadarRulePreset::SkeletalMesh_CharacterStandard:
	default:
	{
		Rule.RuleId = FName(*(FString(TEXT("SkeletalMesh_StandardAudit")) + Suffix));
		Rule.RuleName = FWcwCookRadarLocale::Pick(TEXT("SkeletalMesh標準: 実効ポリゴン・LOD段数・スロット数・ボーン影響数"), TEXT("SkeletalMesh Standard: Polys / LODs / Slots / Bones"));
		Rule.DefaultSeverity = EWcwRadarSeverity::Warning;
		Rule.TargetAssetType = EWcwRadarAssetType::SkeletalMesh;

		TInstancedStruct<FWcwRadarEvaluatorBase> EvalSkel;
		EvalSkel.InitializeAs<FWcwRadarEval_SkeletalMeshSpec>();
		Rule.Evaluators.Add(MoveTemp(EvalSkel));
		break;
	}
	}

	Rule.RebuildSummary();
	return Rule;
}

void UWcwCookRadarRuleSet::AddSelectedPresetRule()
{
	const FScopedTransaction Transaction(LOCTEXT("AddSelectedPresetRule", "Add Cook Radar Preset Rule"));
	Modify();

	int32 SuffixIdx = 0;
	FWcwCookRadarRule Candidate = MakePresetRule(PresetToAdd, SuffixIdx);
	while (Rules.ContainsByPredicate([&Candidate](const FWcwCookRadarRule& Existing) { return Existing.RuleId == Candidate.RuleId; }))
	{
		++SuffixIdx;
		Candidate = MakePresetRule(PresetToAdd, SuffixIdx);
	}

	Rules.Add(MoveTemp(Candidate));
	MarkPackageDirty();
}

void UWcwCookRadarRuleSet::RunQuickPreview()
{
	FWcwRadarRunOptions Options;
	Options.RuleSet = this;
	Options.TargetPlatforms.Add(PreviewTargetPlatform.IsEmpty() ? TEXT("WindowsClient") : PreviewTargetPlatform);
	if (!PreviewScopeFolder.Path.IsEmpty())
	{
		Options.FolderFilters.Add(PreviewScopeFolder.Path);
		Options.bPreferCookedRegistry = false;
		Options.bWarnOnZeroMatchRules = false;
	}
	else if (const UWcwCookRadarSettings* Settings = GetDefault<UWcwCookRadarSettings>())
	{
		Options.bPreferCookedRegistry = Settings->bPreferCookedAssetRegistryWhenAvailable;
		Options.bWarnOnZeroMatchRules = Settings->bWarnOnZeroMatchRules;
	}

	FWcwRadarAuditReport Report;
	FWcwCookRadarEngine::RunAudit(Options, Report);
	FWcwCookRadarReporter::PublishToMessageLog(Report, /*bOpenMessageLogWindow=*/true);
}

void UWcwCookRadarRuleSet::ExportPreviewHtmlAndOpen()
{
	FWcwRadarRunOptions Options;
	Options.RuleSet = this;
	Options.TargetPlatforms.Add(PreviewTargetPlatform.IsEmpty() ? TEXT("WindowsClient") : PreviewTargetPlatform);
	if (!PreviewScopeFolder.Path.IsEmpty())
	{
		Options.FolderFilters.Add(PreviewScopeFolder.Path);
		Options.bPreferCookedRegistry = false;
		Options.bWarnOnZeroMatchRules = false;
	}
	else if (const UWcwCookRadarSettings* Settings = GetDefault<UWcwCookRadarSettings>())
	{
		Options.bPreferCookedRegistry = Settings->bPreferCookedAssetRegistryWhenAvailable;
		Options.bWarnOnZeroMatchRules = Settings->bWarnOnZeroMatchRules;
	}

	FWcwRadarAuditReport Report;
	FWcwCookRadarEngine::RunAudit(Options, Report);
	FWcwCookRadarReporter::PublishToMessageLog(Report, /*bOpenMessageLogWindow=*/true);

	FString HtmlPath;
	FString JsonPath;
	if (FWcwCookRadarReporter::SaveJsonAndHtmlReports(Report, HtmlPath, JsonPath))
	{
		FPlatformProcess::LaunchFileInDefaultExternalApplication(*HtmlPath);
	}
}

void UWcwCookRadarRuleSet::RegisterAsActiveRuleSet()
{
	UWcwCookRadarSettings* MutableSettings = GetMutableDefault<UWcwCookRadarSettings>();
	if (!MutableSettings)
	{
		return;
	}

	MutableSettings->ActiveRuleSet = TSoftObjectPtr<UWcwCookRadarRuleSet>(FSoftObjectPath(this));
	MutableSettings->SaveConfig();
	MutableSettings->TryUpdateDefaultConfigFile();

	FMessageLog RadarLog(FWcwCookRadarReporter::GetLogListingName());
	TSharedRef<FTokenizedMessage> Msg = FTokenizedMessage::Create(EMessageSeverity::Info);
	Msg->AddToken(FTextToken::Create(FText::FromString(FString::Printf(
		TEXT("[Quick Setup] Registered '%s' in Project Settings (WcwExpansion -> ActiveRuleSet) and saved DefaultEditor.ini."),
		*GetPathName()))));
	RadarLog.AddMessage(Msg);
	RadarLog.Open(EMessageSeverity::Info, /*bOpenEvenIfEmpty=*/true);
}

void UWcwCookRadarRuleSet::PopulateStarterRulesInternal()
{
	const TArray<EWcwRadarRulePreset> StarterPresets = {
		EWcwRadarRulePreset::UI_TextureStandard,
		EWcwRadarRulePreset::World3D_TextureAndAlpha,
		EWcwRadarRulePreset::NormalMap_FormatSpec,
		EWcwRadarRulePreset::StaticMesh_EnvironmentStandard,
		EWcwRadarRulePreset::SkeletalMesh_CharacterStandard,
		EWcwRadarRulePreset::Material_HardwareAndCompile
	};

	for (EWcwRadarRulePreset Preset : StarterPresets)
	{
		FWcwCookRadarRule Candidate = MakePresetRule(Preset, 0);
		const bool bAlreadyExists = Rules.ContainsByPredicate([&Candidate](const FWcwCookRadarRule& Existing)
		{
			return Existing.RuleId == Candidate.RuleId;
		});
		if (!bAlreadyExists)
		{
			Rules.Add(MoveTemp(Candidate));
		}
	}
	RefreshRuleSummaries();
}

void UWcwCookRadarRuleSet::PopulateDefaultSampleRules()
{
	if (Rules.Num() > 0)
	{
		const EAppReturnType::Type Choice = FMessageDialog::Open(
			EAppMsgType::YesNo,
			FText::FromString(FWcwCookRadarLocale::Pick(TEXT("既存のルールが存在します。未登録の標準スタータールールのみを追加しますか？（既存と同名のルールはスキップされます）"), TEXT("Existing rules found. Add only missing starter rules (skipping rules that already exist)?"))));
		if (Choice != EAppReturnType::Yes)
		{
			return;
		}
	}

	const FScopedTransaction Transaction(LOCTEXT("PopulateDefaultSampleRules", "Populate Default Cook Radar Rules"));
	Modify();
	PopulateStarterRulesInternal();
	MarkPackageDirty();
}

void UWcwCookRadarRuleSet::DeduplicateStarterRules()
{
	static const TCHAR* KnownStarterBases[] = {
		TEXT("UI_TextureStandard"),
		TEXT("World3D_TextureAndAlpha"),
		TEXT("Folder_UIGroupPolicy"),
		TEXT("NormalMap_FormatPolicy"),
		TEXT("StaticMesh_StandardAudit"),
		TEXT("SkeletalMesh_StandardAudit"),
		TEXT("Material_StandardAudit")
	};

	auto StripNumericSuffix = [](const FString& InId) -> FString
	{
		int32 UnderscoreIdx = INDEX_NONE;
		if (InId.FindLastChar(TEXT('_'), UnderscoreIdx) && UnderscoreIdx > 0 && UnderscoreIdx + 1 < InId.Len())
		{
			const FString Tail = InId.Mid(UnderscoreIdx + 1);
			if (Tail.IsNumeric())
			{
				return InId.Left(UnderscoreIdx);
			}
		}
		return InId;
	};

	TSet<FString> SeenBaseIds;
	TArray<FWcwCookRadarRule> Cleaned;
	Cleaned.Reserve(Rules.Num());
	int32 RemovedCount = 0;

	for (const FWcwCookRadarRule& Rule : Rules)
	{
		const FString IdStr = Rule.RuleId.ToString();
		const FString BaseStr = StripNumericSuffix(IdStr);
		bool bIsKnownStarter = false;
		for (const TCHAR* KnownBase : KnownStarterBases)
		{
			if (BaseStr.Equals(KnownBase, ESearchCase::IgnoreCase))
			{
				bIsKnownStarter = true;
				break;
			}
		}

		if (bIsKnownStarter)
		{
			if (SeenBaseIds.Contains(BaseStr))
			{
				++RemovedCount;
				continue;
			}
			SeenBaseIds.Add(BaseStr);
		}
		Cleaned.Add(Rule);
	}

	if (RemovedCount > 0)
	{
		const FScopedTransaction Transaction(LOCTEXT("DeduplicateStarterRules", "Deduplicate Starter Cook Radar Rules"));
		Modify();
		Rules = MoveTemp(Cleaned);
		RefreshRuleSummaries();
		MarkPackageDirty();
	}

	const FString DoneMsg = FWcwCookRadarLocale::IsJapanese()
		? FString::Printf(TEXT("重複していたスタータールール %d 件を整理しました。(残り %d 件)"), RemovedCount, Rules.Num())
		: FString::Printf(TEXT("Removed %d duplicate starter rules. (%d rules remaining)"), RemovedCount, Rules.Num());
	FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(DoneMsg));
}

UWcwCookRadarRuleSet* UWcwCookRadarRuleSet::ExecuteQuickSetup(bool bOpenAssetEditor, bool bShowNotificationLog)
{
	const FString PackageName = TEXT("/Game/WcwCookRadar/DA_WcwCookRadar_DefaultRules");
	const FString AssetName = TEXT("DA_WcwCookRadar_DefaultRules");
	const FString FullObjectPath = PackageName + TEXT(".") + AssetName;

	UWcwCookRadarRuleSet* RuleSet = Cast<UWcwCookRadarRuleSet>(FSoftObjectPath(FullObjectPath).TryLoad());
	bool bCreatedNew = false;

	if (!RuleSet)
	{
		UPackage* Package = CreatePackage(*PackageName);
		if (!Package)
		{
			return nullptr;
		}
		Package->FullyLoad();

		RuleSet = NewObject<UWcwCookRadarRuleSet>(
			Package,
			*AssetName,
			RF_Public | RF_Standalone | RF_Transactional);
		if (!RuleSet)
		{
			return nullptr;
		}

		RuleSet->PopulateStarterRulesInternal();
		FAssetRegistryModule::AssetCreated(RuleSet);
		Package->MarkPackageDirty();

		TArray<UPackage*> PackagesToSave;
		PackagesToSave.Add(Package);
		UEditorLoadingAndSavingUtils::SavePackages(PackagesToSave, /*bOnlyDirty=*/false);
		bCreatedNew = true;
	}
	else if (RuleSet->Rules.Num() == 0)
	{
		RuleSet->Modify();
		RuleSet->PopulateStarterRulesInternal();
		RuleSet->MarkPackageDirty();
		if (UPackage* ExistingPkg = RuleSet->GetOutermost())
		{
			TArray<UPackage*> PackagesToSave;
			PackagesToSave.Add(ExistingPkg);
			UEditorLoadingAndSavingUtils::SavePackages(PackagesToSave, /*bOnlyDirty=*/false);
		}
	}

	if (UWcwCookRadarSettings* MutableSettings = GetMutableDefault<UWcwCookRadarSettings>())
	{
		MutableSettings->ActiveRuleSet = TSoftObjectPtr<UWcwCookRadarRuleSet>(FSoftObjectPath(RuleSet));
		MutableSettings->SaveConfig();
		MutableSettings->TryUpdateDefaultConfigFile();
	}

	if (bOpenAssetEditor && !IsRunningCommandlet())
	{
		FWcwCookRadarReporter::JumpToAssetInEditor(RuleSet->GetPathName(), /*bOpenAssetEditor=*/true);
	}

	if (bShowNotificationLog && !IsRunningCommandlet())
	{
		FMessageLog RadarLog(FWcwCookRadarReporter::GetLogListingName());
		TSharedRef<FTokenizedMessage> Msg = FTokenizedMessage::Create(EMessageSeverity::Info);
		FWcwCookRadarReporter::AppendAssetNavigationTokens(Msg, RuleSet->GetPathName(), AssetName);
		Msg->AddToken(FTextToken::Create(FText::FromString(FString::Printf(
			TEXT(" [Quick Setup Complete] %s (%s) registered in Project Settings (ActiveRuleSet). Ready to audit!"),
			*PackageName,
			bCreatedNew ? TEXT("Created with 6 starter rules") : TEXT("Relinked")))));
		RadarLog.AddMessage(Msg);
		RadarLog.Open(EMessageSeverity::Info, /*bOpenEvenIfEmpty=*/true);
	}

	return RuleSet;
}

void UWcwCookRadarRuleSet::RefreshRuleSummaries()
{
	for (FWcwCookRadarRule& Rule : Rules)
	{
		Rule.RebuildSummary();
	}
}

void UWcwCookRadarRuleSet::PostLoad()
{
	Super::PostLoad();
	RefreshRuleSummaries();
}

void UWcwCookRadarRuleSet::GatherResolvedExceptions(TArray<FWcwCookRadarExceptionEntry>& OutExceptions) const
{
	OutExceptions.Reset();
	TSet<const UWcwCookRadarRuleSet*> Visited;
	TFunction<void(const UWcwCookRadarRuleSet*)> Collect = [&](const UWcwCookRadarRuleSet* Current)
	{
		if (!Current || Visited.Contains(Current))
		{
			return;
		}
		Visited.Add(Current);
		for (const TSoftObjectPtr<UWcwCookRadarRuleSet>& ParentPtr : Current->ParentRuleSets)
		{
			if (const UWcwCookRadarRuleSet* Parent = ParentPtr.LoadSynchronous())
			{
				Collect(Parent);
			}
		}
		OutExceptions.Append(Current->Exceptions);
	};
	Collect(this);
}

void UWcwCookRadarRuleSet::GatherEffectiveRules(TArray<FWcwCookRadarRule>& OutRules) const
{
	OutRules.Reset();
	TSet<const UWcwCookRadarRuleSet*> Visited;
	TSet<FName> EmptyDisabled;
	GatherEffectiveRulesRecursive(OutRules, Visited, EmptyDisabled);
}

void UWcwCookRadarRuleSet::GatherEffectiveRulesRecursive(
	TArray<FWcwCookRadarRule>& OutRules,
	TSet<const UWcwCookRadarRuleSet*>& Visited,
	const TSet<FName>& AccumulatedDisabledIds) const
{
	if (Visited.Contains(this))
	{
		return;
	}
	Visited.Add(this);

	TSet<FName> CombinedDisabled = AccumulatedDisabledIds;
	CombinedDisabled.Append(DisabledParentRuleIds);

	for (const TObjectPtr<UWcwCookRadarRuleSet>& Parent : ParentRuleSets)
	{
		if (Parent)
		{
			Parent->GatherEffectiveRulesRecursive(OutRules, Visited, CombinedDisabled);
		}
	}

	for (const FWcwCookRadarRule& LocalRule : Rules)
	{
		if (AccumulatedDisabledIds.Contains(LocalRule.RuleId))
		{
			continue;
		}

		int32 ExistingIdx = INDEX_NONE;
		if (!LocalRule.RuleId.IsNone())
		{
			ExistingIdx = OutRules.IndexOfByPredicate([&LocalRule](const FWcwCookRadarRule& Item)
			{
				return Item.RuleId == LocalRule.RuleId;
			});
		}

		if (ExistingIdx != INDEX_NONE)
		{
			if (LocalRule.bEnabled)
			{
				OutRules[ExistingIdx] = LocalRule;
				OutRules[ExistingIdx].RebuildSummary();
			}
			else
			{
				OutRules.RemoveAt(ExistingIdx);
			}
		}
		else if (LocalRule.bEnabled)
		{
			FWcwCookRadarRule Added = LocalRule;
			Added.RebuildSummary();
			OutRules.Add(MoveTemp(Added));
		}
	}
}

#if WITH_EDITOR
void UWcwCookRadarRuleSet::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	RefreshRuleSummaries();
}

void UWcwCookRadarRuleSet::PostEditChangeChainProperty(FPropertyChangedChainEvent& PropertyChangedEvent)
{
	Super::PostEditChangeChainProperty(PropertyChangedEvent);
	RefreshRuleSummaries();
}

EDataValidationResult UWcwCookRadarRuleSet::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	TSet<FName> SeenIds;

	for (int32 Idx = 0; Idx < Rules.Num(); ++Idx)
	{
		const FWcwCookRadarRule& Rule = Rules[Idx];
		if (Rule.RuleId.IsNone())
		{
			Context.AddWarning(FText::Format(
				LOCTEXT("MissingRuleId", "Rules[{0}] ('{1}') has an empty RuleId."),
				FText::AsNumber(Idx),
				FText::FromString(Rule.RuleName)));
		}
		else if (SeenIds.Contains(Rule.RuleId))
		{
			Context.AddError(FText::Format(
				LOCTEXT("DuplicateRuleId", "Duplicate RuleId '{0}' found in RuleSet."),
				FText::FromName(Rule.RuleId)));
			Result = EDataValidationResult::Invalid;
		}
		else
		{
			SeenIds.Add(Rule.RuleId);
		}

		for (const FDirectoryPath& Dir : Rule.IncludeFolders)
		{
			if (!Dir.Path.IsEmpty() && !Dir.Path.StartsWith(TEXT("/")))
			{
				Context.AddError(FText::Format(
					LOCTEXT("InvalidIncludeDir", "Rule '{0}' IncludeFolder '{1}' must start with '/Game/...'.") ,
					FText::FromString(Rule.RuleName),
					FText::FromString(Dir.Path)));
				Result = EDataValidationResult::Invalid;
			}
		}

		if (Rule.bEnabled && Rule.Evaluators.Num() == 0)
		{
			Context.AddWarning(FText::Format(
				LOCTEXT("NoEvaluators", "Rule '{0}' is enabled but has 0 Evaluators."),
				FText::FromString(Rule.RuleName)));
		}

		TArray<FString> ConfigErrors;
		for (const TInstancedStruct<FWcwRadarSelectorBase>& Sel : Rule.Selectors)
		{
			if (const FWcwRadarSelectorBase* Ptr = Sel.GetPtr<FWcwRadarSelectorBase>())
			{
				Ptr->ValidateRuleConfig(ConfigErrors);
			}
		}
		for (const TInstancedStruct<FWcwRadarEvaluatorBase>& Eval : Rule.Evaluators)
		{
			if (const FWcwRadarEvaluatorBase* Ptr = Eval.GetPtr<FWcwRadarEvaluatorBase>())
			{
				if (Ptr->bEnabled && Ptr->GetSupportedAssetType() != Rule.TargetAssetType)
				{
					Context.AddWarning(FText::Format(
						LOCTEXT("MismatchedEvaluatorType", "Rule '{0}' targets {1}, but evaluator '{3}' is for {2}."),
						FText::FromString(Rule.RuleName),
						FText::FromString(WcwCookRadarUtils::AssetTypeToDisplayLabel(Rule.TargetAssetType)),
						FText::FromString(WcwCookRadarUtils::AssetTypeToDisplayLabel(Ptr->GetSupportedAssetType())),
						FText::FromString(Ptr->GetShortCheckLabel())));
				}
				Ptr->ValidateRuleConfig(ConfigErrors);
			}
		}
		for (const FString& Err : ConfigErrors)
		{
			Context.AddError(FText::FromString(Err));
			Result = EDataValidationResult::Invalid;
		}
	}

	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
