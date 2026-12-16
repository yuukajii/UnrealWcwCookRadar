// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#pragma once

#include "CoreMinimal.h"
#include "WcwCookRadarTypes.h"

class UTexture;
class ITargetPlatform;

class WCWCOOKRADAREDITOR_API FWcwTextureSpecResolver
{
public:
	static TSharedPtr<FWcwResolvedTextureSpec> Resolve(
		const UTexture* Texture,
		const ITargetPlatform* TargetPlatform);

	/**
	 * Safely inspects single-block 2D TSF_BGRA8 source Mip0 alpha values without modifying the asset.
	 * Returns true if Mip0 alpha was inspected, outputting MinAlpha, MaxAlpha, and ratio of pixels >= NearOpaqueThreshold.
	 */
	static bool InspectSourceAlphaStats(
		const UTexture* Texture,
		uint8 NearOpaqueThreshold,
		uint8& OutMinAlpha,
		uint8& OutMaxAlpha,
		double& OutNearOpaqueRatio,
		int32 MaxDimensionToInspect = 4096);

	static bool InspectSourceContentVariance(
		const UTexture* Texture,
		bool& OutIsFlatNormalMap,
		bool& OutIsConstantColor,
		uint8& OutMaxChannelSpread);

	static FString GetTextureGroupDisplayName(TextureGroup Group);
	static FString GetCompressionSettingsDisplayName(TextureCompressionSettings Settings);
	static FString GetMipGenSettingsDisplayName(TextureMipGenSettings Settings);

	static FName NormalizeTextureFormatName(FName FormatName);
	static bool IsBlock4x4BCFormat(FName FormatName);
	static bool IsASTCFormat(FName FormatName);
	static bool IsUncompressedFormat(FName FormatName);

	static int64 EstimateTextureBytes(int32 SizeX, int32 SizeY, int32 MipCount, FName FormatName);
};
