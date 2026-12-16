// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#pragma once

#include "CoreMinimal.h"
#include "WcwCookRadarTypes.h"

class UMaterial;

/**
 * Resolves static hardware/compile-limit properties for a UMaterial across its expression graph
 * and nested MaterialFunctions without triggering shader compilation.
 */
class WCWCOOKRADAREDITOR_API FWcwMaterialSpecResolver
{
public:
	static TSharedPtr<FWcwResolvedMaterialSpec> ResolveMaterial(const UMaterial* Material);
};
