// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#include "WcwCookRadarEngine.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/AssetRegistryState.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "Interfaces/ITargetPlatform.h"
#include "Interfaces/ITargetPlatformManagerModule.h"
#include "Logging/MessageLog.h"
#include "Logging/TokenizedMessage.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/DateTime.h"
#include "Misc/MessageDialog.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopedSlowTask.h"
#include "Modules/ModuleManager.h"
#include "UObject/UnrealType.h"
#include "WcwCookRadarLocale.h"
#include "WcwCookRadarReporter.h"
#include "WcwCookRadarRuleSet.h"
#include "WcwCookRadarSettings.h"
#include "WcwMaterialSpecResolver.h"
#include "WcwMeshSpecResolver.h"
#include "WcwTextureSpecResolver.h"
#include "Materials/Material.h"

DEFINE_LOG_CATEGORY(LogWcwCookRadar);

#define LOCTEXT_NAMESPACE "WcwCookRadarEngine"

namespace WcwRadarEngineInternal
{
	static int32 SeveritySortRank(EWcwRadarSeverity Sev)
	{
		switch (Sev)
		{
		case EWcwRadarSeverity::Error:   return 0;
		case EWcwRadarSeverity::Warning: return 1;
		case EWcwRadarSeverity::Info:    return 2;
		default:                         return 3;
		}
	}

	static void AddNormalizedNeverCookPath(const FString& RawIn, TArray<FString>& OutPrefixes)
	{
		FString Clean = RawIn;
		Clean.TrimStartAndEndInline();
		if (Clean.EndsWith(TEXT(")")))
		{
			Clean.LeftChopInline(1);
		}
		Clean.TrimQuotesInline();
		Clean.TrimStartAndEndInline();
		if (Clean.IsEmpty())
		{
			return;
		}
		if (!Clean.StartsWith(TEXT("/")))
		{
			Clean = TEXT("/Game/") + Clean;
		}
		if (!Clean.EndsWith(TEXT("/")))
		{
			Clean.AppendChar(TEXT('/'));
		}
		OutPrefixes.AddUnique(Clean);
	}

	static void ParseIniNeverCookEntries(const TArray<FString>& RawEntries, TArray<FString>& OutPrefixes)
	{
		for (const FString& Entry : RawEntries)
		{
			FString ExtractedPath;
			if (!FParse::Value(*Entry, TEXT("Path="), ExtractedPath))
			{
				const int32 EqIdx = Entry.Find(TEXT("Path="), ESearchCase::IgnoreCase);
				if (EqIdx != INDEX_NONE)
				{
					ExtractedPath = Entry.Mid(EqIdx + 5);
				}
				else
				{
					ExtractedPath = Entry;
				}
			}
			AddNormalizedNeverCookPath(ExtractedPath, OutPrefixes);
		}
	}

	/**
	 * Gathers DirectoriesToNeverCook without linking MinimalAPI ProjectPackagingSettings symbols.
	 */
	static TArray<FString> GatherNeverCookPrefixes(const ITargetPlatform* TargetPlatform)
	{
		TArray<FString> Prefixes;

		if (UClass* PackagingSettingsClass = FindObject<UClass>(nullptr, TEXT("/Script/UnrealEd.ProjectPackagingSettings")))
		{
			if (const UObject* CDO = PackagingSettingsClass->GetDefaultObject())
			{
				if (const FArrayProperty* ArrayProp = CastField<FArrayProperty>(PackagingSettingsClass->FindPropertyByName(TEXT("DirectoriesToNeverCook"))))
				{
					if (const FStructProperty* InnerStruct = CastField<FStructProperty>(ArrayProp->Inner))
					{
						if (InnerStruct->Struct && InnerStruct->Struct->GetFName() == FName(TEXT("DirectoryPath")))
						{
							if (const FStrProperty* PathProp = FindFProperty<FStrProperty>(InnerStruct->Struct, TEXT("Path")))
							{
								FScriptArrayHelper ArrayHelper(ArrayProp, ArrayProp->ContainerPtrToValuePtr<void>(CDO));
								for (int32 Idx = 0; Idx < ArrayHelper.Num(); ++Idx)
								{
									if (const void* ElemPtr = ArrayHelper.GetRawPtr(Idx))
									{
										AddNormalizedNeverCookPath(PathProp->GetPropertyValue_InContainer(ElemPtr), Prefixes);
									}
								}
							}
						}
					}
				}
			}
		}

		if (GConfig)
		{
			TArray<FString> HostEntries;
			GConfig->GetArray(TEXT("/Script/UnrealEd.ProjectPackagingSettings"), TEXT("DirectoriesToNeverCook"), HostEntries, GGameIni);
			ParseIniNeverCookEntries(HostEntries, Prefixes);
		}

		if (TargetPlatform)
		{
			if (FConfigCacheIni* PlatConfig = TargetPlatform->GetConfigSystem())
			{
				TArray<FString> PlatEntries;
				PlatConfig->GetArray(TEXT("/Script/UnrealEd.ProjectPackagingSettings"), TEXT("DirectoriesToNeverCook"), PlatEntries, TEXT("Game"));
				ParseIniNeverCookEntries(PlatEntries, Prefixes);
			}
		}

		return Prefixes;
	}

	static TArray<FString> GatherAlwaysCookPrefixes()
	{
		TArray<FString> Prefixes;
		if (UClass* PackagingSettingsClass = FindObject<UClass>(nullptr, TEXT("/Script/UnrealEd.ProjectPackagingSettings")))
		{
			if (const UObject* CDO = PackagingSettingsClass->GetDefaultObject())
			{
				if (const FArrayProperty* ArrayProp = CastField<FArrayProperty>(PackagingSettingsClass->FindPropertyByName(TEXT("DirectoriesToAlwaysCook"))))
				{
					if (const FStructProperty* InnerStruct = CastField<FStructProperty>(ArrayProp->Inner))
					{
						if (InnerStruct->Struct && InnerStruct->Struct->GetFName() == FName(TEXT("DirectoryPath")))
						{
							if (const FStrProperty* PathProp = FindFProperty<FStrProperty>(InnerStruct->Struct, TEXT("Path")))
							{
								FScriptArrayHelper ArrayHelper(ArrayProp, ArrayProp->ContainerPtrToValuePtr<void>(CDO));
								for (int32 Idx = 0; Idx < ArrayHelper.Num(); ++Idx)
								{
									if (const void* ElemPtr = ArrayHelper.GetRawPtr(Idx))
									{
										AddNormalizedNeverCookPath(PathProp->GetPropertyValue_InContainer(ElemPtr), Prefixes);
									}
								}
							}
						}
					}
				}
			}
		}
		if (GConfig)
		{
			TArray<FString> Entries;
			GConfig->GetArray(TEXT("/Script/UnrealEd.ProjectPackagingSettings"), TEXT("DirectoriesToAlwaysCook"), Entries, GGameIni);
			ParseIniNeverCookEntries(Entries, Prefixes);
		}
		return Prefixes;
	}

	static bool IsUnderAnyPrefix(const FString& PackageName, const TArray<FString>& Prefixes)
	{
		for (const FString& Prefix : Prefixes)
		{
			if (PackageName.StartsWith(Prefix, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}
}

bool FWcwCookRadarEngine::TryFindCookedAssetRegistryPath(const FString& PlatformName, FString& OutBinPath)
{
	const FString ProjectName = FApp::GetProjectName();
	const TArray<FString> CandidatePaths = {
		FPaths::ProjectSavedDir() / TEXT("Cooked") / PlatformName / ProjectName / TEXT("Metadata/DevelopmentAssetRegistry.bin"),
		FPaths::ProjectSavedDir() / TEXT("Cooked") / PlatformName / TEXT("Metadata/DevelopmentAssetRegistry.bin")
	};

	for (const FString& Path : CandidatePaths)
	{
		if (FPaths::FileExists(Path))
		{
			OutBinPath = FPaths::ConvertRelativePathToFull(Path);
			return true;
		}
	}
	return false;
}

bool FWcwCookRadarEngine::RunAudit(const FWcwRadarRunOptions& Options, FWcwRadarAuditReport& OutReport)
{
	OutReport = FWcwRadarAuditReport();
	OutReport.GeneratedAtIso8601 = FDateTime::Now().ToIso8601();
	OutReport.ProjectName = FApp::GetProjectName();
	OutReport.LanguageCode = FWcwCookRadarLocale::GetEffectiveLanguageCode();
	OutReport.bWarnOnZeroMatchRules = Options.bWarnOnZeroMatchRules && (Options.FolderFilters.Num() == 0) && (Options.ExplicitAssets.Num() == 0);

	const UWcwCookRadarSettings* Settings = GetDefault<UWcwCookRadarSettings>();
	if (Settings && !Settings->bEnableCookRadar)
	{
		UE_LOG(LogWcwCookRadar, Display, TEXT("WCW Cook Radar is disabled via WcwExpansion Project Settings."));
		return false;
	}

	const UWcwCookRadarRuleSet* RuleSet = Options.RuleSet;
	if (!RuleSet && Settings && !Settings->ActiveRuleSet.IsNull())
	{
		RuleSet = Settings->ActiveRuleSet.LoadSynchronous();
	}

	if (!RuleSet && Options.bOfferQuickSetupIfRuleSetMissing && !IsRunningCommandlet())
	{
		const EAppReturnType::Type Choice = FMessageDialog::Open(
			EAppMsgType::YesNo,
			FText::FromString(FWcwCookRadarLocale::Pick(
				TEXT("WCW Cook Radar の ActiveRuleSet がまだ設定されていません。\n\n標準ルールセット (/Game/WcwCookRadar/DA_WcwCookRadar_DefaultRules) を自動作成して Project Settings に登録し、このまま監査を実行しますか？"),
				TEXT("WCW Cook Radar ActiveRuleSet is not configured yet.\n\nCreate and register the default RuleSet (/Game/WcwCookRadar/DA_WcwCookRadar_DefaultRules) in Project Settings and run the audit now?"))));
		if (Choice == EAppReturnType::Yes)
		{
			RuleSet = UWcwCookRadarRuleSet::ExecuteQuickSetup(/*bOpenAssetEditor=*/false, /*bShowNotificationLog=*/false);
		}
	}

	if (!RuleSet)
	{
		UE_LOG(LogWcwCookRadar, Warning, TEXT("No ActiveRuleSet configured for WCW Cook Radar."));
		return false;
	}

	OutReport.RuleSetPath = RuleSet->GetPathName();

	TArray<FWcwCookRadarRule> EffectiveRules;
	RuleSet->GatherEffectiveRules(EffectiveRules);

	TArray<FWcwCookRadarExceptionEntry> ResolvedExceptions;
	RuleSet->GatherResolvedExceptions(ResolvedExceptions);
	TMultiMap<FString, FName> ExceptionMap;
	for (const FWcwCookRadarExceptionEntry& Ex : ResolvedExceptions)
	{
		if (Ex.AssetPath.IsValid())
		{
			const FString Pkg = FPackageName::ObjectPathToPackageName(Ex.AssetPath.ToString());
			ExceptionMap.Add(Pkg, Ex.RuleId);
		}
	}
	auto IsFindingExcluded = [&ExceptionMap](const FString& AssetObjPath, FName RuleId) -> bool
	{
		if (ExceptionMap.Num() == 0) { return false; }
		const FString Pkg = FPackageName::ObjectPathToPackageName(AssetObjPath);
		TArray<FName> ExemptRuleIds;
		ExceptionMap.MultiFind(Pkg, ExemptRuleIds);
		for (const FName& ExemptId : ExemptRuleIds)
		{
			if (ExemptId.IsNone() || ExemptId == RuleId)
			{
				return true;
			}
		}
		return false;
	};
	if (EffectiveRules.Num() == 0)
	{
		UE_LOG(LogWcwCookRadar, Warning, TEXT("RuleSet '%s' contains 0 enabled rules."), *OutReport.RuleSetPath);
		return false;
	}

	bool bScanTextures = false;
	bool bScanStaticMeshes = false;
	bool bScanSkeletalMeshes = false;
	bool bScanMaterials = false;

	TMap<FName, int32> RuleStatIndexMap;
	TMap<FName, TSet<FName>> RuleMatchedPackagesMap;
	for (const FWcwCookRadarRule& Rule : EffectiveRules)
	{
		const int32 StatIdx = OutReport.RuleStats.AddDefaulted();
		OutReport.RuleStats[StatIdx].RuleId = Rule.RuleId;
		OutReport.RuleStats[StatIdx].RuleName = Rule.RuleName;
		OutReport.RuleStats[StatIdx].AssetTypeLabel = WcwCookRadarUtils::AssetTypeToDisplayLabel(Rule.TargetAssetType);
		RuleStatIndexMap.Add(Rule.RuleId, StatIdx);

		switch (Rule.TargetAssetType)
		{
		case EWcwRadarAssetType::Texture2D:    bScanTextures = true; break;
		case EWcwRadarAssetType::StaticMesh:   bScanStaticMeshes = true; break;
		case EWcwRadarAssetType::SkeletalMesh: bScanSkeletalMeshes = true; break;
		case EWcwRadarAssetType::Material:     bScanMaterials = true; break;
		}
	}

	ITargetPlatformManagerModule* TPM = FModuleManager::GetModulePtr<ITargetPlatformManagerModule>(TEXT("TargetPlatform"));
	if (!TPM)
	{
		TPM = &FModuleManager::LoadModuleChecked<ITargetPlatformManagerModule>(TEXT("TargetPlatform"));
	}
	if (!TPM)
	{
		return false;
	}

	TArray<FString> RequestedPlatformNames = Options.TargetPlatforms;
	if (RequestedPlatformNames.Num() == 0 && Settings)
	{
		RequestedPlatformNames = Settings->DefaultTargetPlatforms;
	}
	if (RequestedPlatformNames.Num() == 0)
	{
		if (const ITargetPlatform* RunningPlat = TPM->GetRunningTargetPlatform())
		{
			RequestedPlatformNames.Add(RunningPlat->PlatformName());
		}
	}

	TArray<const ITargetPlatform*> ResolvedPlatforms;
	for (const FString& Name : RequestedPlatformNames)
	{
		if (const ITargetPlatform* Found = TPM->FindTargetPlatform(*Name))
		{
			ResolvedPlatforms.AddUnique(Found);
			OutReport.AuditedPlatforms.AddUnique(Found->PlatformName());
		}
		else
		{
			UE_LOG(LogWcwCookRadar, Warning, TEXT("TargetPlatform '%s' was not found in this engine installation."), *Name);
		}
	}

	if (ResolvedPlatforms.Num() == 0)
	{
		if (const ITargetPlatform* RunningPlat = TPM->GetRunningTargetPlatform())
		{
			ResolvedPlatforms.Add(RunningPlat);
			OutReport.AuditedPlatforms.Add(RunningPlat->PlatformName());
		}
	}

	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	IAssetRegistry& EditorRegistry = AssetRegistryModule.Get();
	if (IsRunningCommandlet())
	{
		EditorRegistry.SearchAllAssets(/*bSynchronousSearch=*/true);
	}

	TArray<FString> CleanFolderFilters;
	for (const FString& RawFolder : Options.FolderFilters)
	{
		if (!RawFolder.IsEmpty())
		{
			FString Clean = RawFolder;
			if (!Clean.EndsWith(TEXT("/")))
			{
				Clean.AppendChar(TEXT('/'));
			}
			CleanFolderFilters.Add(Clean);
		}
	}

	const FTopLevelAssetPath Texture2DClassPath = UTexture2D::StaticClass()->GetClassPathName();
	const FTopLevelAssetPath StaticMeshClassPath = UStaticMesh::StaticClass()->GetClassPathName();
	const FTopLevelAssetPath SkeletalMeshClassPath = USkeletalMesh::StaticClass()->GetClassPathName();
	const FTopLevelAssetPath MaterialClassPath = UMaterial::StaticClass()->GetClassPathName();

	const TArray<FString> AlwaysCookPrefixes = WcwRadarEngineInternal::GatherAlwaysCookPrefixes();
	const bool bFilterAlwaysCookOnly = Settings && (Settings->CookScopeMode == EWcwRadarCookScopeMode::AlwaysCookDirectoriesOnly)
		&& AlwaysCookPrefixes.Num() > 0 && Options.FolderFilters.Num() == 0 && Options.ExplicitAssets.Num() == 0;

	TMap<FString, int64> AssetMaxBytesMap;
	TMap<FString, FWcwRadarFolderStat> FolderStatMap;
	TSet<FName> UniqueScannedPackages;
	TSet<FName> UniqueScannedTextures;
	TSet<FName> UniqueScannedStaticMeshes;
	TSet<FName> UniqueScannedSkeletalMeshes;
	TSet<FName> UniqueScannedMaterials;

	bool bHasPlatformSpecificMaterialRule = false;
	for (const FWcwCookRadarRule& Rule : EffectiveRules)
	{
		if (Rule.TargetAssetType == EWcwRadarAssetType::Material && Rule.TargetPlatforms.Num() > 0)
		{
			bHasPlatformSpecificMaterialRule = true;
			break;
		}
	}

	const bool bUseSelectiveLoad = (!Settings || Settings->bSelectiveLoadPruneUnmatchedAssets);

	// Shared uncooked Editor AssetRegistry query (executed at most ONCE across all platforms instead of N times)
	bool bQueriedSharedEditorAssets = false;
	TArray<FAssetData> SharedEditorCandidateAssets;
	auto GetSharedEditorCandidates = [&]() -> const TArray<FAssetData>&
	{
		if (!bQueriedSharedEditorAssets)
		{
			bQueriedSharedEditorAssets = true;
			FARFilter Filter;
			if (CleanFolderFilters.Num() > 0)
			{
				for (const FString& Folder : CleanFolderFilters)
				{
					FString NoTrailing = Folder.LeftChop(1);
					Filter.PackagePaths.Add(*NoTrailing);
				}
			}
			else
			{
				Filter.PackagePaths.Add(TEXT("/Game"));
			}
			if (bScanTextures)       { Filter.ClassPaths.Add(Texture2DClassPath); }
			if (bScanStaticMeshes)   { Filter.ClassPaths.Add(StaticMeshClassPath); }
			if (bScanSkeletalMeshes) { Filter.ClassPaths.Add(SkeletalMeshClassPath); }
			if (bScanMaterials)      { Filter.ClassPaths.Add(MaterialClassPath); }
			Filter.bRecursivePaths = true;
			EditorRegistry.GetAssets(Filter, SharedEditorCandidateAssets);
		}
		return SharedEditorCandidateAssets;
	};

	struct FWcwAssetAuditWorkItem
	{
		FAssetData AssetData;
		EWcwRadarAssetType AssetType = EWcwRadarAssetType::Texture2D;
		TArray<int32, TInlineAllocator<8>> ActivePlatformIndices;
	};

	TArray<FWcwAssetAuditWorkItem> WorkItems;
	TMap<FSoftObjectPath, int32> WorkItemIndexByPath;

	for (int32 PlatIdx = 0; PlatIdx < ResolvedPlatforms.Num(); ++PlatIdx)
	{
		const ITargetPlatform* Platform = ResolvedPlatforms[PlatIdx];
		if (!Platform)
		{
			continue;
		}

		const FString PlatName = Platform->PlatformName();
		const bool bScanMaterialsThisPlatform = bScanMaterials && (PlatIdx == 0 || bHasPlatformSpecificMaterialRule);

		TArray<FAssetData> CookedCandidates;
		const TArray<FAssetData>* PlatformCandidatesPtr = nullptr;

		if (Options.ExplicitAssets.Num() > 0)
		{
			PlatformCandidatesPtr = &Options.ExplicitAssets;
		}
		else
		{
			bool bLoadedCookedBin = false;
			FString CookedBinPath;
			if (Options.bPreferCookedRegistry && CleanFolderFilters.Num() == 0 && TryFindCookedAssetRegistryPath(PlatName, CookedBinPath))
			{
				FAssetRegistryState CookedState;
				if (FAssetRegistryState::LoadFromDisk(*CookedBinPath, FAssetRegistryLoadOptions(), CookedState))
				{
					OutReport.bUsedCookedAssetRegistry = true;
					bLoadedCookedBin = true;
					CookedState.EnumerateAllAssets(TSet<FName>(), [&CookedCandidates](const FAssetData& AssetData)
					{
						if (AssetData.PackageName.ToString().StartsWith(TEXT("/Game/"), ESearchCase::IgnoreCase))
						{
							CookedCandidates.Add(AssetData);
						}
						return true;
					});
					UE_LOG(LogWcwCookRadar, Display, TEXT("[%s] Loaded %d cooked /Game/ assets from '%s'."),
						*PlatName, CookedCandidates.Num(), *CookedBinPath);
					PlatformCandidatesPtr = &CookedCandidates;
				}
			}

			if (!bLoadedCookedBin)
			{
				PlatformCandidatesPtr = &GetSharedEditorCandidates();
			}
		}

		if (!PlatformCandidatesPtr)
		{
			continue;
		}

		const TArray<FString> NeverCookPrefixes = WcwRadarEngineInternal::GatherNeverCookPrefixes(Platform);
		TSet<FSoftObjectPath> SeenAssetsThisPlatform;
		SeenAssetsThisPlatform.Reserve(PlatformCandidatesPtr->Num());

		for (const FAssetData& Asset : *PlatformCandidatesPtr)
		{
			const FSoftObjectPath ObjPath = Asset.GetSoftObjectPath();
			if (SeenAssetsThisPlatform.Contains(ObjPath))
			{
				continue;
			}
			SeenAssetsThisPlatform.Add(ObjPath);

			EWcwRadarAssetType ResolvedType = EWcwRadarAssetType::Texture2D;
			const bool bIsTex = (Asset.AssetClassPath == Texture2DClassPath);
			const bool bIsSM  = (Asset.AssetClassPath == StaticMeshClassPath);
			const bool bIsSKM = (Asset.AssetClassPath == SkeletalMeshClassPath);
			const bool bIsMat = (Asset.AssetClassPath == MaterialClassPath);

			if (bIsTex)       { ResolvedType = EWcwRadarAssetType::Texture2D; }
			else if (bIsSM)   { ResolvedType = EWcwRadarAssetType::StaticMesh; }
			else if (bIsSKM)  { ResolvedType = EWcwRadarAssetType::SkeletalMesh; }
			else if (bIsMat)  { ResolvedType = EWcwRadarAssetType::Material; }
			else
			{
				continue;
			}

			if (Options.ExplicitAssets.Num() == 0)
			{
				const FString PkgFolderWithSlash = Asset.PackagePath.ToString() + TEXT("/");
				if (!PkgFolderWithSlash.StartsWith(TEXT("/Game/"), ESearchCase::IgnoreCase))
				{
					continue;
				}
				if (WcwRadarEngineInternal::IsUnderAnyPrefix(PkgFolderWithSlash, NeverCookPrefixes))
				{
					continue;
				}
				// UE excludes /Game/Developers/ from cooking unless explicitly forced
				if (PkgFolderWithSlash.StartsWith(TEXT("/Game/Developers/"), ESearchCase::IgnoreCase) &&
					!WcwRadarEngineInternal::IsUnderAnyPrefix(PkgFolderWithSlash, CleanFolderFilters) &&
					!WcwRadarEngineInternal::IsUnderAnyPrefix(PkgFolderWithSlash, AlwaysCookPrefixes))
				{
					continue;
				}
				if (CleanFolderFilters.Num() > 0 && !WcwRadarEngineInternal::IsUnderAnyPrefix(PkgFolderWithSlash, CleanFolderFilters))
				{
					continue;
				}
				if (bFilterAlwaysCookOnly && !WcwRadarEngineInternal::IsUnderAnyPrefix(PkgFolderWithSlash, AlwaysCookPrefixes))
				{
					continue;
				}

				const bool bWantTex = bScanTextures && bIsTex;
				const bool bWantSM  = bScanStaticMeshes && bIsSM;
				const bool bWantSKM = bScanSkeletalMeshes && bIsSKM;
				const bool bWantMat = bScanMaterialsThisPlatform && bIsMat;
				if (!bWantTex && !bWantSM && !bWantSKM && !bWantMat)
				{
					continue;
				}
			}

			if (const int32* ExistingWorkIdx = WorkItemIndexByPath.Find(ObjPath))
			{
				WorkItems[*ExistingWorkIdx].ActivePlatformIndices.AddUnique(PlatIdx);
			}
			else
			{
				const int32 NewWorkIdx = WorkItems.AddDefaulted();
				WorkItems[NewWorkIdx].AssetData = Asset;
				WorkItems[NewWorkIdx].AssetType = ResolvedType;
				WorkItems[NewWorkIdx].ActivePlatformIndices.Add(PlatIdx);
				WorkItemIndexByPath.Add(ObjPath, NewWorkIdx);
			}
		}
	}

	const FString JoinedPlatLabel = FString::Join(OutReport.AuditedPlatforms, TEXT(", "));
	FScopedSlowTask SlowTask(
		(float)WorkItems.Num(),
		FText::Format(LOCTEXT("AuditingUnifiedAssets", "WCW Cook Radar: Auditing {0} unique assets ({1})..."),
			FText::AsNumber(WorkItems.Num()),
			FText::FromString(JoinedPlatLabel)));
	if (!IsRunningCommandlet())
	{
		SlowTask.MakeDialog(/*bShowCancelButton=*/true);
	}

	int32 NewlyLoadedSinceLastGC = 0;
	constexpr int32 TransientLoadGCBatchSize = 400;

	for (const FWcwAssetAuditWorkItem& WorkItem : WorkItems)
	{
		if (!IsRunningCommandlet() && SlowTask.ShouldCancel())
		{
			break;
		}
		SlowTask.EnterProgressFrame(1.0f);

		const FAssetData& Asset = WorkItem.AssetData;
		const EWcwRadarAssetType ItemType = WorkItem.AssetType;
		const bool bWasAlreadyLoaded = Asset.IsAssetLoaded();

		// --- Stage 1: Zero-Load Conservative Pre-Check (0% Accuracy Loss) ---
		// Only apply AssetRegistry TagsAndValues pruning when the asset is NOT dirty/loaded in memory.
		if (bUseSelectiveLoad)
		{
			const bool bAllowTagPruning = !bWasAlreadyLoaded;
			bool bMayMatchAnyRule = false;

			for (const int32 PlatIdx : WorkItem.ActivePlatformIndices)
			{
				const ITargetPlatform* Platform = ResolvedPlatforms[PlatIdx];
				if (!Platform)
				{
					continue;
				}
				const FString PlatName = Platform->PlatformName();

				for (const FWcwCookRadarRule& Rule : EffectiveRules)
				{
					if (ItemType == EWcwRadarAssetType::Material && Rule.TargetPlatforms.Num() == 0 && PlatIdx > 0)
					{
						continue;
					}
					if (Rule.MayMatchPreLoad(Asset, ItemType, PlatName, bAllowTagPruning))
					{
						bMayMatchAnyRule = true;
						break;
					}
				}
				if (bMayMatchAnyRule)
				{
					break;
				}
			}

			if (!bMayMatchAnyRule)
			{
				if (ItemType == EWcwRadarAssetType::Texture2D && !bWasAlreadyLoaded)
				{
					// Estimate Folder Size Tree bytes from AssetRegistry tags + DeviceProfiles without GetAsset().
					// If tags are missing on a legacy unsaved asset, fall through to Stage 2 load for exact bytes.
					bool bAllPlatEstimated = true;
					int64 MaxEstBytes = 0;
					for (const int32 PlatIdx : WorkItem.ActivePlatformIndices)
					{
						int64 PlatEst = 0;
						if (!FWcwTextureSpecResolver::TryEstimateBytesFromAssetData(Asset, ResolvedPlatforms[PlatIdx], PlatEst))
						{
							bAllPlatEstimated = false;
							break;
						}
						MaxEstBytes = FMath::Max(MaxEstBytes, PlatEst);
					}

					if (bAllPlatEstimated)
					{
						UniqueScannedTextures.Add(Asset.PackageName);
						UniqueScannedPackages.Add(Asset.PackageName);
						int64& MaxCur = AssetMaxBytesMap.FindOrAdd(Asset.PackageName.ToString());
						MaxCur = FMath::Max(MaxCur, MaxEstBytes);
						OutReport.ZeroLoadPrunedAssetCount++;
						continue;
					}
				}
				else if (!bWasAlreadyLoaded)
				{
					if (ItemType == EWcwRadarAssetType::StaticMesh)        { UniqueScannedStaticMeshes.Add(Asset.PackageName); }
					else if (ItemType == EWcwRadarAssetType::SkeletalMesh) { UniqueScannedSkeletalMeshes.Add(Asset.PackageName); }
					else if (ItemType == EWcwRadarAssetType::Material)     { UniqueScannedMaterials.Add(Asset.PackageName); }
					UniqueScannedPackages.Add(Asset.PackageName);
					OutReport.ZeroLoadPrunedAssetCount++;
					continue;
				}
			}
		}

		// --- Stage 2: Single-Pass Load & Multi-Platform Evaluation ---
		UObject* LoadedObj = Asset.GetAsset();
		if (!bWasAlreadyLoaded && LoadedObj)
		{
			++NewlyLoadedSinceLastGC;
		}
		if (!LoadedObj)
		{
			continue;
		}
		OutReport.DirectLoadedAssetCount++;

		TSharedPtr<FWcwCachedTextureSourceScan> SharedTextureSourceCache;
		if (ItemType == EWcwRadarAssetType::Texture2D)
		{
			SharedTextureSourceCache = MakeShared<FWcwCachedTextureSourceScan>();
		}

		TSharedPtr<FWcwResolvedMaterialSpec> CachedMaterialSpec;
		if (const UMaterial* MaterialObj = Cast<UMaterial>(LoadedObj))
		{
			CachedMaterialSpec = FWcwMaterialSpecResolver::ResolveMaterial(MaterialObj);
			if (!CachedMaterialSpec.IsValid())
			{
				continue;
			}
			UniqueScannedMaterials.Add(Asset.PackageName);
		}

		bool bResolvedAtLeastOnePlatform = false;

		for (const int32 PlatIdx : WorkItem.ActivePlatformIndices)
		{
			const ITargetPlatform* Platform = ResolvedPlatforms[PlatIdx];
			if (!Platform)
			{
				continue;
			}
			const FString PlatName = Platform->PlatformName();

			FWcwRadarAssetContext AssetCtx;
			AssetCtx.AssetData = Asset;
			AssetCtx.LoadedAsset = LoadedObj;
			AssetCtx.TargetPlatform = Platform;
			AssetCtx.PlatformName = PlatName;
			AssetCtx.TextureSourceCache = SharedTextureSourceCache;

			if (const UTexture2D* Tex2D = Cast<UTexture2D>(LoadedObj))
			{
				AssetCtx.AssetType = EWcwRadarAssetType::Texture2D;
				AssetCtx.TextureSpec = FWcwTextureSpecResolver::Resolve(Tex2D, Platform);
				if (!AssetCtx.TextureSpec.IsValid())
				{
					continue;
				}
				UniqueScannedTextures.Add(Asset.PackageName);
				int64& MaxCur = AssetMaxBytesMap.FindOrAdd(Asset.PackageName.ToString());
				MaxCur = FMath::Max(MaxCur, AssetCtx.TextureSpec->EstimatedActualBytes);
			}
			else if (const UStaticMesh* StaticMesh = Cast<UStaticMesh>(LoadedObj))
			{
				AssetCtx.AssetType = EWcwRadarAssetType::StaticMesh;
				AssetCtx.StaticMeshSpec = FWcwMeshSpecResolver::ResolveStaticMesh(StaticMesh, Platform);
				if (!AssetCtx.StaticMeshSpec.IsValid())
				{
					continue;
				}
				UniqueScannedStaticMeshes.Add(Asset.PackageName);
			}
			else if (const USkeletalMesh* SkeletalMesh = Cast<USkeletalMesh>(LoadedObj))
			{
				AssetCtx.AssetType = EWcwRadarAssetType::SkeletalMesh;
				AssetCtx.SkeletalMeshSpec = FWcwMeshSpecResolver::ResolveSkeletalMesh(SkeletalMesh, Platform);
				if (!AssetCtx.SkeletalMeshSpec.IsValid())
				{
					continue;
				}
				UniqueScannedSkeletalMeshes.Add(Asset.PackageName);
			}
			else if (Cast<UMaterial>(LoadedObj) != nullptr)
			{
				AssetCtx.AssetType = EWcwRadarAssetType::Material;
				AssetCtx.MaterialSpec = CachedMaterialSpec;
			}
			else
			{
				continue;
			}

			bResolvedAtLeastOnePlatform = true;

			for (const FWcwCookRadarRule& Rule : EffectiveRules)
			{
				if (AssetCtx.AssetType == EWcwRadarAssetType::Material && Rule.TargetPlatforms.Num() == 0 && PlatIdx > 0)
				{
					continue;
				}
				if (!Rule.MatchesAsset(AssetCtx))
				{
					continue;
				}

				FWcwRadarAssetContext EvalCtx = AssetCtx;
				if (EvalCtx.AssetType == EWcwRadarAssetType::Material && Rule.TargetPlatforms.Num() == 0 && ResolvedPlatforms.Num() > 1)
				{
					EvalCtx.PlatformName = TEXT("All");
				}

				const int32* StatIdxPtr = RuleStatIndexMap.Find(Rule.RuleId);
				if (StatIdxPtr)
				{
					TSet<FName>& MatchedPkgs = RuleMatchedPackagesMap.FindOrAdd(Rule.RuleId);
					if (!MatchedPkgs.Contains(Asset.PackageName))
					{
						MatchedPkgs.Add(Asset.PackageName);
						OutReport.RuleStats[*StatIdxPtr].MatchedAssetCount++;
					}
				}

				const int32 BeforeCount = OutReport.Findings.Num();
				for (const TInstancedStruct<FWcwRadarEvaluatorBase>& EvalStruct : Rule.Evaluators)
				{
					if (const FWcwRadarEvaluatorBase* Evaluator = EvalStruct.GetPtr<FWcwRadarEvaluatorBase>())
					{
						if (Evaluator->bEnabled && Evaluator->GetSupportedAssetType() == AssetCtx.AssetType)
						{
							Evaluator->Evaluate(EvalCtx, Rule.RuleId, Rule.DefaultSeverity, OutReport.Findings);
						}
					}
				}

				for (int32 FIdx = OutReport.Findings.Num() - 1; FIdx >= BeforeCount; --FIdx)
				{
					if (IsFindingExcluded(OutReport.Findings[FIdx].AssetPath, Rule.RuleId))
					{
						OutReport.Findings.RemoveAt(FIdx);
						OutReport.ExcludedFindingCount++;
					}
				}

				if (StatIdxPtr)
				{
					OutReport.RuleStats[*StatIdxPtr].FindingCount += (OutReport.Findings.Num() - BeforeCount);
				}
			}
		}

		if (bResolvedAtLeastOnePlatform)
		{
			UniqueScannedPackages.Add(Asset.PackageName);
		}

		if (NewlyLoadedSinceLastGC >= TransientLoadGCBatchSize)
		{
			CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
			NewlyLoadedSinceLastGC = 0;
		}
	}

	if (NewlyLoadedSinceLastGC > 0 && IsRunningCommandlet())
	{
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	}

	// Coalesce identical findings across multiple audited platforms (Texture2D / StaticMesh / SkeletalMesh / Material)
	if (OutReport.Findings.Num() > 1)
	{
		TArray<FWcwRadarFinding> CoalescedFindings;
		CoalescedFindings.Reserve(OutReport.Findings.Num());
		TArray<TArray<FString>> CoalescedPlatforms;
		TMap<FString, int32> FindingKeyToIndex;

		for (const FWcwRadarFinding& F : OutReport.Findings)
		{
			const FString DedupKey = FString::Printf(
				TEXT("%s|%s|%d|%s|%s|%lld|%lld"),
				*F.AssetPath,
				*F.EvaluatorTag,
				(int32)F.Severity,
				*F.IntentDetail,
				*F.CookedDetail,
				F.CurrentVramBytes,
				F.EstimatedSavedBytes);

			if (const int32* ExistingIdx = FindingKeyToIndex.Find(DedupKey))
			{
				CoalescedPlatforms[*ExistingIdx].AddUnique(F.PlatformName);
			}
			else
			{
				const int32 NewIdx = CoalescedFindings.Add(F);
				FindingKeyToIndex.Add(DedupKey, NewIdx);
				TArray<FString>& PlatList = CoalescedPlatforms.AddDefaulted_GetRef();
				PlatList.Add(F.PlatformName);
			}
		}

		for (int32 Idx = 0; Idx < CoalescedFindings.Num(); ++Idx)
		{
			const TArray<FString>& Plats = CoalescedPlatforms[Idx];
			if (Plats.Num() > 1)
			{
				if (OutReport.AuditedPlatforms.Num() > 1 && Plats.Num() >= OutReport.AuditedPlatforms.Num())
				{
					CoalescedFindings[Idx].PlatformName = TEXT("All");
				}
				else
				{
					CoalescedFindings[Idx].PlatformName = FString::Join(Plats, TEXT(", "));
				}
			}
		}

		OutReport.Findings = MoveTemp(CoalescedFindings);

		for (FWcwRadarRuleMatchStat& Stat : OutReport.RuleStats)
		{
			Stat.FindingCount = 0;
		}
		for (const FWcwRadarFinding& F : OutReport.Findings)
		{
			if (const int32* StatIdxPtr = RuleStatIndexMap.Find(F.RuleId))
			{
				OutReport.RuleStats[*StatIdxPtr].FindingCount++;
			}
		}
	}

	OutReport.TotalAssetsScanned = UniqueScannedPackages.Num();

	// Build folder-level size & finding aggregation for per-directory HTML Folder Size Tree
	TMap<FString, int64> AssetMaxSavedMap;
	for (const FWcwRadarFinding& F : OutReport.Findings)
	{
		const FString PkgPath = FPackageName::ObjectPathToPackageName(F.AssetPath);
		int64& MaxCur = AssetMaxBytesMap.FindOrAdd(PkgPath);
		MaxCur = FMath::Max(MaxCur, F.CurrentVramBytes);
		int64& MaxSav = AssetMaxSavedMap.FindOrAdd(PkgPath);
		MaxSav = FMath::Max(MaxSav, F.EstimatedSavedBytes);
	}
	for (const FName& PkgName : UniqueScannedPackages)
	{
		const FString PkgStr = PkgName.ToString();
		int32 LastSlash = INDEX_NONE;
		const FString FolderPath = PkgStr.FindLastChar(TEXT('/'), LastSlash) ? PkgStr.Left(LastSlash) : TEXT("/Game");
		FWcwRadarFolderStat& FStat = FolderStatMap.FindOrAdd(FolderPath);
		FStat.FolderPath = FolderPath;
		FStat.AssetCount++;
		FStat.bInAlwaysCookDirectories = FStat.bInAlwaysCookDirectories || WcwRadarEngineInternal::IsUnderAnyPrefix(PkgStr, AlwaysCookPrefixes);
		if (const int64* CurBytes = AssetMaxBytesMap.Find(PkgStr))
		{
			FStat.EstimatedActualBytes += *CurBytes;
			OutReport.TotalEstimatedActualBytes += *CurBytes;
		}
		if (const int64* SavBytes = AssetMaxSavedMap.Find(PkgStr))
		{
			FStat.EstimatedSavedBytes += *SavBytes;
		}
	}
	for (const FWcwRadarFinding& F : OutReport.Findings)
	{
		const FString PkgPath = FPackageName::ObjectPathToPackageName(F.AssetPath);
		int32 LastSlash = INDEX_NONE;
		const FString FolderPath = PkgPath.FindLastChar(TEXT('/'), LastSlash) ? PkgPath.Left(LastSlash) : TEXT("/Game");
		if (FWcwRadarFolderStat* FStat = FolderStatMap.Find(FolderPath))
		{
			if (F.Severity == EWcwRadarSeverity::Error) { FStat->ErrorCount++; }
			else if (F.Severity == EWcwRadarSeverity::Warning) { FStat->WarningCount++; }
		}
	}
	FolderStatMap.GenerateValueArray(OutReport.FolderStats);
	OutReport.FolderStats.Sort([](const FWcwRadarFolderStat& A, const FWcwRadarFolderStat& B)
	{
		if (A.EstimatedActualBytes != B.EstimatedActualBytes)
		{
			return A.EstimatedActualBytes > B.EstimatedActualBytes;
		}
		return A.FolderPath < B.FolderPath;
	});
	OutReport.ScannedTextureCount = UniqueScannedTextures.Num();
	OutReport.ScannedStaticMeshCount = UniqueScannedStaticMeshes.Num();
	OutReport.ScannedSkeletalMeshCount = UniqueScannedSkeletalMeshes.Num();
	OutReport.ScannedMaterialCount = UniqueScannedMaterials.Num();

	OutReport.Findings.Sort([](const FWcwRadarFinding& A, const FWcwRadarFinding& B)
	{
		const int32 RankA = WcwRadarEngineInternal::SeveritySortRank(A.Severity);
		const int32 RankB = WcwRadarEngineInternal::SeveritySortRank(B.Severity);
		if (RankA != RankB)
		{
			return RankA < RankB;
		}
		if (A.EstimatedSavedBytes != B.EstimatedSavedBytes)
		{
			return A.EstimatedSavedBytes > B.EstimatedSavedBytes;
		}
		return A.AssetPath < B.AssetPath;
	});

	for (const TPair<FString, int64>& Pair : AssetMaxSavedMap)
	{
		OutReport.TotalEstimatedSavedBytes += FMath::Max<int64>(0, Pair.Value);
	}

	for (const FWcwRadarFinding& F : OutReport.Findings)
	{
		switch (F.Severity)
		{
		case EWcwRadarSeverity::Error:   OutReport.ErrorCount++; break;
		case EWcwRadarSeverity::Warning: OutReport.WarningCount++; break;
		default:                         OutReport.InfoCount++; break;
		}
	}

	return true;
}

void FWcwCookRadarEngine::InspectAssetsAcrossPlatforms(const TArray<FAssetData>& Assets, bool bOpenMessageLog)
{
	ITargetPlatformManagerModule* TPM = FModuleManager::GetModulePtr<ITargetPlatformManagerModule>(TEXT("TargetPlatform"));
	if (!TPM)
	{
		TPM = &FModuleManager::LoadModuleChecked<ITargetPlatformManagerModule>(TEXT("TargetPlatform"));
	}
	if (!TPM || Assets.Num() == 0)
	{
		return;
	}

	FMessageLog RadarLog(FWcwCookRadarReporter::GetLogListingName());
	RadarLog.NewPage(FText::FromString(FString::Printf(TEXT("Inspect Spec (%s)"), *FDateTime::Now().ToString(TEXT("%H:%M:%S")))));

	const TArray<ITargetPlatform*>& AllPlatforms = TPM->GetTargetPlatforms();

	for (const FAssetData& Asset : Assets)
	{
		UObject* LoadedObj = Asset.GetAsset();
		if (!LoadedObj)
		{
			continue;
		}

		const FString ObjectPath = Asset.GetSoftObjectPath().ToString();

		for (const ITargetPlatform* Platform : AllPlatforms)
		{
			if (!Platform || Platform->IsServerOnly())
			{
				continue;
			}

			if (const UTexture* Texture = Cast<UTexture>(LoadedObj))
			{
				TSharedPtr<FWcwResolvedTextureSpec> Spec = FWcwTextureSpecResolver::Resolve(Texture, Platform);
				if (!Spec.IsValid())
				{
					continue;
				}

				const EMessageSeverity::Type MsgSev = Spec->bCompressionDropped
					? EMessageSeverity::Warning
					: EMessageSeverity::Info;

				TSharedRef<FTokenizedMessage> Msg = FTokenizedMessage::Create(MsgSev);
				FWcwCookRadarReporter::AppendAssetNavigationTokens(Msg, ObjectPath, Asset.AssetName.ToString());

				const FString Detail = FString::Printf(
					TEXT(" [%s | Texture2D] Source:%dx%d (%s, Group:%s) -> Cooked:%dx%d | Format:%s%s | Mips:%d | Downscale:%.2f->%.2f | VRAM:%.2f MB"),
					*Platform->PlatformName(),
					Spec->SourceSizeX,
					Spec->SourceSizeY,
					*FWcwTextureSpecResolver::GetCompressionSettingsDisplayName(Spec->CompressionSettings),
					*FWcwTextureSpecResolver::GetTextureGroupDisplayName(Spec->LODGroup),
					Spec->CookedSizeX,
					Spec->CookedSizeY,
					*Spec->ActualCookedFormat.ToString(),
					Spec->bCompressionDropped ? *FWcwCookRadarLocale::Pick(TEXT(" [圧縮剥がれ!]"), TEXT(" [CompressionDropped!]")) : TEXT(""),
					Spec->CookedMipCount,
					Spec->ConfiguredDownscale,
					Spec->AppliedDownscale,
					Spec->EstimatedActualBytes / (1024.0 * 1024.0));

				Msg->AddToken(FTextToken::Create(FText::FromString(Detail)));
				RadarLog.AddMessage(Msg);
			}
			else if (const UStaticMesh* StaticMesh = Cast<UStaticMesh>(LoadedObj))
			{
				TSharedPtr<FWcwResolvedStaticMeshSpec> Spec = FWcwMeshSpecResolver::ResolveStaticMesh(StaticMesh, Platform);
				if (!Spec.IsValid())
				{
					continue;
				}

				const bool bWarn = (Spec->bUsesComplexAsSimpleCollision && (Spec->bNaniteEnabled || Spec->CollisionSourceTriangles >= 2000))
					|| (Spec->bNaniteEnabled && Spec->bHasNaniteIncompatibleBlendMode);

				TSharedRef<FTokenizedMessage> Msg = FTokenizedMessage::Create(bWarn ? EMessageSeverity::Warning : EMessageSeverity::Info);
				FWcwCookRadarReporter::AppendAssetNavigationTokens(Msg, ObjectPath, Asset.AssetName.ToString());

				const FString Detail = FString::Printf(
					TEXT(" [%s | StaticMesh] Nanite:%s | MinLOD:%d -> CookedLODs:%d (TopLOD%d:%d tris, UV:%d) | Slots:%d | Collision:%s(%d tris) | CPUAccess:%s"),
					*Platform->PlatformName(),
					Spec->bNaniteEnabled ? TEXT("ON") : TEXT("OFF"),
					Spec->PlatformMinLOD,
					Spec->CookedLODCount,
					Spec->CookedTopLODIndex,
					Spec->CookedTopLODTriangles,
					Spec->CookedTopLODUVChannels,
					Spec->MaterialSlotCount,
					*Spec->CollisionComplexityLabel,
					Spec->CollisionSourceTriangles,
					Spec->bAllowCPUAccess ? TEXT("ON") : TEXT("OFF"));

				Msg->AddToken(FTextToken::Create(FText::FromString(Detail)));
				RadarLog.AddMessage(Msg);
			}
			else if (const USkeletalMesh* SkeletalMesh = Cast<USkeletalMesh>(LoadedObj))
			{
				TSharedPtr<FWcwResolvedSkeletalMeshSpec> Spec = FWcwMeshSpecResolver::ResolveSkeletalMesh(SkeletalMesh, Platform);
				if (!Spec.IsValid())
				{
					continue;
				}

				TSharedRef<FTokenizedMessage> Msg = FTokenizedMessage::Create(EMessageSeverity::Info);
				FWcwCookRadarReporter::AppendAssetNavigationTokens(Msg, ObjectPath, Asset.AssetName.ToString());

				const FString Detail = FString::Printf(
					TEXT(" [%s | SkeletalMesh] MinLOD:%d -> CookedLODs:%d (TopLOD%d:%d tris, ActiveBones:%d/%d, MaxInf:%d, UV:%d) | Slots:%d | PhysBodies:%d"),
					*Platform->PlatformName(),
					Spec->PlatformMinLOD,
					Spec->CookedLODCount,
					Spec->CookedTopLODIndex,
					Spec->CookedTopLODTriangles,
					Spec->CookedTopLODActiveBones,
					Spec->RefSkeletonTotalBones,
					Spec->MaxBoneInfluences,
					Spec->CookedTopLODUVChannels,
					Spec->MaterialSlotCount,
					Spec->PhysicsBodyCount);

				Msg->AddToken(FTextToken::Create(FText::FromString(Detail)));
				RadarLog.AddMessage(Msg);
			}
			else if (const UMaterial* Material = Cast<UMaterial>(LoadedObj))
			{
				TSharedPtr<FWcwResolvedMaterialSpec> Spec = FWcwMaterialSpecResolver::ResolveMaterial(Material);
				if (!Spec.IsValid())
				{
					continue;
				}

				const bool bWarn = (Spec->UniqueMPCCount >= 2) || (Spec->TotalVertexInterpolatorAndCustomUVs >= 2) || (Spec->DedicatedTextureSamplerCount >= 8);
				TSharedRef<FTokenizedMessage> Msg = FTokenizedMessage::Create(bWarn ? EMessageSeverity::Warning : EMessageSeverity::Info);
				FWcwCookRadarReporter::AppendAssetNavigationTokens(Msg, ObjectPath, Asset.AssetName.ToString());

				const FString Detail = FString::Printf(
					TEXT(" [%s | Material] Domain:%s | Blend:%s | UniqueMPCs:%d | VertexInterp+CustomUV:%d | Samplers(Dedicated:%d/Shared:%d/Total:%d)"),
					*Platform->PlatformName(),
					*Spec->MaterialDomainLabel,
					*Spec->BlendModeLabel,
					Spec->UniqueMPCCount,
					Spec->TotalVertexInterpolatorAndCustomUVs,
					Spec->DedicatedTextureSamplerCount,
					Spec->SharedTextureSamplerCount,
					Spec->TotalTextureSampleCount);

				Msg->AddToken(FTextToken::Create(FText::FromString(Detail)));
				RadarLog.AddMessage(Msg);
			}
		}
	}

	if (bOpenMessageLog)
	{
		RadarLog.Open(EMessageSeverity::Info, /*bOpenEvenIfEmpty=*/true);
	}
}

#undef LOCTEXT_NAMESPACE
