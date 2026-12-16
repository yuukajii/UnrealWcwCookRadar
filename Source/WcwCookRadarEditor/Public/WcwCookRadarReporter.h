// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#pragma once

#include "CoreMinimal.h"
#include "Logging/TokenizedMessage.h"
#include "WcwCookRadarTypes.h"

class WCWCOOKRADAREDITOR_API FWcwCookRadarReporter
{
public:
	static FName GetLogListingName() { return TEXT("WcwCookRadar"); }

	static bool JumpToAssetInEditor(const FString& AssetObjectPath, bool bOpenAssetEditor = true);

	static void AppendAssetNavigationTokens(
		TSharedRef<FTokenizedMessage>& InOutMessage,
		const FString& AssetObjectPath,
		const FString& ShortDisplayName);

	static void PublishToMessageLog(const FWcwRadarAuditReport& Report, bool bOpenMessageLogWindow = true);

	static bool SaveJsonAndHtmlReports(
		const FWcwRadarAuditReport& Report,
		FString& OutHtmlFilePath,
		FString& OutJsonFilePath);

	static bool LoadJsonReportIntoMessageLog(const FString& JsonFilePath, bool bOpenMessageLogWindow = true);

	static FString GetLatestJsonReportPath();
	static FString GetLatestHtmlReportPath();
};
