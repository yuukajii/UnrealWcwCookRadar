// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WcwCookRadarTypes.h"
#include "WcwCookRadarSettings.generated.h"

class UWcwCookRadarRuleSet;

UCLASS(Config = Editor, DefaultConfig, meta = (DisplayName = "WCW Cook Radar"))
class WCWCOOKRADAREDITOR_API UWcwCookRadarSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UWcwCookRadarSettings();

	virtual FName GetCategoryName() const override { return TEXT("WcwExpansion"); }

	UPROPERTY(Config, EditAnywhere, Category = "General")
	bool bEnableCookRadar = true;

	UPROPERTY(Config, EditAnywhere, Category = "Localization")
	EWcwRadarLanguage Language = EWcwRadarLanguage::Auto;

	UPROPERTY(Config, EditAnywhere, Category = "Scope")
	EWcwRadarCookScopeMode CookScopeMode = EWcwRadarCookScopeMode::AllProjectContent;

	UPROPERTY(Config, EditAnywhere, Category = "Rules")
	TSoftObjectPtr<UWcwCookRadarRuleSet> ActiveRuleSet;

	UPROPERTY(Config, EditAnywhere, Category = "Targets",
		meta = (GetOptions = "WcwCookRadarEditor.WcwCookRadarOptionLibrary.GetTargetPlatformOptions"))
	TArray<FString> DefaultTargetPlatforms;

	UPROPERTY(Config, EditAnywhere, Category = "Targets")
	bool bPreferCookedAssetRegistryWhenAvailable = true;

	/**
	 * 2-Stage Selective Load (Zero Accuracy Loss):
	 * Stage 1 evaluates folder/name filters and conservative AssetRegistry tags on unloaded assets to skip
	 * GetAsset() when no active rule can match, and loads matched assets at most once across all target platforms.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Performance")
	bool bSelectiveLoadPruneUnmatchedAssets = true;

	UPROPERTY(Config, EditAnywhere, Category = "Verification")
	bool bWarnOnZeroMatchRules = true;

	UPROPERTY(Config, EditAnywhere, Category = "Build Gate")
	bool bFailCommandletOnError = false;

	UPROPERTY(Config, EditAnywhere, Category = "Report")
	bool bAutoOpenHtmlReportInEditor = true;

	UPROPERTY(Config, EditAnywhere, Category = "Report")
	FString ReportRelativeDirectory = TEXT("CookRadarReports");

	FString GetResolvedReportDirectory() const;
};
