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
	 * Zero-Load conservative texture byte estimator from FAssetData::TagsAndValues + DeviceProfiles UTextureLODSettings.
	 * Used only for Folder Size Tree aggregation when a Texture2D is pruned by Stage-1 rule selectors.
	 * Returns false if any required tag (Dimensions / LODGroup / CompressionSettings) is missing so caller can load.
	 */
	static bool TryEstimateBytesFromAssetData(
		const FAssetData& AssetData,
		const ITargetPlatform* TargetPlatform,
		int64& OutEstimatedBytes);

	static bool TryParseTextureGroupTag(const FAssetData& AssetData, TextureGroup& OutGroup);
	static bool TryParseCompressionSettingsTag(const FAssetData& AssetData, TextureCompressionSettings& OutSettings);
	static bool TryParseDimensionsTag(const FAssetData& AssetData, int32& OutSizeX, int32& OutSizeY);

	/**
	 * Lazily evaluates Mip0 flat-normal / constant-color variance at most once per texture across platforms.
	 */
	static void EnsureSourceContentVariance(
		const UTexture* Texture,
		FWcwResolvedTextureSpec& InOutSpec,
		FWcwCachedTextureSourceScan* SharedCache = nullptr);

	/**
	 * Safely inspects single-block 2D TSF_BGRA8 source Mip0 alpha values without modifying the asset.
	 * Reuses SharedCache across platforms when NearOpaqueThreshold matches.
	 */
	static bool InspectSourceAlphaStats(
		const UTexture* Texture,
		uint8 NearOpaqueThreshold,
		uint8& OutMinAlpha,
		uint8& OutMaxAlpha,
		double& OutNearOpaqueRatio,
		int32 MaxDimensionToInspect = 4096,
		FWcwCachedTextureSourceScan* SharedCache = nullptr);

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
