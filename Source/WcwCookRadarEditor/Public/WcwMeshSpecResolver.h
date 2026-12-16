// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#pragma once

#include "CoreMinimal.h"
#include "WcwCookRadarTypes.h"

class UStaticMesh;
class USkeletalMesh;
class ITargetPlatform;

class WCWCOOKRADAREDITOR_API FWcwMeshSpecResolver
{
public:
	static TSharedPtr<FWcwResolvedStaticMeshSpec> ResolveStaticMesh(
		const UStaticMesh* StaticMesh,
		const ITargetPlatform* TargetPlatform);

	static TSharedPtr<FWcwResolvedSkeletalMeshSpec> ResolveSkeletalMesh(
		const USkeletalMesh* SkeletalMesh,
		const ITargetPlatform* TargetPlatform);
};
