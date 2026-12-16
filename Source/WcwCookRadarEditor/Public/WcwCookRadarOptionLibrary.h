// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "WcwCookRadarOptionLibrary.generated.h"

/**
 * Static GetOptions provider for FInstancedStruct / UDataAsset dropdown properties.
 * Referencing via "WcwCookRadarEditor.WcwCookRadarOptionLibrary.<Func>" works reliably
 * inside FStructOnScope / TInstancedStruct Details views without custom Slate boilerplate.
 */
UCLASS()
class WCWCOOKRADAREDITOR_API UWcwCookRadarOptionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Returns all target platform names currently registered in this engine installation. */
	UFUNCTION()
	static TArray<FString> GetTargetPlatformOptions();

	/** Returns normalized cooked texture format names discovered from loaded ITextureFormat modules. */
	UFUNCTION()
	static TArray<FName> GetTextureFormatOptions();

	/** Returns built-in and project-configured StaticMesh LODGroup names from [StaticMeshLODSettings]. */
	UFUNCTION()
	static TArray<FName> GetStaticMeshLODGroupOptions();
};
