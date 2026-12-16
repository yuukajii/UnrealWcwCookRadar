// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#include "WcwCookRadarLocale.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "WcwCookRadarSettings.h"

namespace WcwLocaleInternal
{
	static EWcwRadarLanguage GCommandletOverride = EWcwRadarLanguage::Auto;
}

void FWcwCookRadarLocale::SetCommandletLanguageOverride(EWcwRadarLanguage InOverride)
{
	WcwLocaleInternal::GCommandletOverride = InOverride;
}

EWcwRadarLanguage FWcwCookRadarLocale::GetEffectiveLanguage()
{
	if (WcwLocaleInternal::GCommandletOverride != EWcwRadarLanguage::Auto)
	{
		return WcwLocaleInternal::GCommandletOverride;
	}

	if (const UWcwCookRadarSettings* Settings = GetDefault<UWcwCookRadarSettings>())
	{
		if (Settings->Language != EWcwRadarLanguage::Auto)
		{
			return Settings->Language;
		}
	}

	const FString CultureName = FInternationalization::Get().GetCurrentLanguage()->GetName();
	return CultureName.StartsWith(TEXT("ja"), ESearchCase::IgnoreCase)
		? EWcwRadarLanguage::Japanese
		: EWcwRadarLanguage::English;
}

bool FWcwCookRadarLocale::IsJapanese()
{
	return GetEffectiveLanguage() == EWcwRadarLanguage::Japanese;
}

FString FWcwCookRadarLocale::GetEffectiveLanguageCode()
{
	return IsJapanese() ? TEXT("ja") : TEXT("en");
}

FString FWcwCookRadarLocale::Pick(const TCHAR* JaText, const TCHAR* EnText)
{
	return IsJapanese() ? FString(JaText) : FString(EnText);
}

FString FWcwCookRadarLocale::Pick(const FString& JaText, const FString& EnText)
{
	return IsJapanese() ? JaText : EnText;
}

void FWcwCookRadarLocale::SetFindingText(
	FWcwRadarFinding& InOutFinding,
	const FString& JaSummary,
	const FString& EnSummary,
	const FString& JaAction,
	const FString& EnAction)
{
	InOutFinding.SummaryMessageJa = JaSummary;
	InOutFinding.SummaryMessageEn = EnSummary;
	InOutFinding.RecommendedActionJa = JaAction;
	InOutFinding.RecommendedActionEn = EnAction;

	const bool bJa = IsJapanese();
	InOutFinding.SummaryMessage = bJa ? JaSummary : EnSummary;
	InOutFinding.RecommendedAction = bJa ? JaAction : EnAction;
}
