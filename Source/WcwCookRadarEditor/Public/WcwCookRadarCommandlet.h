// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "WcwCookRadarCommandlet.generated.h"

UCLASS()
class WCWCOOKRADAREDITOR_API UWcwCookRadarCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UWcwCookRadarCommandlet();
	virtual int32 Main(const FString& Params) override;
};
