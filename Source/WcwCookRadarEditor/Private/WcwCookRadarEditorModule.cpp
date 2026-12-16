// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#include "WcwCookRadarEditorModule.h"
#include "ContentBrowserMenuContexts.h"
#include "ContentBrowserModule.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "HAL/IConsoleManager.h"
#include "Async/Async.h"
#include "HAL/PlatformProcess.h"
#include "HttpPath.h"
#include "HttpServerModule.h"
#include "HttpServerRequest.h"
#include "HttpServerResponse.h"
#include "IHttpRouter.h"
#include "ISettingsModule.h"
#include "MessageLogModule.h"
#include "Misc/Paths.h"
#include "ToolMenus.h"
#include "WcwCookRadarEngine.h"
#include "WcwCookRadarReporter.h"
#include "WcwCookRadarRuleSet.h"
#include "WcwCookRadarSettings.h"

#define LOCTEXT_NAMESPACE "FWcwCookRadarEditorModule"

static FAutoConsoleCommand GCmdWcwCookRadarQuickSetup(
	TEXT("Wcw.CookRadar.QuickSetup"),
	TEXT("Creates /Game/WcwCookRadar/DA_WcwCookRadar_DefaultRules with starter rules and registers it in Project Settings."),
	FConsoleCommandDelegate::CreateStatic([]()
	{
		UWcwCookRadarRuleSet::ExecuteQuickSetup(/*bOpenAssetEditor=*/true, /*bShowNotificationLog=*/true);
	}));

static FAutoConsoleCommand GCmdWcwCookRadarRun(
	TEXT("Wcw.CookRadar.Run"),
	TEXT("Runs WCW Cook Radar audit. Usage: Wcw.CookRadar.Run [OptionalPlatformName] [OptionalContentFolder]"),
	FConsoleCommandWithArgsDelegate::CreateStatic([](const TArray<FString>& Args)
	{
		FWcwRadarRunOptions Options;
		Options.bOfferQuickSetupIfRuleSetMissing = true;
		if (Args.Num() >= 1 && !Args[0].IsEmpty())
		{
			Options.TargetPlatforms.Add(Args[0]);
		}
		if (Args.Num() >= 2 && !Args[1].IsEmpty())
		{
			Options.FolderFilters.Add(Args[1]);
			Options.bPreferCookedRegistry = false;
		}

		FWcwRadarAuditReport Report;
		if (FWcwCookRadarEngine::RunAudit(Options, Report))
		{
			FWcwCookRadarReporter::PublishToMessageLog(Report, /*bOpenMessageLogWindow=*/true);
			FString HtmlPath, JsonPath;
			FWcwCookRadarReporter::SaveJsonAndHtmlReports(Report, HtmlPath, JsonPath);
		}
	}));

static FAutoConsoleCommand GCmdWcwCookRadarOpen(
	TEXT("Wcw.CookRadar.Open"),
	TEXT("Opens an asset directly in Asset Editor and syncs Content Browser. Usage: Wcw.CookRadar.Open /Game/Path/Asset.Asset"),
	FConsoleCommandWithArgsDelegate::CreateStatic([](const TArray<FString>& Args)
	{
		if (Args.Num() >= 1)
		{
			FWcwCookRadarReporter::JumpToAssetInEditor(Args[0], /*bOpenAssetEditor=*/true);
		}
	}));

static FAutoConsoleCommand GCmdWcwCookRadarInspect(
	TEXT("Wcw.CookRadar.Inspect"),
	TEXT("Inspects resolved cooked specs across all platforms for an asset path. Usage: Wcw.CookRadar.Inspect /Game/Path/Asset.Asset"),
	FConsoleCommandWithArgsDelegate::CreateStatic([](const TArray<FString>& Args)
	{
		if (Args.Num() >= 1)
		{
			UObject* Obj = FSoftObjectPath(Args[0]).TryLoad();
			if (Obj)
			{
				TArray<FAssetData> Assets;
				Assets.Add(FAssetData(Obj));
				FWcwCookRadarEngine::InspectAssetsAcrossPlatforms(Assets, /*bOpenMessageLog=*/true);
			}
		}
	}));

static FAutoConsoleCommand GCmdWcwCookRadarLoadLatest(
	TEXT("Wcw.CookRadar.LoadLatestReport"),
	TEXT("Loads Saved/CookRadarReports/CookRadar_Latest.json into Message Log for clickable Editor navigation."),
	FConsoleCommandDelegate::CreateStatic([]()
	{
		FWcwCookRadarReporter::LoadJsonReportIntoMessageLog(
			FWcwCookRadarReporter::GetLatestJsonReportPath(),
			/*bOpenMessageLogWindow=*/true);
	}));

namespace WcwCookRadarHttpBridge
{
	static constexpr uint32 BridgePort = 38420;
	static TSharedPtr<IHttpRouter> Router;
	static FHttpRouteHandle OpenRouteHandle;
	static FHttpRouteHandle PingRouteHandle;

	static void ApplyCorsHeaders(FHttpServerResponse& Resp)
	{
		Resp.Headers.Add(TEXT("Access-Control-Allow-Origin"), { TEXT("*") });
		Resp.Headers.Add(TEXT("Access-Control-Allow-Methods"), { TEXT("GET, OPTIONS") });
		Resp.Headers.Add(TEXT("Access-Control-Allow-Headers"), { TEXT("*") });
		Resp.Headers.Add(TEXT("Access-Control-Allow-Private-Network"), { TEXT("true") });
	}

	static void Start()
	{
		FHttpServerModule& HttpModule = FHttpServerModule::Get();
		Router = HttpModule.GetHttpRouter(BridgePort);
		if (!Router.IsValid())
		{
			return;
		}

		OpenRouteHandle = Router->BindRoute(
			FHttpPath(TEXT("/open")),
			EHttpServerRequestVerbs::VERB_GET | EHttpServerRequestVerbs::VERB_OPTIONS,
			FHttpRequestHandler::CreateLambda([](const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete) -> bool
			{
				if (Request.Verb == EHttpServerRequestVerbs::VERB_OPTIONS)
				{
					TUniquePtr<FHttpServerResponse> Resp = FHttpServerResponse::Create(TEXT(""), TEXT("text/plain"));
					ApplyCorsHeaders(*Resp);
					OnComplete(MoveTemp(Resp));
					return true;
				}

				const FString* AssetParam = Request.QueryParams.Find(TEXT("asset"));
				const FString AssetPath = AssetParam ? *AssetParam : FString();
				if (!AssetPath.IsEmpty())
				{
					AsyncTask(ENamedThreads::GameThread, [AssetPath]()
					{
						FWcwCookRadarReporter::JumpToAssetInEditor(AssetPath, /*bOpenAssetEditor=*/true);
					});
				}

				TUniquePtr<FHttpServerResponse> Resp = FHttpServerResponse::Create(
					AssetPath.IsEmpty() ? TEXT("{\"ok\":false}") : TEXT("{\"ok\":true}"),
					TEXT("application/json"));
				ApplyCorsHeaders(*Resp);
				OnComplete(MoveTemp(Resp));
				return true;
			}));

		PingRouteHandle = Router->BindRoute(
			FHttpPath(TEXT("/ping")),
			EHttpServerRequestVerbs::VERB_GET | EHttpServerRequestVerbs::VERB_OPTIONS,
			FHttpRequestHandler::CreateLambda([](const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete) -> bool
			{
				TUniquePtr<FHttpServerResponse> Resp = FHttpServerResponse::Create(
					TEXT("{\"ok\":true,\"plugin\":\"WcwCookRadar\"}"),
					TEXT("application/json"));
				ApplyCorsHeaders(*Resp);
				OnComplete(MoveTemp(Resp));
				return true;
			}));

		HttpModule.StartAllListeners();
	}

	static void Stop()
	{
		if (Router.IsValid())
		{
			if (OpenRouteHandle.IsValid()) { Router->UnbindRoute(OpenRouteHandle); }
			if (PingRouteHandle.IsValid()) { Router->UnbindRoute(PingRouteHandle); }
		}
		OpenRouteHandle.Reset();
		PingRouteHandle.Reset();
		Router.Reset();
	}
}

void FWcwCookRadarEditorModule::StartLocalHttpBridge()
{
	WcwCookRadarHttpBridge::Start();
}

void FWcwCookRadarEditorModule::StopLocalHttpBridge()
{
	WcwCookRadarHttpBridge::Stop();
}

void FWcwCookRadarEditorModule::StartupModule()
{
	FMessageLogModule& MessageLogModule = FModuleManager::LoadModuleChecked<FMessageLogModule>(TEXT("MessageLog"));
	if (!MessageLogModule.IsRegisteredLogListing(FWcwCookRadarReporter::GetLogListingName()))
	{
		FMessageLogInitializationOptions InitOptions;
		InitOptions.bShowPages = true;
		InitOptions.bAllowClear = true;
		InitOptions.bShowFilters = true;
		InitOptions.bShowInLogWindow = true;
		MessageLogModule.RegisterLogListing(
			FWcwCookRadarReporter::GetLogListingName(),
			LOCTEXT("WcwCookRadarLogLabel", "WCW Cook Radar"),
			InitOptions);
	}

	if (!IsRunningCommandlet())
	{
		UToolMenus::RegisterStartupCallback(
			FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FWcwCookRadarEditorModule::RegisterMenus));
		RegisterContentBrowserFolderExtender();
		StartLocalHttpBridge();
	}
}

void FWcwCookRadarEditorModule::ShutdownModule()
{
	if (!IsRunningCommandlet())
	{
		StopLocalHttpBridge();
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
		UnregisterContentBrowserFolderExtender();
	}
}

void FWcwCookRadarEditorModule::RegisterAssetContextMenuFor(const TCHAR* MenuName)
{
	if (UToolMenu* AssetMenu = UToolMenus::Get()->ExtendMenu(MenuName))
	{
		FToolMenuSection& Section = AssetMenu->FindOrAddSection(TEXT("GetAssetActions"));
		Section.AddDynamicEntry(TEXT("WcwCookRadarAssetActions"), FNewToolMenuSectionDelegate::CreateLambda([](FToolMenuSection& InSection)
		{
			const UContentBrowserAssetContextMenuContext* Context = InSection.FindContext<UContentBrowserAssetContextMenuContext>();
			if (!Context || Context->SelectedAssets.Num() == 0)
			{
				return;
			}

			const TArray<FAssetData> SelectedAssets = Context->SelectedAssets;

			InSection.AddMenuEntry(
				TEXT("WcwInspectCookedSpec"),
				LOCTEXT("WcwInspectCookedSpecLabel", "WCW Cook Radar: Inspect Cooked Spec (All Platforms)"),
				LOCTEXT("WcwInspectCookedSpecTip", "Displays resolved Cooked Spec (Format/Mips/VRAM or MinLOD/Triangles/Nanite/Collision) across all platforms in Message Log."),
				FSlateIcon(),
				FUIAction(FExecuteAction::CreateLambda([SelectedAssets]()
				{
					FWcwCookRadarEngine::InspectAssetsAcrossPlatforms(SelectedAssets, /*bOpenMessageLog=*/true);
				})));

			InSection.AddMenuEntry(
				TEXT("WcwAuditSelectedAssets"),
				LOCTEXT("WcwAuditSelectedAssetsLabel", "WCW Cook Radar: Audit Selected Asset(s)"),
				LOCTEXT("WcwAuditSelectedAssetsTip", "Audits selected Texture/Mesh asset(s) against ActiveRuleSet and shows clickable results in Message Log."),
				FSlateIcon(),
				FUIAction(FExecuteAction::CreateLambda([SelectedAssets]()
				{
					FWcwRadarRunOptions Opts;
					Opts.ExplicitAssets = SelectedAssets;
					Opts.bWarnOnZeroMatchRules = false;
					Opts.bOfferQuickSetupIfRuleSetMissing = true;
					FWcwRadarAuditReport Report;
					if (FWcwCookRadarEngine::RunAudit(Opts, Report))
					{
						FWcwCookRadarReporter::PublishToMessageLog(Report, /*bOpenMessageLogWindow=*/true);
					}
				})));
		}));
	}
}

void FWcwCookRadarEditorModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);

	if (UToolMenu* ToolsMenu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools")))
	{
		FToolMenuSection& Section = ToolsMenu->FindOrAddSection(TEXT("WcwExpansion"));
		Section.Label = LOCTEXT("WcwExpansionSection", "WCW Expansion");

		Section.AddSubMenu(
			TEXT("WcwCookRadarSubMenu"),
			LOCTEXT("WcwCookRadarMenuTitle", "WCW Cook Radar"),
			LOCTEXT("WcwCookRadarMenuTooltip", "1-click setup, cook-time Texture/Mesh spec auditing, and clickable issue navigation."),
			FNewToolMenuDelegate::CreateLambda([](UToolMenu* SubMenu)
			{
				FToolMenuSection& SetupSec = SubMenu->AddSection(TEXT("Onboarding"), LOCTEXT("RadarOnboarding", "Quick Setup & Rules"));

				SetupSec.AddMenuEntry(
					TEXT("QuickSetupDefaultRuleSet"),
					LOCTEXT("QuickSetupLabel", "Quick Setup: Create & Register Default RuleSet"),
					LOCTEXT("QuickSetupTip", "Creates /Game/WcwCookRadar/DA_WcwCookRadar_DefaultRules with 5 starter Texture/Mesh rules, registers it in Project Settings, and opens it."),
					FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([]()
					{
						UWcwCookRadarRuleSet::ExecuteQuickSetup(/*bOpenAssetEditor=*/true, /*bShowNotificationLog=*/true);
					})));

				SetupSec.AddMenuEntry(
					TEXT("OpenActiveRuleSet"),
					LOCTEXT("OpenActiveRuleSetLabel", "Open Active RuleSet..."),
					LOCTEXT("OpenActiveRuleSetTip", "Opens the currently registered ActiveRuleSet DataAsset (or runs Quick Setup if not yet configured)."),
					FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([]()
					{
						const UWcwCookRadarSettings* Settings = GetDefault<UWcwCookRadarSettings>();
						if (Settings && !Settings->ActiveRuleSet.IsNull())
						{
							if (UWcwCookRadarRuleSet* Loaded = Settings->ActiveRuleSet.LoadSynchronous())
							{
								FWcwCookRadarReporter::JumpToAssetInEditor(Loaded->GetPathName(), /*bOpenAssetEditor=*/true);
								return;
							}
						}
						UWcwCookRadarRuleSet::ExecuteQuickSetup(/*bOpenAssetEditor=*/true, /*bShowNotificationLog=*/true);
					})));

				FToolMenuSection& SubSec = SubMenu->AddSection(TEXT("Actions"), LOCTEXT("RadarActions", "Audit & Navigation"));

				SubSec.AddMenuEntry(
					TEXT("RunActiveAudit"),
					LOCTEXT("RunActiveAuditLabel", "Run Audit Now (Active RuleSet)"),
					LOCTEXT("RunActiveAuditTip", "Evaluates ActiveRuleSet across Texture2D, StaticMesh, and SkeletalMesh assets and opens clickable findings."),
					FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([]()
					{
						FWcwRadarRunOptions Opts;
						Opts.bOfferQuickSetupIfRuleSetMissing = true;
						FWcwRadarAuditReport Report;
						if (FWcwCookRadarEngine::RunAudit(Opts, Report))
						{
							FWcwCookRadarReporter::PublishToMessageLog(Report, /*bOpenMessageLogWindow=*/true);
							FString HtmlPath, JsonPath;
							if (FWcwCookRadarReporter::SaveJsonAndHtmlReports(Report, HtmlPath, JsonPath))
							{
								const UWcwCookRadarSettings* Settings = GetDefault<UWcwCookRadarSettings>();
								if (Settings && Settings->bAutoOpenHtmlReportInEditor)
								{
									FPlatformProcess::LaunchFileInDefaultExternalApplication(*HtmlPath);
								}
							}
						}
					})));

				SubSec.AddMenuEntry(
					TEXT("LoadLatestCookReport"),
					LOCTEXT("LoadLatestCookReportLabel", "Load Latest Cook Report into Message Log"),
					LOCTEXT("LoadLatestCookReportTip", "Loads CookRadar_Latest.json from UAT/CI cook so you can jump to offending assets in 1 click."),
					FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([]()
					{
						FWcwCookRadarReporter::LoadJsonReportIntoMessageLog(
							FWcwCookRadarReporter::GetLatestJsonReportPath(),
							/*bOpenMessageLogWindow=*/true);
					})));

				SubSec.AddMenuEntry(
					TEXT("OpenLatestHtml"),
					LOCTEXT("OpenLatestHtmlLabel", "Open Latest HTML Dashboard"),
					LOCTEXT("OpenLatestHtmlTip", "Opens Saved/CookRadarReports/CookRadar_Latest.html in your web browser."),
					FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([]()
					{
						const FString Path = FWcwCookRadarReporter::GetLatestHtmlReportPath();
						if (FPaths::FileExists(Path))
						{
							FPlatformProcess::LaunchFileInDefaultExternalApplication(*Path);
						}
					})));

				SubSec.AddMenuEntry(
					TEXT("OpenRadarSettings"),
					LOCTEXT("OpenRadarSettingsLabel", "Open WCW Cook Radar Settings..."),
					LOCTEXT("OpenRadarSettingsTip", "Opens Project Settings -> WcwExpansion -> WCW Cook Radar."),
					FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([]()
					{
						if (ISettingsModule* SettingsModule = FModuleManager::GetModulePtr<ISettingsModule>(TEXT("Settings")))
						{
							if (const UWcwCookRadarSettings* S = GetDefault<UWcwCookRadarSettings>())
							{
								SettingsModule->ShowViewer(S->GetContainerName(), S->GetCategoryName(), S->GetSectionName());
							}
						}
					})));
			}));
	}

	RegisterAssetContextMenuFor(TEXT("ContentBrowser.AssetContextMenu.Texture"));
	RegisterAssetContextMenuFor(TEXT("ContentBrowser.AssetContextMenu.StaticMesh"));
	RegisterAssetContextMenuFor(TEXT("ContentBrowser.AssetContextMenu.SkeletalMesh"));
}

void FWcwCookRadarEditorModule::RegisterContentBrowserFolderExtender()
{
	FContentBrowserModule& CBModule = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"));
	TArray<FContentBrowserMenuExtender_SelectedPaths>& Extenders = CBModule.GetAllPathViewContextMenuExtenders();

	Extenders.Add(FContentBrowserMenuExtender_SelectedPaths::CreateLambda([](const TArray<FString>& SelectedPaths)
	{
		TSharedRef<FExtender> Extender = MakeShared<FExtender>();
		if (SelectedPaths.Num() > 0)
		{
			Extender->AddMenuExtension(
				TEXT("PathContextBulkOperations"),
				EExtensionHook::After,
				nullptr,
				FMenuExtensionDelegate::CreateLambda([SelectedPaths](FMenuBuilder& MenuBuilder)
				{
					MenuBuilder.AddMenuEntry(
						LOCTEXT("WcwAuditFolderLabel", "WCW Cook Radar: Audit Folder"),
						LOCTEXT("WcwAuditFolderTip", "Audits Texture2D, StaticMesh, and SkeletalMesh assets under the selected folder(s) using ActiveRuleSet."),
						FSlateIcon(),
						FUIAction(FExecuteAction::CreateLambda([SelectedPaths]()
						{
							FWcwRadarRunOptions Opts;
							Opts.FolderFilters = SelectedPaths;
							Opts.bPreferCookedRegistry = false;
							Opts.bWarnOnZeroMatchRules = false;
							Opts.bOfferQuickSetupIfRuleSetMissing = true;
							FWcwRadarAuditReport Report;
							if (FWcwCookRadarEngine::RunAudit(Opts, Report))
							{
								FWcwCookRadarReporter::PublishToMessageLog(Report, /*bOpenMessageLogWindow=*/true);
							}
						})));
				}));
		}
		return Extender;
	}));

	FolderExtenderDelegateHandle = Extenders.Last().GetHandle();
}

void FWcwCookRadarEditorModule::UnregisterContentBrowserFolderExtender()
{
	if (FModuleManager::Get().IsModuleLoaded(TEXT("ContentBrowser")) && FolderExtenderDelegateHandle.IsValid())
	{
		FContentBrowserModule& CBModule = FModuleManager::GetModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"));
		TArray<FContentBrowserMenuExtender_SelectedPaths>& Extenders = CBModule.GetAllPathViewContextMenuExtenders();
		Extenders.RemoveAll([this](const FContentBrowserMenuExtender_SelectedPaths& Delegate)
		{
			return Delegate.GetHandle() == FolderExtenderDelegateHandle;
		});
		FolderExtenderDelegateHandle.Reset();
	}
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FWcwCookRadarEditorModule, WcwCookRadarEditor)
