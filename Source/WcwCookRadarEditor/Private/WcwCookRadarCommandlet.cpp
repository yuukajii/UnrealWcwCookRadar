// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#include "WcwCookRadarCommandlet.h"
#include "Misc/Parse.h"
#include "WcwCookRadarEngine.h"
#include "WcwCookRadarLocale.h"
#include "WcwCookRadarReporter.h"
#include "WcwCookRadarRuleSet.h"
#include "WcwCookRadarSettings.h"

UWcwCookRadarCommandlet::UWcwCookRadarCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UWcwCookRadarCommandlet::Main(const FString& Params)
{
	const UWcwCookRadarSettings* Settings = GetDefault<UWcwCookRadarSettings>();
	if (Settings && !Settings->bEnableCookRadar)
	{
		UE_LOG(LogWcwCookRadar, Display, TEXT("WCW Cook Radar disabled in WcwExpansion settings. Exiting 0."));
		return 0;
	}

	FString LangArg;
	if (FParse::Value(*Params, TEXT("Lang="), LangArg) || FParse::Value(*Params, TEXT("Culture="), LangArg))
	{
		if (LangArg.StartsWith(TEXT("en"), ESearchCase::IgnoreCase))
		{
			FWcwCookRadarLocale::SetCommandletLanguageOverride(EWcwRadarLanguage::English);
		}
		else if (LangArg.StartsWith(TEXT("ja"), ESearchCase::IgnoreCase))
		{
			FWcwCookRadarLocale::SetCommandletLanguageOverride(EWcwRadarLanguage::Japanese);
		}
	}

	FWcwRadarRunOptions Options;
	Options.bPreferCookedRegistry = FParse::Param(*Params, TEXT("UseCookedRegistry"))
		|| (Settings && Settings->bPreferCookedAssetRegistryWhenAvailable && !FParse::Param(*Params, TEXT("FullScan")));

	FString RuleSetOverridePath;
	if (FParse::Value(*Params, TEXT("RuleSet="), RuleSetOverridePath) && !RuleSetOverridePath.IsEmpty())
	{
		Options.RuleSet = Cast<UWcwCookRadarRuleSet>(FSoftObjectPath(RuleSetOverridePath).TryLoad());
	}

	FString TargetPlatformArg;
	if (FParse::Value(*Params, TEXT("TargetPlatform="), TargetPlatformArg) && !TargetPlatformArg.IsEmpty())
	{
		TargetPlatformArg.ParseIntoArray(Options.TargetPlatforms, TEXT("+"), /*InCullEmpty=*/true);
	}

	FString FolderArg;
	if (FParse::Value(*Params, TEXT("Folder="), FolderArg) && !FolderArg.IsEmpty())
	{
		Options.FolderFilters.Add(FolderArg);
	}

	FWcwRadarAuditReport Report;
	if (!FWcwCookRadarEngine::RunAudit(Options, Report))
	{
		UE_LOG(LogWcwCookRadar, Warning, TEXT("WCW Cook Radar did not execute (check ActiveRuleSet in Project Settings or -RuleSet= argument)."));
		return 0;
	}

	FString HtmlPath;
	FString JsonPath;
	FWcwCookRadarReporter::SaveJsonAndHtmlReports(Report, HtmlPath, JsonPath);

	UE_LOG(LogWcwCookRadar, Display,
		TEXT("WCW Cook Radar v%s finished: Scanned=%d (Tex:%d/SM:%d/SKM:%d/Mat:%d | Loaded:%d / ZeroLoadPruned:%d) | Errors=%d | Warnings=%d | Info=%d | ReclaimableMemory=%.2f MB | HTML='%s'"),
		WCW_COOK_RADAR_VERSION_TEXT,
		Report.TotalAssetsScanned,
		Report.ScannedTextureCount,
		Report.ScannedStaticMeshCount,
		Report.ScannedSkeletalMeshCount,
		Report.ScannedMaterialCount,
		Report.DirectLoadedAssetCount,
		Report.ZeroLoadPrunedAssetCount,
		Report.ErrorCount,
		Report.WarningCount,
		Report.InfoCount,
		Report.TotalEstimatedSavedBytes / (1024.0 * 1024.0),
		*HtmlPath);

	const bool bStrict = FParse::Param(*Params, TEXT("Strict")) || (Settings && Settings->bFailCommandletOnError);
	if (bStrict && Report.ErrorCount > 0)
	{
		UE_LOG(LogWcwCookRadar, Error, TEXT("WCW Cook Radar Strict Gate failed with %d error(s)."), Report.ErrorCount);
		return 1;
	}

	return 0;
}
