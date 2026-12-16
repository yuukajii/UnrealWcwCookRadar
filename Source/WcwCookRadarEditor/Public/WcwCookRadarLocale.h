// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#pragma once

#include "CoreMinimal.h"
#include "WcwCookRadarTypes.h"

class WCWCOOKRADAREDITOR_API FWcwCookRadarLocale
{
public:
	static void SetCommandletLanguageOverride(EWcwRadarLanguage InOverride);
	static EWcwRadarLanguage GetEffectiveLanguage();
	static bool IsJapanese();
	static FString GetEffectiveLanguageCode();

	static FString Pick(const TCHAR* JaText, const TCHAR* EnText);
	static FString Pick(const FString& JaText, const FString& EnText);

	static void SetFindingText(
		FWcwRadarFinding& InOutFinding,
		const FString& JaSummary,
		const FString& EnSummary,
		const FString& JaAction,
		const FString& EnAction);
};
