// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/EngineTypes.h"
#include "WcwCookRadarRuleFragments.h"
#include "WcwCookRadarRuleSet.generated.h"

USTRUCT()
struct WCWCOOKRADAREDITOR_API FWcwCookRadarRule
{
	GENERATED_BODY()

	/** Auto-generated 1-line summary shown on collapsed array headers so rules are readable at a glance. */
	UPROPERTY(VisibleAnywhere, Category = "01_Rule")
	FString DisplaySummary;

	UPROPERTY(EditAnywhere, Category = "01_Rule")
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, Category = "01_Rule")
	FName RuleId = TEXT("UI_TextureStandard");

	UPROPERTY(EditAnywhere, Category = "01_Rule")
	FString RuleName = TEXT("UI Texture Standard Audit");

	UPROPERTY(EditAnywhere, Category = "01_Rule")
	EWcwRadarSeverity DefaultSeverity = EWcwRadarSeverity::Warning;

	// --- Flattened Direct Target Filters (No nested Selector InstancedStruct required!) ---

	/** Which asset class this rule targets. Controls which filter fields appear below. */
	UPROPERTY(EditAnywhere, Category = "02_TargetFilter")
	EWcwRadarAssetType TargetAssetType = EWcwRadarAssetType::Texture2D;

	/** Target folders via [...] tree picker (leave empty to target all cooked /Game/ folders). */
	UPROPERTY(EditAnywhere, Category = "02_TargetFilter", meta = (ContentDir))
	TArray<FDirectoryPath> IncludeFolders;

	/** Excluded folders via [...] tree picker. */
	UPROPERTY(EditAnywhere, Category = "02_TargetFilter", meta = (ContentDir))
	TArray<FDirectoryPath> ExcludeFolders;

	/** Optional asset name prefix/suffix/regex filter. */
	UPROPERTY(EditAnywhere, Category = "02_TargetFilter")
	EWcwNameMatchMode NameMatchMode = EWcwNameMatchMode::Any;

	UPROPERTY(EditAnywhere, Category = "02_TargetFilter",
		meta = (EditCondition = "NameMatchMode != EWcwNameMatchMode::Any", EditConditionHides))
	FString NamePattern;

	/** Target platforms (leave empty to run on all audited platforms). */
	UPROPERTY(EditAnywhere, Category = "02_TargetFilter",
		meta = (GetOptions = "WcwCookRadarEditor.WcwCookRadarOptionLibrary.GetTargetPlatformOptions"))
	TArray<FString> TargetPlatforms;

	/** [Texture2D Only] Direct TextureGroup filter (leave empty to match any TextureGroup). */
	UPROPERTY(EditAnywhere, Category = "02_TargetFilter",
		meta = (EditCondition = "TargetAssetType == EWcwRadarAssetType::Texture2D", EditConditionHides))
	TArray<TEnumAsByte<TextureGroup>> TargetTextureGroups;

	/** [Texture2D Only] Optional CompressionSettings filter (leave empty to match any CompressionSettings). */
	UPROPERTY(EditAnywhere, Category = "02_TargetFilter",
		meta = (EditCondition = "TargetAssetType == EWcwRadarAssetType::Texture2D", EditConditionHides))
	TArray<TEnumAsByte<TextureCompressionSettings>> TargetCompressionSettings;

	/** [StaticMesh Only] Optional StaticMesh LODGroup filter (leave empty to match any LODGroup). */
	UPROPERTY(EditAnywhere, Category = "02_TargetFilter",
		meta = (EditCondition = "TargetAssetType == EWcwRadarAssetType::StaticMesh", EditConditionHides,
			GetOptions = "WcwCookRadarEditor.WcwCookRadarOptionLibrary.GetStaticMeshLODGroupOptions"))
	TArray<FName> TargetStaticMeshLODGroups;

	/** [StaticMesh Only] Filter by Nanite enabled/disabled state. */
	UPROPERTY(EditAnywhere, Category = "02_TargetFilter",
		meta = (EditCondition = "TargetAssetType == EWcwRadarAssetType::StaticMesh", EditConditionHides))
	EWcwNaniteFilterMode NaniteFilter = EWcwNaniteFilterMode::Any;

	/** Optional advanced custom C++ selector blocks (kept for backward compatibility and power users). */
	UPROPERTY(EditAnywhere, Category = "02_TargetFilter", AdvancedDisplay, meta = (ExcludeBaseStruct))
	TArray<TInstancedStruct<FWcwRadarSelectorBase>> Selectors;

	// --- Inspection Blocks ---

	/** Select one or more inspection blocks ([Tex] / [StaticMesh] / [SkeletalMesh]) to run on matched assets. */
	UPROPERTY(EditAnywhere, Category = "03_Checks", meta = (ExcludeBaseStruct))
	TArray<TInstancedStruct<FWcwRadarEvaluatorBase>> Evaluators;

	bool MayMatchPreLoad(const FAssetData& AssetData, EWcwRadarAssetType AssetType, const FString& PlatformName, bool bAllowTagPruning) const;
	bool MatchesAsset(const FWcwRadarAssetContext& Context) const;
	void RebuildSummary();
};

USTRUCT()
struct WCWCOOKRADAREDITOR_API FWcwCookRadarExceptionEntry
{
	GENERATED_BODY()

	/** Asset to exempt from audit findings. */
	UPROPERTY(EditAnywhere, Category = "Exception")
	FSoftObjectPath AssetPath;

	/** Optional specific RuleId to exempt (None = exempt from all rules). */
	UPROPERTY(EditAnywhere, Category = "Exception")
	FName RuleId = NAME_None;

	/** Reason / approval note for keeping this exception. */
	UPROPERTY(EditAnywhere, Category = "Exception")
	FString Reason;
};

UCLASS()
class WCWCOOKRADAREDITOR_API UWcwCookRadarRuleSet : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Select a ready-made rule template and click AddSelectedPresetRule below to append it in 1 click. */
	UPROPERTY(EditAnywhere, Transient, Category = "00_QuickActions")
	EWcwRadarRulePreset PresetToAdd = EWcwRadarRulePreset::UI_TextureStandard;

	UFUNCTION(CallInEditor, Category = "00_QuickActions")
	void AddSelectedPresetRule();

	UPROPERTY(EditAnywhere, Transient, Category = "00_QuickActions",
		meta = (GetOptions = "WcwCookRadarEditor.WcwCookRadarOptionLibrary.GetTargetPlatformOptions"))
	FString PreviewTargetPlatform = TEXT("WindowsClient");

	UPROPERTY(EditAnywhere, Transient, Category = "00_QuickActions", meta = (ContentDir))
	FDirectoryPath PreviewScopeFolder;

	UFUNCTION(CallInEditor, Category = "00_QuickActions")
	void RunQuickPreview();

	UFUNCTION(CallInEditor, Category = "00_QuickActions")
	void ExportPreviewHtmlAndOpen();

	/** Registers this DataAsset into Project Settings -> WcwExpansion -> ActiveRuleSet and saves DefaultEditor.ini. */
	UFUNCTION(CallInEditor, Category = "00_QuickActions")
	void RegisterAsActiveRuleSet();

	/** Adds missing recommended starter rules (UI Texture, 3D Texture, NormalMap, StaticMesh, SkeletalMesh, Material). */
	UFUNCTION(CallInEditor, Category = "00_QuickActions")
	void PopulateDefaultSampleRules();

	/** Removes duplicate starter rules (e.g. *_1, *_2) and keeps one copy per base rule. */
	UFUNCTION(CallInEditor, Category = "00_QuickActions")
	void DeduplicateStarterRules();

	UPROPERTY(EditAnywhere, Category = "Inheritance")
	TArray<TObjectPtr<UWcwCookRadarRuleSet>> ParentRuleSets;

	UPROPERTY(EditAnywhere, Category = "Inheritance")
	TSet<FName> DisabledParentRuleIds;

	UPROPERTY(EditAnywhere, Category = "Rules", meta = (TitleProperty = "DisplaySummary"))
	TArray<FWcwCookRadarRule> Rules;

	/** Per-asset allowlist with reason notes (exempts matching assets from Findings and CI error gates). */
	UPROPERTY(EditAnywhere, Category = "Exceptions")
	TArray<FWcwCookRadarExceptionEntry> Exceptions;

	void GatherEffectiveRules(TArray<FWcwCookRadarRule>& OutRules) const;
	void GatherResolvedExceptions(TArray<FWcwCookRadarExceptionEntry>& OutExceptions) const;
	void RefreshRuleSummaries();
	void PopulateStarterRulesInternal();

	static FWcwCookRadarRule MakePresetRule(EWcwRadarRulePreset Preset, int32 UniqueSuffixIndex = 0);

	/**
	 * 1-Click Onboarding: Creates /Game/WcwCookRadar/DA_WcwCookRadar_DefaultRules (if missing),
	 * populates starter rules, saves package, registers ActiveRuleSet in Project Settings, and opens the editor.
	 */
	static UWcwCookRadarRuleSet* ExecuteQuickSetup(bool bOpenAssetEditor = true, bool bShowNotificationLog = true);

	virtual void PostLoad() override;

	virtual bool NeedsLoadForClient() const override { return false; }
	virtual bool NeedsLoadForServer() const override { return false; }
	virtual bool NeedsLoadForEditorGame() const override { return false; }

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
	virtual void PostEditChangeChainProperty(FPropertyChangedChainEvent& PropertyChangedEvent) override;
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

private:
	void GatherEffectiveRulesRecursive(
		TArray<FWcwCookRadarRule>& OutRules,
		TSet<const UWcwCookRadarRuleSet*>& Visited,
		const TSet<FName>& AccumulatedDisabledIds) const;
};
