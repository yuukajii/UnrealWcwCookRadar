// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#pragma once

#include "CoreMinimal.h"
#include "WcwCookRadarTypes.h"

class UWcwCookRadarRuleSet;

struct WCWCOOKRADAREDITOR_API FWcwRadarRunOptions
{
	const UWcwCookRadarRuleSet* RuleSet = nullptr;
	TArray<FString> TargetPlatforms;
	TArray<FString> FolderFilters;
	TArray<FAssetData> ExplicitAssets;
	bool bPreferCookedRegistry = true;
	bool bWarnOnZeroMatchRules = true;
	bool bOfferQuickSetupIfRuleSetMissing = false;
};

class WCWCOOKRADAREDITOR_API FWcwCookRadarEngine
{
public:
	static bool RunAudit(const FWcwRadarRunOptions& Options, FWcwRadarAuditReport& OutReport);
	static void InspectAssetsAcrossPlatforms(const TArray<FAssetData>& Assets, bool bOpenMessageLog = true);
	static bool TryFindCookedAssetRegistryPath(const FString& PlatformName, FString& OutBinPath);
};
