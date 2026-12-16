// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#include "WcwCookRadarOptionLibrary.h"
#include "Interfaces/ITargetPlatform.h"
#include "Interfaces/ITargetPlatformManagerModule.h"
#include "Interfaces/ITextureFormat.h"
#include "Misc/ConfigCacheIni.h"
#include "Modules/ModuleManager.h"

TArray<FString> UWcwCookRadarOptionLibrary::GetTargetPlatformOptions()
{
	TArray<FString> Options;
	ITargetPlatformManagerModule* TPM = FModuleManager::GetModulePtr<ITargetPlatformManagerModule>(TEXT("TargetPlatform"));
	if (!TPM)
	{
		TPM = &FModuleManager::LoadModuleChecked<ITargetPlatformManagerModule>(TEXT("TargetPlatform"));
	}

	if (TPM)
	{
		for (const ITargetPlatform* Platform : TPM->GetTargetPlatforms())
		{
			if (Platform)
			{
				Options.AddUnique(Platform->PlatformName());
			}
		}
	}

	if (Options.Num() == 0)
	{
		Options.Add(TEXT("WindowsEditor"));
		Options.Add(TEXT("WindowsClient"));
	}

	Options.Sort();
	return Options;
}

TArray<FName> UWcwCookRadarOptionLibrary::GetTextureFormatOptions()
{
	TSet<FName> FormatSet = {
		TEXT("BC7"),
		TEXT("BC6H"),
		TEXT("BC5"),
		TEXT("BC4"),
		TEXT("DXT1"),
		TEXT("DXT5"),
		TEXT("BGRA8"),
		TEXT("G8"),
		TEXT("G16"),
		TEXT("RGBA16F"),
		TEXT("RGBA32F"),
		TEXT("R16F"),
		TEXT("R32F"),
		TEXT("ASTC_4x4"),
		TEXT("ASTC_6x6"),
		TEXT("ASTC_8x8"),
		TEXT("ASTC_10x10"),
		TEXT("ASTC_12x12")
	};

	ITargetPlatformManagerModule* TPM = FModuleManager::GetModulePtr<ITargetPlatformManagerModule>(TEXT("TargetPlatform"));
	if (!TPM)
	{
		TPM = &FModuleManager::LoadModuleChecked<ITargetPlatformManagerModule>(TEXT("TargetPlatform"));
	}

	if (TPM)
	{
		TArray<FName> SupportedFormats;
		PRAGMA_DISABLE_DEPRECATION_WARNINGS
		for (const ITextureFormat* TextureFormat : TPM->GetTextureFormats())
		{
			if (TextureFormat)
			{
				SupportedFormats.Reset();
				TextureFormat->GetSupportedFormats(SupportedFormats);
				for (const FName& Fmt : SupportedFormats)
				{
					FormatSet.Add(Fmt);
				}
			}
		}
		PRAGMA_ENABLE_DEPRECATION_WARNINGS
	}

	TArray<FName> Result = FormatSet.Array();
	Result.Sort(FNameLexicalLess());
	return Result;
}

TArray<FName> UWcwCookRadarOptionLibrary::GetStaticMeshLODGroupOptions()
{
	TSet<FName> GroupSet = {
		NAME_None,
		TEXT("LevelArchitecture"),
		TEXT("SmallProp"),
		TEXT("LargeProp"),
		TEXT("Deco"),
		TEXT("Vista"),
		TEXT("Foliage"),
		TEXT("HighDetail")
	};

	if (GConfig)
	{
		TArray<FString> SectionLines;
		if (GConfig->GetSection(TEXT("StaticMeshLODSettings"), SectionLines, GEngineIni))
		{
			for (const FString& Line : SectionLines)
			{
				FString Key;
				FString Val;
				if (Line.Split(TEXT("="), &Key, &Val))
				{
					Key.TrimStartAndEndInline();
					if (Key.StartsWith(TEXT("+")) || Key.StartsWith(TEXT("!")))
					{
						Key.RightChopInline(1);
						Key.TrimStartAndEndInline();
					}
					if (!Key.IsEmpty())
					{
						GroupSet.Add(FName(*Key));
					}
				}
			}
		}
	}

	TArray<FName> Result = GroupSet.Array();
	Result.Sort(FNameLexicalLess());
	return Result;
}
