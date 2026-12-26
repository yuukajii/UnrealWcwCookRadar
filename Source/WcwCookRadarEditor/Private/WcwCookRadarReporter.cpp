// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#include "WcwCookRadarReporter.h"
#include "WcwCookRadarLocale.h"
#include "AssetRegistry/AssetData.h"
#include "Editor.h"
#include "HAL/FileManager.h"
#include "JsonObjectConverter.h"
#include "Logging/MessageLog.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Framework/Docking/TabManager.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Widgets/SWindow.h"
#include "WcwCookRadarHttpBridge.h"
#include "WcwCookRadarSettings.h"

#define LOCTEXT_NAMESPACE "WcwCookRadarReporter"

namespace WcwReporterInternal
{
	static EMessageSeverity::Type ToMessageSeverity(EWcwRadarSeverity Sev)
	{
		switch (Sev)
		{
		case EWcwRadarSeverity::Error:   return EMessageSeverity::Error;
		case EWcwRadarSeverity::Warning: return EMessageSeverity::Warning;
		default:                         return EMessageSeverity::Info;
		}
	}

	static FString EscapeHtml(const FString& Input)
	{
		FString Out = Input;
		Out.ReplaceInline(TEXT("&"), TEXT("&amp;"));
		Out.ReplaceInline(TEXT("<"), TEXT("&lt;"));
		Out.ReplaceInline(TEXT(">"), TEXT("&gt;"));
		Out.ReplaceInline(TEXT("\""), TEXT("&quot;"));
		Out.ReplaceInline(TEXT("'"), TEXT("&#39;"));
		return Out;
	}

	static FString EscapeJsSingleQuoted(const FString& Input)
	{
		FString Out = Input;
		Out.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
		Out.ReplaceInline(TEXT("'"), TEXT("\\'"));
		Out.ReplaceInline(TEXT("\r"), TEXT(""));
		Out.ReplaceInline(TEXT("\n"), TEXT(" "));
		return Out;
	}

	static FString EscapeJsonString(const FString& Input)
	{
		FString Out = Input;
		Out.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
		Out.ReplaceInline(TEXT("\""), TEXT("\\\""));
		Out.ReplaceInline(TEXT("\r"), TEXT(""));
		Out.ReplaceInline(TEXT("\n"), TEXT("\\n"));
		Out.ReplaceInline(TEXT("\t"), TEXT("\\t"));
		Out.ReplaceInline(TEXT("<"), TEXT("\\u003c"));
		Out.ReplaceInline(TEXT(">"), TEXT("\\u003e"));
		return Out;
	}

	static FString SeverityToBadgeText(EWcwRadarSeverity Sev)
	{
		switch (Sev)
		{
		case EWcwRadarSeverity::Error:   return TEXT("ERROR");
		case EWcwRadarSeverity::Warning: return TEXT("WARNING");
		default:                         return TEXT("INFO");
		}
	}

	static FString SeverityToCssClass(EWcwRadarSeverity Sev)
	{
		switch (Sev)
		{
		case EWcwRadarSeverity::Error:   return TEXT("sev-error");
		case EWcwRadarSeverity::Warning: return TEXT("sev-warn");
		default:                         return TEXT("sev-info");
		}
	}
}

bool FWcwCookRadarReporter::JumpToAssetInEditor(const FString& AssetObjectPath, bool bOpenAssetEditor)
{
	if (!GEditor || AssetObjectPath.IsEmpty())
	{
		return false;
	}

	FSoftObjectPath SoftPath(AssetObjectPath);
	UObject* LoadedObj = SoftPath.TryLoad();
	if (!LoadedObj)
	{
		UE_LOG(LogWcwCookRadar, Warning, TEXT("Could not load asset '%s' for Editor navigation."), *AssetObjectPath);
		return false;
	}

	TArray<UObject*> ObjectsToSync;
	ObjectsToSync.Add(LoadedObj);
	GEditor->SyncBrowserToObjects(ObjectsToSync);

	if (bOpenAssetEditor)
	{
		if (UAssetEditorSubsystem* AssetEditorSubsystem = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>())
		{
			AssetEditorSubsystem->OpenEditorForAsset(LoadedObj);
		}
	}

	if (TSharedPtr<SWindow> RootWindow = FGlobalTabmanager::Get()->GetRootWindow())
	{
		RootWindow->BringToFront(/*bForce=*/false);
	}
	return true;
}

void FWcwCookRadarReporter::AppendAssetNavigationTokens(
	TSharedRef<FTokenizedMessage>& InOutMessage,
	const FString& AssetObjectPath,
	const FString& ShortDisplayName)
{
	const FString DisplayLabel = ShortDisplayName.IsEmpty() ? AssetObjectPath : ShortDisplayName;

	InOutMessage->AddToken(FActionToken::Create(
		FText::FromString(FString::Printf(TEXT("[Open: %s]"), *DisplayLabel)),
		FText::FromString(FWcwCookRadarLocale::IsJapanese() ? FString::Printf(TEXT("クリックでアセットエディタを開き、Content Browserで同期します (%s)"), *AssetObjectPath) : FString::Printf(TEXT("Click to open Asset Editor and sync in Content Browser (%s)"), *AssetObjectPath)),
		FOnActionTokenExecuted::CreateLambda([AssetObjectPath]()
		{
			FWcwCookRadarReporter::JumpToAssetInEditor(AssetObjectPath, /*bOpenAssetEditor=*/true);
		})));

	InOutMessage->AddToken(FActionToken::Create(
		FText::FromString(TEXT("[CB]")),
		FText::FromString(FWcwCookRadarLocale::IsJapanese() ? FString::Printf(TEXT("Content Browserでこのアセットの位置へ移動します (%s)"), *AssetObjectPath) : FString::Printf(TEXT("Browse to this asset in Content Browser (%s)"), *AssetObjectPath)),
		FOnActionTokenExecuted::CreateLambda([AssetObjectPath]()
		{
			FWcwCookRadarReporter::JumpToAssetInEditor(AssetObjectPath, /*bOpenAssetEditor=*/false);
		})));
}

void FWcwCookRadarReporter::PublishToMessageLog(const FWcwRadarAuditReport& Report, bool bOpenMessageLogWindow)
{
	if (IsRunningCommandlet())
	{
		return;
	}

	FMessageLog RadarLog(GetLogListingName());
	const FString PageTitle = FString::Printf(
		TEXT("Audit %s (%d Error / %d Warn / %d Info | -%.2f MB)"),
		*FDateTime::Now().ToString(TEXT("%H:%M:%S")),
		Report.ErrorCount,
		Report.WarningCount,
		Report.InfoCount,
		Report.TotalEstimatedSavedBytes / (1024.0 * 1024.0));
	RadarLog.NewPage(FText::FromString(PageTitle));

	{
		TSharedRef<FTokenizedMessage> HeaderMsg = FTokenizedMessage::Create(EMessageSeverity::Info);
		const FString PlatformJoin = FString::Join(Report.AuditedPlatforms, TEXT(", "));
		const TCHAR* ScanModeStr = Report.bUsedCookedAssetRegistry ? TEXT("Cooked AssetRegistry") : TEXT("Editor /Game/ Scan");
		const double SavedMB = Report.TotalEstimatedSavedBytes / (1024.0 * 1024.0);
		const FString HeaderText = FWcwCookRadarLocale::IsJapanese()
			? FString::Printf(TEXT("[Summary] Platforms: %s | Scanned: %d assets (Tex:%d / SM:%d / SKM:%d / Mat:%d | Loaded:%d / Pruned:%d | %s) | Errors: %d | Warnings: %d | Info: %d | Excluded: %d | 推定削減可能メモリ/VRAM: %.2f MB"), *PlatformJoin, Report.TotalAssetsScanned, Report.ScannedTextureCount, Report.ScannedStaticMeshCount, Report.ScannedSkeletalMeshCount, Report.ScannedMaterialCount, Report.DirectLoadedAssetCount, Report.ZeroLoadPrunedAssetCount, ScanModeStr, Report.ErrorCount, Report.WarningCount, Report.InfoCount, Report.ExcludedFindingCount, SavedMB)
			: FString::Printf(TEXT("[Summary] Platforms: %s | Scanned: %d assets (Tex:%d / SM:%d / SKM:%d / Mat:%d | Loaded:%d / Pruned:%d | %s) | Errors: %d | Warnings: %d | Info: %d | Excluded: %d | Est. Reclaimable Memory: %.2f MB"), *PlatformJoin, Report.TotalAssetsScanned, Report.ScannedTextureCount, Report.ScannedStaticMeshCount, Report.ScannedSkeletalMeshCount, Report.ScannedMaterialCount, Report.DirectLoadedAssetCount, Report.ZeroLoadPrunedAssetCount, ScanModeStr, Report.ErrorCount, Report.WarningCount, Report.InfoCount, Report.ExcludedFindingCount, SavedMB);
		HeaderMsg->AddToken(FTextToken::Create(FText::FromString(HeaderText)));
		RadarLog.AddMessage(HeaderMsg);
	}

	const UWcwCookRadarSettings* Settings = GetDefault<UWcwCookRadarSettings>();
	if (Report.bWarnOnZeroMatchRules && (!Settings || Settings->bWarnOnZeroMatchRules))
	{
		for (const FWcwRadarRuleMatchStat& Stat : Report.RuleStats)
		{
			if (Stat.MatchedAssetCount == 0)
			{
				TSharedRef<FTokenizedMessage> ZeroMsg = FTokenizedMessage::Create(EMessageSeverity::Warning);
				const FString RuleIdStr = Stat.RuleId.ToString();
				const FString ZeroText = FWcwCookRadarLocale::IsJapanese()
					? FString::Printf(TEXT("[Rule Config Notice] ルール '%s' (%s / %s) に一致したアセットが 0件 です。該当種別アセットが未配置か、フォルダ/グループ条件に漏れがないか確認してください。"), *Stat.RuleName, *RuleIdStr, *Stat.AssetTypeLabel)
					: FString::Printf(TEXT("[Rule Config Notice] Rule '%s' (%s / %s) matched 0 assets. Check folder/group filters or asset placement."), *Stat.RuleName, *RuleIdStr, *Stat.AssetTypeLabel);
				ZeroMsg->AddToken(FTextToken::Create(FText::FromString(ZeroText)));
				RadarLog.AddMessage(ZeroMsg);
			}
		}
	}

	for (const FWcwRadarFinding& F : Report.Findings)
	{
		TSharedRef<FTokenizedMessage> Msg = FTokenizedMessage::Create(WcwReporterInternal::ToMessageSeverity(F.Severity));
		AppendAssetNavigationTokens(Msg, F.AssetPath, F.AssetName);

		const FString SavingsTag = (F.EstimatedSavedBytes > 0)
			? (FWcwCookRadarLocale::IsJapanese() ? FString::Printf(TEXT(" | 削減見込: %.2f MB"), F.EstimatedSavedBytes / (1024.0 * 1024.0)) : FString::Printf(TEXT(" | Est. Save: %.2f MB"), F.EstimatedSavedBytes / (1024.0 * 1024.0)))
			: TEXT("");

		const FString RuleIdStr = F.RuleId.ToString();
		const FString FindingLine = FWcwCookRadarLocale::IsJapanese()
			? FString::Printf(TEXT(" [%s | %s | %s%s] %s  ||  実態: %s  ||  推奨: %s"), *F.PlatformName, *F.AssetTypeLabel, *RuleIdStr, *SavingsTag, *F.SummaryMessage, *F.CookedDetail, *F.RecommendedAction)
			: FString::Printf(TEXT(" [%s | %s | %s%s] %s  ||  Actual: %s  ||  Action: %s"), *F.PlatformName, *F.AssetTypeLabel, *RuleIdStr, *SavingsTag, *F.SummaryMessage, *F.CookedDetail, *F.RecommendedAction);
		Msg->AddToken(FTextToken::Create(FText::FromString(FindingLine)));

		RadarLog.AddMessage(Msg);
	}

	if (bOpenMessageLogWindow)
	{
		RadarLog.Open(EMessageSeverity::Info, /*bOpenEvenIfEmpty=*/true);
	}
}

FString FWcwCookRadarReporter::GetLatestJsonReportPath()
{
	const UWcwCookRadarSettings* Settings = GetDefault<UWcwCookRadarSettings>();
	const FString Dir = Settings ? Settings->GetResolvedReportDirectory() : (FPaths::ProjectSavedDir() / TEXT("CookRadarReports"));
	return Dir / TEXT("CookRadar_Latest.json");
}

FString FWcwCookRadarReporter::GetLatestHtmlReportPath()
{
	const UWcwCookRadarSettings* Settings = GetDefault<UWcwCookRadarSettings>();
	const FString Dir = Settings ? Settings->GetResolvedReportDirectory() : (FPaths::ProjectSavedDir() / TEXT("CookRadarReports"));
	return Dir / TEXT("CookRadar_Latest.html");
}

bool FWcwCookRadarReporter::LoadJsonReportIntoMessageLog(const FString& JsonFilePath, bool bOpenMessageLogWindow)
{
	FString JsonContent;
	if (!FFileHelper::LoadFileToString(JsonContent, *JsonFilePath))
	{
		UE_LOG(LogWcwCookRadar, Warning, TEXT("Failed to read Cook Radar JSON report: '%s'"), *JsonFilePath);
		return false;
	}

	FWcwRadarAuditReport LoadedReport;
	if (!FJsonObjectConverter::JsonObjectStringToUStruct(JsonContent, &LoadedReport, 0, 0))
	{
		UE_LOG(LogWcwCookRadar, Warning, TEXT("Failed to parse Cook Radar JSON report: '%s'"), *JsonFilePath);
		return false;
	}

	PublishToMessageLog(LoadedReport, bOpenMessageLogWindow);
	return true;
}

bool FWcwCookRadarReporter::SaveJsonAndHtmlReports(
	const FWcwRadarAuditReport& Report,
	FString& OutHtmlFilePath,
	FString& OutJsonFilePath)
{
	const UWcwCookRadarSettings* Settings = GetDefault<UWcwCookRadarSettings>();
	const FString OutputDir = Settings
		? Settings->GetResolvedReportDirectory()
		: FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("CookRadarReports"));

	IFileManager::Get().MakeDirectory(*OutputDir, /*Tree=*/true);

	const FString Stamp = FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"));
	OutJsonFilePath = OutputDir / FString::Printf(TEXT("CookRadar_%s.json"), *Stamp);
	OutHtmlFilePath = OutputDir / FString::Printf(TEXT("CookRadar_%s.html"), *Stamp);
	const FString LatestJsonPath = OutputDir / TEXT("CookRadar_Latest.json");
	const FString LatestHtmlPath = OutputDir / TEXT("CookRadar_Latest.html");
	const FString SummaryJsonPath = OutputDir / TEXT("CookRadar_Summary.json");

	FString JsonText;
	if (!FJsonObjectConverter::UStructToJsonObjectString(Report, JsonText))
	{
		return false;
	}
	FFileHelper::SaveStringToFile(JsonText, *OutJsonFilePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FFileHelper::SaveStringToFile(JsonText, *LatestJsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);

	// Lightweight CI-friendly Summary.json (for Jenkins / Horde / BuildGraph Slack notifications)
	{
		TArray<FString> SumLines;
		SumLines.Add(TEXT("{"));
		SumLines.Add(FString::Printf(TEXT("  \"version\": \"%s\","), WCW_COOK_RADAR_VERSION_TEXT));
		SumLines.Add(FString::Printf(TEXT("  \"projectName\": \"%s\","), *Report.ProjectName.ReplaceCharWithEscapedChar()));
		SumLines.Add(FString::Printf(TEXT("  \"generatedAtIso8601\": \"%s\","), *Report.GeneratedAtIso8601));
		SumLines.Add(FString::Printf(TEXT("  \"language\": \"%s\","), *Report.LanguageCode));
		SumLines.Add(FString::Printf(TEXT("  \"totalAssetsScanned\": %d,"), Report.TotalAssetsScanned));
		SumLines.Add(FString::Printf(TEXT("  \"directLoadedAssetCount\": %d,"), Report.DirectLoadedAssetCount));
		SumLines.Add(FString::Printf(TEXT("  \"zeroLoadPrunedAssetCount\": %d,"), Report.ZeroLoadPrunedAssetCount));
		SumLines.Add(FString::Printf(TEXT("  \"errorCount\": %d,"), Report.ErrorCount));
		SumLines.Add(FString::Printf(TEXT("  \"warningCount\": %d,"), Report.WarningCount));
		SumLines.Add(FString::Printf(TEXT("  \"infoCount\": %d,"), Report.InfoCount));
		SumLines.Add(FString::Printf(TEXT("  \"excludedFindingCount\": %d,"), Report.ExcludedFindingCount));
		SumLines.Add(FString::Printf(TEXT("  \"totalEstimatedActualMB\": %.2f,"), Report.TotalEstimatedActualBytes / (1024.0 * 1024.0)));
		SumLines.Add(FString::Printf(TEXT("  \"totalEstimatedSavedMB\": %.2f,"), Report.TotalEstimatedSavedBytes / (1024.0 * 1024.0)));
		SumLines.Add(FString::Printf(TEXT("  \"htmlReportPath\": \"%s\","), *OutHtmlFilePath.Replace(TEXT("\\"), TEXT("/"))));
		SumLines.Add(FString::Printf(TEXT("  \"jsonReportPath\": \"%s\""), *OutJsonFilePath.Replace(TEXT("\\"), TEXT("/"))));
		SumLines.Add(TEXT("}"));
		FFileHelper::SaveStringToFile(FString::Join(SumLines, TEXT("\n")), *SummaryJsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	// Self-contained zero-dependency HTML report (no external fonts, icons, or scripts)
	TArray<FString> Html;
	Html.Reserve(280 + Report.Findings.Num() * 12);

	Html.Add(TEXT("<!DOCTYPE html><html lang=\"ja\"><head><meta charset=\"UTF-8\">"));
	Html.Add(TEXT("<meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">"));
	Html.Add(FString::Printf(TEXT("<meta name=\"generator\" content=\"WCW Cook Radar v%s\">"), WCW_COOK_RADAR_VERSION_TEXT));
	Html.Add(FString::Printf(TEXT("<title>WCW Cook Radar v%s - %s</title>"), WCW_COOK_RADAR_VERSION_TEXT, *WcwReporterInternal::EscapeHtml(Report.ProjectName)));
	Html.Add(TEXT("<style>"));
	Html.Add(TEXT(":root{color-scheme:light dark;--bg:#0f1117;--card:#181b23;--border:#2b3040;--text:#e6e9ef;--muted:#9aa3b5;--err:#ff5c5c;--warn:#f5b942;--info:#4da3ff;--ok:#3dd68c;}"));
	Html.Add(TEXT("@media(prefers-color-scheme:light){:root{--bg:#f5f7fb;--card:#ffffff;--border:#dce1ec;--text:#171a24;--muted:#5b6375;--err:#d92d20;--warn:#b54708;--info:#175cd3;--ok:#067647;}}"));
	Html.Add(TEXT("*{box-sizing:border-box;}body{margin:0;padding:24px;font-family:-apple-system,BlinkMacSystemFont,'Segoe UI','Yu Gothic UI',Meiryo,sans-serif;background:var(--bg);color:var(--text);line-height:1.5;}"));
	Html.Add(TEXT(".header{display:flex;flex-wrap:wrap;justify-content:space-between;align-items:baseline;gap:12px;margin-bottom:20px;}"));
	Html.Add(TEXT("h1{margin:0;font-size:22px;font-weight:700;} .meta{color:var(--muted);font-size:13px;}"));
	Html.Add(TEXT(".kpi-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(165px,1fr));gap:12px;margin-bottom:20px;}"));
	Html.Add(TEXT(".kpi{background:var(--card);border:1px solid var(--border);border-radius:10px;padding:14px 16px;}"));
	Html.Add(TEXT(".kpi-label{font-size:12px;color:var(--muted);margin-bottom:4px;} .kpi-val{font-size:24px;font-weight:700;font-variant-numeric:tabular-nums;} .kpi-sub{font-size:11px;color:var(--muted);margin-top:2px;}"));
	Html.Add(TEXT(".c-err{color:var(--err);} .c-warn{color:var(--warn);} .c-info{color:var(--info);} .c-ok{color:var(--ok);}"));
	Html.Add(TEXT(".rules-bar{background:var(--card);border:1px solid var(--border);border-radius:10px;padding:12px 16px;margin-bottom:18px;font-size:13px;}"));
	Html.Add(TEXT(".rule-chip{display:inline-block;margin:4px 8px 4px 0;padding:3px 10px;border-radius:999px;border:1px solid var(--border);}"));
	Html.Add(TEXT(".rule-zero{border-color:var(--warn);color:var(--warn);font-weight:600;}"));
	Html.Add(TEXT(".controls{display:flex;flex-wrap:wrap;gap:10px;margin-bottom:14px;align-items:center;background:var(--card);padding:12px 14px;border-radius:10px;border:1px solid var(--border);}"));
	Html.Add(TEXT("select,input{background:var(--bg);color:var(--text);border:1px solid var(--border);border-radius:6px;padding:6px 10px;font-size:13px;}"));
	Html.Add(TEXT("input[type='search']{min-width:240px;flex:1;}"));
	Html.Add(TEXT("table{width:100%;border-collapse:collapse;background:var(--card);border:1px solid var(--border);border-radius:10px;overflow:hidden;font-size:13px;}"));
	Html.Add(TEXT("th,td{padding:10px 12px;border-bottom:1px solid var(--border);vertical-align:top;text-align:left;}"));
	Html.Add(TEXT("th{font-size:12px;color:var(--muted);font-weight:600;background:rgba(128,128,128,0.06);user-select:none;}"));
	Html.Add(TEXT(".num{text-align:right;font-variant-numeric:tabular-nums;white-space:nowrap;}"));
	Html.Add(TEXT(".badge{display:inline-block;padding:2px 8px;border-radius:999px;font-size:11px;font-weight:700;}"));
	Html.Add(TEXT(".type-tag{display:inline-block;padding:1px 7px;border-radius:4px;font-size:11px;border:1px solid var(--border);color:var(--muted);margin-top:3px;}"));
	Html.Add(TEXT(".sev-error{background:rgba(255,92,92,0.16);color:var(--err);} .sev-warn{background:rgba(245,185,66,0.16);color:var(--warn);} .sev-info{background:rgba(77,163,255,0.16);color:var(--info);}"));
	Html.Add(TEXT(".spec-box{margin-top:6px;font-size:12px;color:var(--muted);font-family:ui-monospace,Consolas,monospace;}"));
	Html.Add(TEXT("#radarTable{table-layout:auto;}#radarTable th,#radarTable td{padding:4px 8px;font-size:12px;line-height:1.3;border-bottom:1px solid rgba(128,128,128,0.16);vertical-align:middle;}#radarTable tbody tr:hover{background:rgba(77,163,255,0.06);}#radarTable tbody tr.row-open td{vertical-align:top;padding-top:7px;padding-bottom:7px;}"));
	Html.Add(TEXT(".nowrap{white-space:nowrap;}.sum-line{max-width:520px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;cursor:pointer;}.row-open .sum-line{max-width:none;white-space:normal;overflow:visible;}.row-details{display:none;margin-top:5px;}.row-open .row-details{display:block;}.sum-toggle{cursor:pointer;}.sum-toggle:hover{color:var(--info);}.twisty{display:inline-block;width:14px;font-size:10px;color:var(--muted);cursor:pointer;}.btn-mini{padding:1px 5px;font-size:10px;margin:0 6px 0 0;vertical-align:middle;}"));
	Html.Add(TEXT(".fix-box{margin-top:4px;font-size:12px;color:var(--ok);}"));
	Html.Add(TEXT(".btn{background:transparent;color:var(--text);border:1px solid var(--border);border-radius:5px;padding:3px 8px;font-size:11px;cursor:pointer;margin-right:4px;margin-top:4px;}"));
	Html.Add(TEXT(".btn:hover,.btn.active{border-color:var(--info);color:var(--info);}.btn.active{background:rgba(77,163,255,0.12);}"));
	Html.Add(TEXT(".pager-bar{display:flex;align-items:center;gap:10px;margin:10px 0;font-size:12px;color:#475569}.toast{position:fixed;bottom:18px;right:18px;background:var(--card);border:1px solid var(--info);padding:8px 14px;border-radius:8px;font-size:12px;display:none;}"));
	Html.Add(TEXT(".topbar-actions{display:flex;gap:8px;align-items:center;} .bridge-pill{font-size:11px;padding:3px 9px;border-radius:999px;border:1px solid var(--border);color:var(--muted);cursor:pointer;user-select:none;} .bridge-pill.online{border-color:var(--ok);color:var(--ok);background:rgba(61,214,140,0.10);} .tab-bar{display:flex;gap:8px;margin-bottom:14px;}"));
	Html.Add(TEXT(".tree-table{width:100%;border-collapse:collapse;background:var(--card);border:1px solid var(--border);border-radius:10px;overflow:hidden;}"));
	Html.Add(TEXT(".tree-bar-bg{width:120px;height:8px;background:var(--border);border-radius:4px;overflow:hidden;display:inline-block;vertical-align:middle;margin-right:6px;}"));
	Html.Add(TEXT(".tree-bar-fill{height:100%;background:var(--info);} .badge-cook{background:rgba(61,214,140,0.16);color:var(--ok);padding:2px 6px;border-radius:4px;font-size:11px;}"));
	Html.Add(TEXT("</style></head><body>"));

	Html.Add(TEXT("<div class=\"header\">"));
	Html.Add(FString::Printf(TEXT("<h1>WCW Cook Radar v%s Audit Report — %s</h1>"), WCW_COOK_RADAR_VERSION_TEXT, *WcwReporterInternal::EscapeHtml(Report.ProjectName)));
	Html.Add(FString::Printf(TEXT("<div class=\"meta\">Generated: %s | Source: %s | RuleSet: %s</div>"),
		*WcwReporterInternal::EscapeHtml(Report.GeneratedAtIso8601),
		Report.bUsedCookedAssetRegistry ? TEXT("Cooked AssetRegistry") : TEXT("Editor /Game/ Scan"),
		*WcwReporterInternal::EscapeHtml(Report.RuleSetPath)));
	Html.Add(TEXT("<div class=\"topbar-actions\"><span class=\"bridge-pill\" id=\"bridgeStatus\" onclick=\"probeBridge(true)\" title=\"Click to re-check running UE Editor connection\">UE Bridge: Checking...</span><button class=\"btn\" id=\"langToggle\" onclick=\"toggleLang()\">JP / EN</button></div></div>"));
	Html.Add(TEXT("<div class=\"tab-bar\"><button class=\"btn active\" id=\"tabFindings\" onclick=\"switchTab('findings')\">Findings</button><button class=\"btn\" id=\"tabTree\" onclick=\"switchTab('tree')\">Folder Size Tree</button></div>"));

	Html.Add(TEXT("<div class=\"kpi-grid\">"));
	Html.Add(FString::Printf(
		TEXT("<div class=\"kpi\"><div class=\"kpi-label\" data-ja=\"検査アセット総数\" data-en=\"Total Assets Scanned\">Total Assets Scanned</div><div class=\"kpi-val\">%d</div><div class=\"kpi-sub\">Tex:%d / SM:%d / SKM:%d / Mat:%d | Loaded:%d / Pruned:%d | Excluded:%d</div></div>"),
		Report.TotalAssetsScanned,
		Report.ScannedTextureCount,
		Report.ScannedStaticMeshCount,
		Report.ScannedSkeletalMeshCount,
		Report.ScannedMaterialCount,
		Report.DirectLoadedAssetCount,
		Report.ZeroLoadPrunedAssetCount,
		Report.ExcludedFindingCount));
	Html.Add(FString::Printf(TEXT("<div class=\"kpi\"><div class=\"kpi-label\" data-ja=\"Errors (要修正)\" data-en=\"Errors\">Errors</div><div class=\"kpi-val c-err\">%d</div></div>"), Report.ErrorCount));
	Html.Add(FString::Printf(TEXT("<div class=\"kpi\"><div class=\"kpi-label\" data-ja=\"Warnings (警告)\" data-en=\"Warnings\">Warnings</div><div class=\"kpi-val c-warn\">%d</div></div>"), Report.WarningCount));
	Html.Add(FString::Printf(TEXT("<div class=\"kpi\"><div class=\"kpi-label\" data-ja=\"Info (最適化提案)\" data-en=\"Info (Advisories)\">Info (Advisories)</div><div class=\"kpi-val c-info\">%d</div></div>"), Report.InfoCount));
	Html.Add(FString::Printf(TEXT("<div class=\"kpi\"><div class=\"kpi-label\" data-ja=\"推定削減可能 メモリ/VRAM\" data-en=\"Est. Reclaimable Memory\">Est. Reclaimable Memory</div><div class=\"kpi-val c-ok\">%.2f MB</div></div>"), Report.TotalEstimatedSavedBytes / (1024.0 * 1024.0)));
	Html.Add(TEXT("</div>"));

	Html.Add(TEXT("<div class=\"rules-bar\"><strong data-ja=\"ルール適用母数 (0件マッチ検知):\" data-en=\"Rule Coverage (Zero-Match Check):\">Rule Coverage:</strong> "));
	for (const FWcwRadarRuleMatchStat& Stat : Report.RuleStats)
	{
		const FString ZeroCls = (Stat.MatchedAssetCount == 0) ? TEXT(" rule-zero") : TEXT("");
		Html.Add(FString::Printf(
			TEXT("<span class=\"rule-chip%s\">[%s] %s (%s): %d matched / %d findings%s</span>"),
			*ZeroCls,
			*WcwReporterInternal::EscapeHtml(Stat.AssetTypeLabel),
			*WcwReporterInternal::EscapeHtml(Stat.RuleName),
			*WcwReporterInternal::EscapeHtml(Stat.RuleId.ToString()),
			Stat.MatchedAssetCount,
			Stat.FindingCount,
			(Stat.MatchedAssetCount == 0) ? TEXT(" [0 Matched]") : TEXT("")));
	}
	Html.Add(TEXT("</div>"));

	Html.Add(TEXT("<div id=\"viewFindings\"><div class=\"controls\">"));
	Html.Add(TEXT("<select id=\"fSev\" onchange=\"applyFilters()\"><option value=\"\">All Severities</option><option value=\"ERROR\">ERROR</option><option value=\"WARNING\">WARNING</option><option value=\"INFO\">INFO</option></select>"));
	Html.Add(TEXT("<select id=\"fType\" onchange=\"applyFilters()\"><option value=\"\">All Asset Types</option><option value=\"Texture2D\">Texture2D</option><option value=\"StaticMesh\">StaticMesh</option><option value=\"SkeletalMesh\">SkeletalMesh</option><option value=\"Material\">Material</option></select>"));

	Html.Add(TEXT("<select id=\"fPlat\" onchange=\"applyFilters()\"><option value=\"\">All Platforms</option>"));
	for (const FString& Plat : Report.AuditedPlatforms)
	{
		const FString EscPlat = WcwReporterInternal::EscapeHtml(Plat);
		Html.Add(FString::Printf(TEXT("<option value=\"%s\">%s</option>"), *EscPlat, *EscPlat));
	}
	if (Report.AuditedPlatforms.Num() > 1)
	{
		Html.Add(TEXT("<option value=\"All\">All (Shared)</option>"));
	}
	Html.Add(TEXT("</select>"));

	Html.Add(TEXT("<select id=\"fRule\" onchange=\"applyFilters()\"><option value=\"\">All Rules</option>"));
	for (const FWcwRadarRuleMatchStat& Stat : Report.RuleStats)
	{
		const FString EscRule = WcwReporterInternal::EscapeHtml(Stat.RuleId.ToString());
		Html.Add(FString::Printf(TEXT("<option value=\"%s\">%s</option>"), *EscRule, *EscRule));
	}
	Html.Add(TEXT("</select>"));

	Html.Add(TEXT("<select id=\"fSort\" onchange=\"applyFilters()\"><option value=\"default\">Sort: Default</option><option value=\"save_desc\">Sort: Est. Save (High)</option><option value=\"cur_desc\">Sort: Current Mem (High)</option><option value=\"sev_desc\">Sort: Severity</option></select>"));
	Html.Add(TEXT("<input type=\"search\" id=\"fSearch\" oninput=\"applyFilters()\" placeholder=\"Filter by asset, path, tag (BGRA8, BC7, FlatNormal, Lightmap, Nanite, LOD)...\">"));
	Html.Add(TEXT("</div><div id=\"pagerBar\" class=\"pager-bar\"></div>"));

	Html.Add(TEXT("<table id=\"radarTable\"><thead><tr>"));
	Html.Add(TEXT("<th data-ja=\"重要度\" data-en=\"Severity\">Severity</th><th data-ja=\"種別\" data-en=\"Type\">Type</th><th data-ja=\"ハード\" data-en=\"Platform\">Platform</th><th data-ja=\"グループ\" data-en=\"Group\">Group</th><th data-ja=\"アセット\" data-en=\"Asset\">Asset</th><th data-ja=\"概要 (クリックで詳細)\" data-en=\"Summary (Click for details)\">Summary (Click for details)</th><th class=\"num\" data-ja=\"現在\" data-en=\"Mem\">Mem</th><th class=\"num\" data-ja=\"削減見込\" data-en=\"Save\">Save</th>"));
	Html.Add(TEXT("</tr></thead><tbody id=\"radarBody\"></tbody></table></div>"));

	Html.Add(TEXT("<div id=\"viewTree\" style=\"display:none;\"><div class=\"controls\">"));
	Html.Add(TEXT("<input type=\"search\" id=\"tSearch\" oninput=\"applyTreeControls()\" placeholder=\"Filter folder path...\">"));
	Html.Add(TEXT("<select id=\"tSort\" onchange=\"applyTreeControls()\"><option value=\"size_desc\">Sort: Est. Cooked Size</option><option value=\"save_desc\">Sort: Savings</option><option value=\"err_desc\">Sort: Errors</option><option value=\"name_asc\">Sort: Folder (A-Z)</option></select></div>"));
	Html.Add(TEXT("<table class=\"tree-table\"><thead><tr><th>Folder</th><th>Assets</th><th>Est. Cooked Size</th><th>Savings</th><th>Errors</th><th>Warnings</th><th>Packaging</th></tr></thead><tbody id=\"treeBody\">"));
	const int64 MaxFolderBytes = (Report.FolderStats.Num() > 0 && Report.FolderStats[0].EstimatedActualBytes > 0) ? Report.FolderStats[0].EstimatedActualBytes : 1;
	for (const FWcwRadarFolderStat& FS : Report.FolderStats)
	{
		const double Pct = FMath::Clamp((double)FS.EstimatedActualBytes * 100.0 / (double)MaxFolderBytes, 0.0, 100.0);
		Html.Add(FString::Printf(
			TEXT("<tr data-folder=\"%s\" data-size=\"%lld\" data-save=\"%lld\" data-err=\"%d\"><td><code>%s</code></td><td>%d</td><td><span class=\"tree-bar-bg\"><span class=\"tree-bar-fill\" style=\"width:%.1f%%\"></span></span>%.2f MB</td><td>%.2f MB</td><td class=\"c-err\">%d</td><td class=\"c-warn\">%d</td><td>%s</td></tr>"),
			*WcwReporterInternal::EscapeHtml(FS.FolderPath.ToLower()),
			FS.EstimatedActualBytes,
			FS.EstimatedSavedBytes,
			FS.ErrorCount,
			*WcwReporterInternal::EscapeHtml(FS.FolderPath),
			FS.AssetCount,
			Pct,
			FS.EstimatedActualBytes / (1024.0 * 1024.0),
			FS.EstimatedSavedBytes / (1024.0 * 1024.0),
			FS.ErrorCount,
			FS.WarningCount,
			FS.bInAlwaysCookDirectories ? TEXT("<span class=\"badge-cook\">AlwaysCook</span>") : TEXT("-")));
	}
	Html.Add(TEXT("</tbody></table></div>"));

	Html.Add(TEXT("<div id=\"toast\" class=\"toast\"></div><script>"));
	Html.Add(TEXT("const RADAR_ROWS=["));
	for (int32 RowIdx = 0; RowIdx < Report.Findings.Num(); ++RowIdx)
	{
		const FWcwRadarFinding& F = Report.Findings[RowIdx];
		const FString SevText = WcwReporterInternal::SeverityToBadgeText(F.Severity);
		const FString SevCls = WcwReporterInternal::SeverityToCssClass(F.Severity);
		const FString TypeStr = F.AssetTypeLabel.IsEmpty() ? TEXT("Texture2D") : F.AssetTypeLabel;
		const FString CmdStr = FString::Printf(TEXT("Wcw.CookRadar.Open %s"), *F.AssetPath);
		const FString SumJa = F.SummaryMessageJa.IsEmpty() ? F.SummaryMessage : F.SummaryMessageJa;
		const FString SumEn = F.SummaryMessageEn.IsEmpty() ? F.SummaryMessage : F.SummaryMessageEn;
		const FString ActJa = F.RecommendedActionJa.IsEmpty() ? F.RecommendedAction : F.RecommendedActionJa;
		const FString ActEn = F.RecommendedActionEn.IsEmpty() ? F.RecommendedAction : F.RecommendedActionEn;
		const int32 SevRank = (F.Severity == EWcwRadarSeverity::Error) ? 3 : ((F.Severity == EWcwRadarSeverity::Warning) ? 2 : 1);
		Html.Add(FString::Printf(
			TEXT("{idx:%d,sr:%d,sev:\"%s\",cls:\"%s\",type:\"%s\",plat:\"%s\",rule:\"%s\",grp:\"%s\",name:\"%s\",path:\"%s\",cmd:\"%s\",tag:\"%s\",sja:\"%s\",sen:\"%s\",intent:\"%s\",cooked:\"%s\",aja:\"%s\",aen:\"%s\",cur:%lld,sav:%lld}%s"),
			RowIdx,
			SevRank,
			*WcwReporterInternal::EscapeJsonString(SevText),
			*WcwReporterInternal::EscapeJsonString(SevCls),
			*WcwReporterInternal::EscapeJsonString(TypeStr),
			*WcwReporterInternal::EscapeJsonString(F.PlatformName),
			*WcwReporterInternal::EscapeJsonString(F.RuleId.ToString()),
			*WcwReporterInternal::EscapeJsonString(F.TextureGroupName),
			*WcwReporterInternal::EscapeJsonString(F.AssetName),
			*WcwReporterInternal::EscapeJsonString(F.AssetPath),
			*WcwReporterInternal::EscapeJsonString(CmdStr),
			*WcwReporterInternal::EscapeJsonString(F.EvaluatorTag),
			*WcwReporterInternal::EscapeJsonString(SumJa),
			*WcwReporterInternal::EscapeJsonString(SumEn),
			*WcwReporterInternal::EscapeJsonString(F.IntentDetail),
			*WcwReporterInternal::EscapeJsonString(F.CookedDetail),
			*WcwReporterInternal::EscapeJsonString(ActJa),
			*WcwReporterInternal::EscapeJsonString(ActEn),
			F.CurrentVramBytes,
			F.EstimatedSavedBytes,
			(RowIdx + 1 < Report.Findings.Num()) ? TEXT(",") : TEXT("")));
	}
	Html.Add(TEXT("];"));
	Html.Add(TEXT("const PAGE_SIZE=200;let filteredRows=RADAR_ROWS.slice(),curPage=1;"));
	Html.Add(TEXT("let curLang='") + Report.LanguageCode + TEXT("';"));
	Html.Add(TEXT("function esc(s){return String(s).replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;').replace(/\\x22/g,'&quot;');}"));
	Html.Add(TEXT("function fmtMB(b){return b>0?(b/1048576).toFixed(2)+' MB':'\u2014';}"));
	Html.Add(TEXT("function copyText(t,msg){if(navigator.clipboard&&window.isSecureContext){navigator.clipboard.writeText(t).catch(()=>fallbackCopy(t));}else{fallbackCopy(t);}showToast(msg);}function fallbackCopy(t){const ta=document.createElement('textarea');ta.value=t;ta.style.position='fixed';ta.style.opacity='0';document.body.appendChild(ta);ta.select();try{document.execCommand('copy');}catch(_){}document.body.removeChild(ta);}"));
	Html.Add(TEXT("function copyRow(i,k){const r=RADAR_ROWS[i];if(!r)return;const m=(curLang==='ja')?(k==='cmd'?'UE Cmdコピー完了: Cmd欄に貼ると開きます':(k==='name'?'アセット名をコピーしました':'除外用パスをコピーしました')):(k==='cmd'?'Copied UE Cmd':(k==='name'?'Copied name':'Copied path'));copyText(k==='cmd'?r.cmd:(k==='name'?r.name:r.path),m);}"));
	Html.Add(FString::Printf(TEXT("const BRIDGE_PREF=%d,BRIDGE_FIRST=%d,BRIDGE_LAST=%d,IS_FILE=(location.protocol==='file:');let activePort=BRIDGE_PREF,jpSeq=0;"), FWcwCookRadarHttpBridge::GetBoundPort(), FWcwCookRadarHttpBridge::FirstBridgePort, FWcwCookRadarHttpBridge::LastBridgePort));
	Html.Add(TEXT("function showToast(msg){const el=document.getElementById('toast');if(!el)return;el.textContent=msg;el.style.display='block';clearTimeout(window._tt);window._tt=setTimeout(()=>el.style.display='none',2600);}"));
	Html.Add(TEXT("function setBridgeBadge(ok,port){const b=document.getElementById('bridgeStatus');if(!b)return;if(ok){activePort=port;b.className='bridge-pill online';b.textContent=(curLang==='ja'?'● UE接続中 (:':'● UE Connected (:')+port+')';}else{b.className='bridge-pill';b.textContent=(curLang==='ja'?'○ UE未接続 (Cmdコピー)':'○ UE Offline (Cmd Copy)');}}"));
	Html.Add(TEXT("function callBridgeJsonp(port,route,qs,timeoutMs){return new Promise((resolve,reject)=>{const cb='__wcw_cb_'+(++jpSeq)+'_'+Date.now();const sc=document.createElement('script');let done=false;const tm=setTimeout(()=>{if(done)return;done=true;cleanup();reject(new Error('timeout'));},timeoutMs);function cleanup(){clearTimeout(tm);try{delete window[cb];}catch(_){window[cb]=undefined;}if(sc.parentNode)sc.parentNode.removeChild(sc);}window[cb]=function(data){if(done)return;done=true;cleanup();resolve(data);};sc.onerror=function(){if(done)return;done=true;cleanup();reject(new Error('net'));};sc.src='http://127.0.0.1:'+port+route+'?'+(qs?qs+'&':'')+'cb='+cb;document.head.appendChild(sc);});}"));
	Html.Add(TEXT("async function callBridgePort(port,route,qs,timeoutMs){if(IS_FILE){return await callBridgeJsonp(port,route,qs,timeoutMs);}try{const c=new AbortController();const t=setTimeout(()=>c.abort(),timeoutMs);const res=await fetch('http://127.0.0.1:'+port+route+(qs?'?'+qs:''),{signal:c.signal,cache:'no-store'});clearTimeout(t);if(res.ok)return await res.json();}catch(_){}return await callBridgeJsonp(port,route,qs,timeoutMs);}"));
	Html.Add(TEXT("function candidatePorts(){const out=[activePort];if(!out.includes(BRIDGE_PREF))out.push(BRIDGE_PREF);for(let p=BRIDGE_FIRST;p<=BRIDGE_LAST;++p){if(!out.includes(p))out.push(p);}return out;}"));
	Html.Add(TEXT("let probing=false;async function probeBridge(manual){if(probing)return false;probing=true;try{const ports=candidatePorts();for(let i=0;i<ports.length;++i){const p=ports[i];try{const j=await callBridgePort(p,'/ping','',i===0?1800:450);if(j&&j.ok){setBridgeBadge(true,p);if(manual)showToast((curLang==='ja'?'UEエディタに接続しました (:':'Connected to UE Editor (:')+p+')');probing=false;return true;}}catch(_){}}setBridgeBadge(false,0);if(manual)showToast(curLang==='ja'?'起動中のUEエディタが見つかりません':'No running UE Editor detected');}finally{probing=false;}return false;}"));
	Html.Add(TEXT("async function openInUe(i){const r=RADAR_ROWS[i];if(!r)return;const qs='asset='+encodeURIComponent(r.path);const tryPorts=[activePort];if(!tryPorts.includes(BRIDGE_PREF))tryPorts.push(BRIDGE_PREF);for(const p of tryPorts){try{const j=await callBridgePort(p,'/open',qs,15000);if(j&&j.ok){setBridgeBadge(true,p);showToast((curLang==='ja'?'UEエディタへ送信しました: ':'Sent to UE Editor: ')+r.name);return;}if(j&&j.reason){showToast((curLang==='ja'?'アセットが見つかりません: ':'Asset not found: ')+r.path);return;}}catch(_){}}if(await probeBridge(false)){try{const j=await callBridgePort(activePort,'/open',qs,15000);if(j&&j.ok){showToast((curLang==='ja'?'UEエディタへ送信しました: ':'Sent to UE Editor: ')+r.name);return;}}catch(_){}}setBridgeBadge(false,0);copyText(r.cmd,curLang==='ja'?'UE未接続のため Cmd をコピーしました':'UE unreachable; copied UE Cmd');}"));
	Html.Add(TEXT("window.addEventListener('focus',()=>{probeBridge(false);});"));
	Html.Add(TEXT("const expandedRows=new Set();function toggleRow(i){if(expandedRows.has(i))expandedRows.delete(i);else expandedRows.add(i);renderPage();}function setAllRows(open){const tp=Math.max(1,Math.ceil(filteredRows.length/PAGE_SIZE)),st=(curPage-1)*PAGE_SIZE,sl=filteredRows.slice(st,st+PAGE_SIZE);sl.forEach(x=>{if(open)expandedRows.add(x.idx);else expandedRows.delete(x.idx);});renderPage();}"));
	Html.Add(TEXT("function applyFilters(){const s=document.getElementById('fSev').value,t=document.getElementById('fType').value,p=document.getElementById('fPlat').value,r=document.getElementById('fRule').value,q=document.getElementById('fSearch').value.toLowerCase(),so=document.getElementById('fSort').value;"));
	Html.Add(TEXT("filteredRows=RADAR_ROWS.filter(x=>(!s||x.sev===s)&&(!t||x.type===t)&&(!p||x.plat===p||(p!=='All'&&(x.plat==='All'||x.plat.split(', ').includes(p))))&&(!r||x.rule===r)&&(!q||(x.name+' '+x.path+' '+x.tag+' '+x.sja+' '+x.sen+' '+x.cooked).toLowerCase().includes(q)));"));
	Html.Add(TEXT("if(so==='save_desc')filteredRows.sort((a,b)=>b.sav-a.sav);else if(so==='cur_desc')filteredRows.sort((a,b)=>b.cur-a.cur);else if(so==='sev_desc')filteredRows.sort((a,b)=>b.sr-a.sr||b.sav-a.sav);else filteredRows.sort((a,b)=>a.idx-b.idx);curPage=1;renderPage();}"));
	Html.Add(TEXT("function goPage(p){const tp=Math.max(1,Math.ceil(filteredRows.length/PAGE_SIZE));curPage=Math.min(Math.max(1,p),tp);renderPage();}"));
	Html.Add(TEXT("function renderPage(){const tb=document.getElementById('radarBody'),pb=document.getElementById('pagerBar'),tp=Math.max(1,Math.ceil(filteredRows.length/PAGE_SIZE)),st=(curPage-1)*PAGE_SIZE,sl=filteredRows.slice(st,st+PAGE_SIZE);"));
	Html.Add(TEXT("pb.innerHTML=`<button class=\"btn\" onclick=\"goPage(${curPage-1})\" ${curPage<=1?'disabled':''}>&lt; Prev</button><span>Page ${curPage} / ${tp} (${filteredRows.length} items)</span><button class=\"btn\" onclick=\"goPage(${curPage+1})\" ${curPage>=tp?'disabled':''}>Next &gt;</button><button class=\"btn\" onclick=\"setAllRows(true)\" style=\"margin-left:auto\">${curLang==='ja'?'すべて展開':'Expand All'}</button><button class=\"btn\" onclick=\"setAllRows(false)\">${curLang==='ja'?'すべて折りたたむ':'Collapse All'}</button>`;"));
	Html.Add(TEXT("tb.innerHTML=sl.map(x=>{const op=expandedRows.has(x.idx);return `<tr class=\"${op?'row-open':''}\"><td class=\"nowrap\"><span class=\"badge ${x.cls}\">${x.sev}</span></td><td class=\"nowrap\"><span class=\"type-tag\" style=\"margin-top:0\">${esc(x.type)}</span></td><td class=\"nowrap\"><strong>${esc(x.plat)}</strong></td><td class=\"nowrap\" style=\"color:var(--muted)\">${esc(x.grp)}<div class=\"row-details spec-box\">${esc(x.rule)}</div></td><td class=\"nowrap\"><button class=\"btn btn-mini\" title=\"Open in running UE Editor (falls back to Cmd copy)\" onclick=\"openInUe(${x.idx})\">Open</button><button class=\"btn btn-mini\" title=\"Copy UE Open Cmd\" onclick=\"copyRow(${x.idx},'cmd')\">Cmd</button><span class=\"twisty\" onclick=\"toggleRow(${x.idx})\">${op?'▼':'▶'}</span><strong class=\"sum-toggle\" onclick=\"toggleRow(${x.idx})\">${esc(x.name)}</strong><div class=\"row-details\" style=\"white-space:normal\"><div class=\"spec-box\">${esc(x.path)}</div><button class=\"btn\" onclick=\"copyRow(${x.idx},'cmd')\">Copy UE Cmd</button><button class=\"btn\" onclick=\"copyRow(${x.idx},'name')\">Copy Name</button><button class=\"btn\" onclick=\"copyRow(${x.idx},'path')\">Copy Path</button></div></td><td><div class=\"sum-line sum-toggle\" title=\"[${esc(x.tag)}] ${esc(curLang==='ja'?x.sja:x.sen)}\" onclick=\"toggleRow(${x.idx})\"><strong>[${esc(x.tag)}]</strong> <span data-ja=\"${esc(x.sja)}\" data-en=\"${esc(x.sen)}\">${esc(curLang==='ja'?x.sja:x.sen)}</span></div><div class=\"row-details\"><div class=\"spec-box\">[Intent] ${esc(x.intent)}<br>[Cooked] ${esc(x.cooked)}</div><div class=\"fix-box\"><span data-ja=\"推奨:\" data-en=\"Action:\">Action:</span> <span data-ja=\"${esc(x.aja)}\" data-en=\"${esc(x.aen)}\">${esc(curLang==='ja'?x.aja:x.aen)}</span></div></div></td><td class=\"num\">${fmtMB(x.cur)}</td><td class=\"num c-ok\">${x.sav>0?'<strong>'+fmtMB(x.sav)+'</strong>':'\u2014'}</td></tr>`;}).join('');applyLang();}"));
	Html.Add(TEXT("function applyTreeControls(){const q=document.getElementById('tSearch').value.toLowerCase(),so=document.getElementById('tSort').value,tb=document.getElementById('treeBody'),rows=Array.from(tb.querySelectorAll('tr'));"));
	Html.Add(TEXT("rows.sort((a,b)=>{if(so==='save_desc')return Number(b.dataset.save)-Number(a.dataset.save);if(so==='err_desc')return Number(b.dataset.err)-Number(a.dataset.err);if(so==='name_asc')return a.dataset.folder.localeCompare(b.dataset.folder);return Number(b.dataset.size)-Number(a.dataset.size);});rows.forEach(r=>{r.style.display=(!q||r.dataset.folder.includes(q))?'':'none';tb.appendChild(r);});}"));
	Html.Add(TEXT("function switchTab(t){document.getElementById('viewFindings').style.display=(t==='findings')?'':'none';document.getElementById('viewTree').style.display=(t==='tree')?'':'none';document.getElementById('tabFindings').classList.toggle('active',t==='findings');document.getElementById('tabTree').classList.toggle('active',t==='tree');}"));
	Html.Add(TEXT("function applyLang(){document.querySelectorAll('[data-ja][data-en]').forEach(el=>{el.textContent=(curLang==='ja')?el.getAttribute('data-ja'):el.getAttribute('data-en');});const b=document.getElementById('bridgeStatus');if(b&&b.classList.contains('online'))setBridgeBadge(true,activePort);else if(b&&!probing)setBridgeBadge(false,0);} function toggleLang(){curLang=(curLang==='ja')?'en':'ja';renderPage();} applyFilters();probeBridge(false);"));
	Html.Add(TEXT("</script></body></html>"));

	const FString FinalHtml = FString::Join(Html, LINE_TERMINATOR);
	const bool bSavedTimestamped = FFileHelper::SaveStringToFile(FinalHtml, *OutHtmlFilePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FFileHelper::SaveStringToFile(FinalHtml, *LatestHtmlPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);

	UE_LOG(LogWcwCookRadar, Display, TEXT("Saved WCW Cook Radar reports: HTML='%s', JSON='%s'"), *OutHtmlFilePath, *OutJsonFilePath);
	return bSavedTimestamped;
}

#undef LOCTEXT_NAMESPACE
