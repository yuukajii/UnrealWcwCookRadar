// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#include "WcwCookRadarSettings.h"
#include "Misc/Paths.h"

UWcwCookRadarSettings::UWcwCookRadarSettings()
{
	CategoryName = TEXT("WcwExpansion");
	SectionName = TEXT("WcwCookRadarSettings");
}

FString UWcwCookRadarSettings::GetResolvedReportDirectory() const
{
	const FString SubDir = ReportRelativeDirectory.IsEmpty() ? TEXT("CookRadarReports") : ReportRelativeDirectory;
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / SubDir);
}
