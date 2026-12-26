// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#include "WcwTextureSpecResolver.h"
#include "DeviceProfiles/DeviceProfile.h"
#include "DeviceProfiles/DeviceProfileManager.h"
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureLODSettings.h"
#include "Interfaces/ITargetPlatform.h"
#include "UObject/EnumProperty.h"

namespace WcwTextureResolverInternal
{
	template <typename TOutFormatsArray>
	static void QueryPlatformTextureFormats(
		const ITargetPlatform* Platform,
		const UTexture* Texture,
		void (ITargetPlatform::*Method)(const UTexture*, TOutFormatsArray&) const,
		TArray<FName>& OutLayer0Formats)
	{
		TOutFormatsArray RawFormats;
		(Platform->*Method)(Texture, RawFormats);
		for (const auto& PerFormatLayers : RawFormats)
		{
			if (PerFormatLayers.Num() > 0)
			{
				OutLayer0Formats.Add(PerFormatLayers[0]);
			}
		}
	}

	static const UTextureLODSettings* AsLODSettingsPtr(const UTextureLODSettings& Ref)
	{
		return &Ref;
	}

	static const UTextureLODSettings* AsLODSettingsPtr(const UTextureLODSettings* Ptr)
	{
		return Ptr;
	}

	static float EvaluatePerPlatformFloat(const FPerPlatformFloat& Prop, const ITargetPlatform* Platform)
	{
#if WITH_EDITORONLY_DATA
		if (Platform)
		{
			const FName PlatformIniName(*Platform->IniPlatformName());
			if (const float* FoundIni = Prop.PerPlatform.Find(PlatformIniName))
			{
				return *FoundIni;
			}
			const FName FullPlatformName(*Platform->PlatformName());
			if (const float* FoundFull = Prop.PerPlatform.Find(FullPlatformName))
			{
				return *FoundFull;
			}
		}
#endif
		return Prop.Default;
	}

	static bool SourceFormatHasAlpha(ETextureSourceFormat SourceFmt)
	{
		switch (SourceFmt)
		{
		case TSF_BGRA8:
		case TSF_BGRE8:
		case TSF_RGBA16:
		case TSF_RGBA16F:
		case TSF_RGBA32F:
			return true;
		default:
			return false;
		}
	}

	static bool IsMobileASTCIniPlatform(const ITargetPlatform* TargetPlatform)
	{
		if (!TargetPlatform)
		{
			return false;
		}
		const FString IniPlat = TargetPlatform->IniPlatformName();
		const FString PlatName = TargetPlatform->PlatformName();
		return IniPlat.Equals(TEXT("Android"), ESearchCase::IgnoreCase)
			|| IniPlat.Equals(TEXT("IOS"), ESearchCase::IgnoreCase)
			|| IniPlat.Equals(TEXT("TVOS"), ESearchCase::IgnoreCase)
			|| IniPlat.Equals(TEXT("VisionOS"), ESearchCase::IgnoreCase)
			|| PlatName.Contains(TEXT("ASTC"), ESearchCase::IgnoreCase);
	}

	static FName NormalizeCompressorFormatName(FName RawFormat, bool bEffectiveHasAlpha)
	{
		if (RawFormat.IsNone())
		{
			return NAME_None;
		}

		const FString RawStr = FWcwTextureSpecResolver::NormalizeTextureFormatName(RawFormat).ToString();
		if (RawStr.Equals(TEXT("AutoDXT"), ESearchCase::IgnoreCase))
		{
			return bEffectiveHasAlpha ? FName(TEXT("DXT5")) : FName(TEXT("DXT1"));
		}
		if (RawStr.StartsWith(TEXT("BC7"), ESearchCase::IgnoreCase))
		{
			return FName(TEXT("BC7"));
		}
		if (RawStr.StartsWith(TEXT("BC6H"), ESearchCase::IgnoreCase))
		{
			return FName(TEXT("BC6H"));
		}
		if (RawStr.StartsWith(TEXT("BC5"), ESearchCase::IgnoreCase) || RawStr.Equals(TEXT("DXT5n"), ESearchCase::IgnoreCase))
		{
			return FName(TEXT("BC5"));
		}
		if (RawStr.StartsWith(TEXT("BC4"), ESearchCase::IgnoreCase))
		{
			return FName(TEXT("BC4"));
		}
		if (RawStr.StartsWith(TEXT("ASTC_RGBAuto"), ESearchCase::IgnoreCase) ||
			RawStr.Equals(TEXT("ASTC_RGB"), ESearchCase::IgnoreCase) ||
			RawStr.Equals(TEXT("ASTC_RGBA"), ESearchCase::IgnoreCase))
		{
			return FName(TEXT("ASTC_6x6"));
		}
		if (RawStr.Equals(TEXT("ASTC_RGBA_HQ"), ESearchCase::IgnoreCase) ||
			RawStr.Equals(TEXT("ASTC_NormalLA"), ESearchCase::IgnoreCase) ||
			RawStr.Equals(TEXT("ASTC_NormalRG"), ESearchCase::IgnoreCase))
		{
			return FName(TEXT("ASTC_4x4"));
		}
		return RawFormat;
	}

	static bool DoesCompressionSettingIntendBlock4x4(TextureCompressionSettings Settings)
	{
		switch (Settings)
		{
		case TC_Default:
		case TC_Normalmap:
		case TC_Masks:
		case TC_Alpha:
		case TC_BC7:
		case TC_HDR_Compressed:
		case TC_EncodedReflectionCapture:
			return true;
		default:
			return false;
		}
	}

	static FName DeduceIdealCompressedFormat(
		TextureCompressionSettings Settings,
		bool bEffectiveHasAlpha,
		bool bPlatformPrefersASTC)
	{
		if (bPlatformPrefersASTC)
		{
			switch (Settings)
			{
			case TC_Normalmap:
			case TC_BC7:
				return FName(TEXT("ASTC_4x4"));
			case TC_Default:
			case TC_Masks:
			case TC_Alpha:
			case TC_HDR_Compressed:
				return FName(TEXT("ASTC_6x6"));
			default:
				break;
			}
		}

		switch (Settings)
		{
		case TC_Default:
		case TC_Masks:
			return bEffectiveHasAlpha ? FName(TEXT("DXT5")) : FName(TEXT("DXT1"));
		case TC_Normalmap:
			return FName(TEXT("BC5"));
		case TC_Alpha:
			return FName(TEXT("BC4"));
		case TC_BC7:
			return FName(TEXT("BC7"));
		case TC_HDR_Compressed:
			return FName(TEXT("BC6H"));
		case TC_Grayscale:
		case TC_DistanceFieldFont:
			return FName(TEXT("G8"));
		case TC_HDR:
			return FName(TEXT("RGBA16F"));
		case TC_SingleFloat:
			return FName(TEXT("R32F"));
		case TC_HalfFloat:
			return FName(TEXT("R16F"));
		case TC_EditorIcon:
		case TC_VectorDisplacementmap:
		default:
			return FName(TEXT("BGRA8"));
		}
	}

	static const UTextureLODSettings* ResolvePlatformLODSettings(const ITargetPlatform* TargetPlatform)
	{
		UDeviceProfileManager& DPM = UDeviceProfileManager::Get();
		if (TargetPlatform)
		{
			const FString CookProfileName = TargetPlatform->CookingDeviceProfileName();
			if (!CookProfileName.IsEmpty())
			{
				if (UDeviceProfile* CookProfile = DPM.FindProfile(CookProfileName, /*bCreateProfileOnFail=*/false))
				{
					return CookProfile->GetTextureLODSettings();
				}
			}
			if (UDeviceProfile* ExactProfile = DPM.FindProfile(TargetPlatform->PlatformName(), /*bCreateProfileOnFail=*/false))
			{
				return ExactProfile->GetTextureLODSettings();
			}
			if (UDeviceProfile* IniProfile = DPM.FindProfile(TargetPlatform->IniPlatformName(), /*bCreateProfileOnFail=*/false))
			{
				return IniProfile->GetTextureLODSettings();
			}
			return AsLODSettingsPtr(TargetPlatform->GetTextureLODSettings());
		}

		if (UDeviceProfile* ActiveProfile = DPM.GetActiveProfile())
		{
			return ActiveProfile->GetTextureLODSettings();
		}
		return nullptr;
	}
}

TSharedPtr<FWcwResolvedTextureSpec> FWcwTextureSpecResolver::Resolve(
	const UTexture* Texture,
	const ITargetPlatform* TargetPlatform)
{
	if (!Texture)
	{
		return nullptr;
	}

	TSharedPtr<FWcwResolvedTextureSpec> Spec = MakeShared<FWcwResolvedTextureSpec>();
	const UTexture2D* Tex2D = Cast<UTexture2D>(Texture);
	Spec->bIs2DTexture = (Tex2D != nullptr);

	if (Texture->Source.IsValid())
	{
		Spec->SourceSizeX = Texture->Source.GetSizeX();
		Spec->SourceSizeY = Texture->Source.GetSizeY();
		Spec->bHasSourceAlpha = WcwTextureResolverInternal::SourceFormatHasAlpha(Texture->Source.GetFormat());
	}
	else if (Tex2D)
	{
		Spec->SourceSizeX = Tex2D->GetImportedSize().X;
		Spec->SourceSizeY = Tex2D->GetImportedSize().Y;
	}

	if (Spec->SourceSizeX <= 0 || Spec->SourceSizeY <= 0)
	{
		return nullptr;
	}

	Spec->LODGroup = Texture->LODGroup;
	Spec->CompressionSettings = Texture->CompressionSettings;
	Spec->AssetMipGenSettings = Texture->MipGenSettings;
	Spec->PowerOfTwoMode = Texture->PowerOfTwoMode;
	Spec->bCompressionNoAlpha = Texture->CompressionNoAlpha;
	Spec->bSRGB = Texture->SRGB;
	Spec->bNeverStream = Texture->NeverStream;
	Spec->bVirtualTextureStreaming = Texture->VirtualTextureStreaming;

	// Check if UE's AutoDXT already detected pure-white (255) alpha and compressed to PF_DXT1 in running PlatformData.
	if (Tex2D && Spec->bHasSourceAlpha && !Spec->bCompressionNoAlpha && Tex2D->GetPixelFormat() == PF_DXT1)
	{
		Spec->bAutoDXTDroppedOpaqueAlpha = true;
	}

	// Note: Mip0 BulkData pixel variance (InspectSourceContentVariance) is evaluated lazily via EnsureSourceContentVariance()
	// only when FWcwRadarEval_TextureFlatOrConstant is active on a matched rule.

	Spec->PaddedBaseSizeX = Spec->SourceSizeX;
	Spec->PaddedBaseSizeY = Spec->SourceSizeY;
	if (Spec->PowerOfTwoMode != ETexturePowerOfTwoSetting::None)
	{
		const uint32 Pow2X = FMath::RoundUpToPowerOfTwo((uint32)Spec->SourceSizeX);
		const uint32 Pow2Y = FMath::RoundUpToPowerOfTwo((uint32)Spec->SourceSizeY);
		const FString ModeName = StaticEnum<ETexturePowerOfTwoSetting::Type>()
			? StaticEnum<ETexturePowerOfTwoSetting::Type>()->GetNameStringByValue((int64)Spec->PowerOfTwoMode)
			: FString();
		if (Spec->PowerOfTwoMode == ETexturePowerOfTwoSetting::PadToSquarePowerOfTwo || ModeName.Contains(TEXT("Square")))
		{
			const int32 SquarePow2 = (int32)FMath::Max(Pow2X, Pow2Y);
			Spec->PaddedBaseSizeX = SquarePow2;
			Spec->PaddedBaseSizeY = SquarePow2;
		}
		else
		{
			Spec->PaddedBaseSizeX = (int32)Pow2X;
			Spec->PaddedBaseSizeY = (int32)Pow2Y;
		}
	}

	Spec->bBaseWasMultipleOf4 = ((Spec->PaddedBaseSizeX % 4) == 0) && ((Spec->PaddedBaseSizeY % 4) == 0);

	const UTextureLODSettings* LODSettings = WcwTextureResolverInternal::ResolvePlatformLODSettings(TargetPlatform);
	const FTextureLODGroup* GroupEntry = LODSettings ? &LODSettings->GetTextureLODGroup(Spec->LODGroup) : nullptr;

	if (Spec->AssetMipGenSettings == TMGS_FromTextureGroup)
	{
		Spec->EffectiveMipGenSettings = GroupEntry
			? (TextureMipGenSettings)GroupEntry->MipGenSettings
			: TMGS_SimpleAverage;
	}
	else
	{
		Spec->EffectiveMipGenSettings = Spec->AssetMipGenSettings;
	}

	const float RawAssetDownscale = WcwTextureResolverInternal::EvaluatePerPlatformFloat(Texture->Downscale, TargetPlatform);
	const float GroupDownscale = GroupEntry ? (float)GroupEntry->Downscale : 1.0f;
	const float SelectedDownscale = (RawAssetDownscale > 0.0f) ? RawAssetDownscale : GroupDownscale;
	Spec->ConfiguredDownscale = FMath::Clamp(SelectedDownscale, 1.0f, 8.0f);

	const bool bIsBasePow2 = FMath::IsPowerOfTwo(Spec->PaddedBaseSizeX) && FMath::IsPowerOfTwo(Spec->PaddedBaseSizeY);
	if (Spec->EffectiveMipGenSettings != TMGS_NoMipmaps && !bIsBasePow2 && Spec->bIs2DTexture && !Spec->bVirtualTextureStreaming)
	{
		Spec->bForcedNoMipsDueToNPOT = true;
	}

	const bool bGeneratesMips =
		(Spec->EffectiveMipGenSettings != TMGS_NoMipmaps) &&
		!Spec->bForcedNoMipsDueToNPOT &&
		(Spec->PaddedBaseSizeX > 1 || Spec->PaddedBaseSizeY > 1);

	const int32 GroupMaxLODSize = (GroupEntry && GroupEntry->MaxLODSize > 0) ? GroupEntry->MaxLODSize : 16384;
	Spec->EffectiveMaxLODSize = (Texture->MaxTextureSize > 0)
		? FMath::Min(GroupMaxLODSize, Texture->MaxTextureSize)
		: GroupMaxLODSize;

	if (!bGeneratesMips)
	{
		if (Spec->bIs2DTexture && !Spec->bVirtualTextureStreaming && Spec->ConfiguredDownscale > 1.0f + KINDA_SMALL_NUMBER)
		{
			Spec->AppliedDownscale = Spec->ConfiguredDownscale;
		}
		else
		{
			Spec->AppliedDownscale = 1.0f;
		}

		int32 OutX = FMath::Max(1, FMath::FloorToInt((double)Spec->PaddedBaseSizeX / (double)Spec->AppliedDownscale + 1e-4));
		int32 OutY = FMath::Max(1, FMath::FloorToInt((double)Spec->PaddedBaseSizeY / (double)Spec->AppliedDownscale + 1e-4));

		while (Spec->EffectiveMaxLODSize > 0 && FMath::Max(OutX, OutY) > Spec->EffectiveMaxLODSize && (OutX > 1 || OutY > 1))
		{
			OutX = FMath::Max(1, OutX >> 1);
			OutY = FMath::Max(1, OutY >> 1);
		}

		Spec->CookedSizeX = OutX;
		Spec->CookedSizeY = OutY;
		Spec->CookedMipCount = 1;
	}
	else
	{
		Spec->AppliedDownscale = 1.0f;
		if (Spec->ConfiguredDownscale > 1.0f + KINDA_SMALL_NUMBER && Spec->bIs2DTexture)
		{
			Spec->bDownscaleIgnoredDueToMips = true;
		}

		int32 CookedBias = 0;
		if (LODSettings)
		{
			CookedBias = FMath::Max(0, LODSettings->CalculateLODBias(Texture, /*bIncCinematicMips=*/false));
		}
		else
		{
			CookedBias = FMath::Max(0, Texture->LODBias);
		}
		Spec->CookedLODBias = CookedBias;

		int32 OutX = FMath::Max(1, Spec->PaddedBaseSizeX >> CookedBias);
		int32 OutY = FMath::Max(1, Spec->PaddedBaseSizeY >> CookedBias);

		while (Spec->EffectiveMaxLODSize > 0 && FMath::Max(OutX, OutY) > Spec->EffectiveMaxLODSize && (OutX > 1 || OutY > 1))
		{
			OutX = FMath::Max(1, OutX >> 1);
			OutY = FMath::Max(1, OutY >> 1);
			Spec->CookedLODBias++;
		}

		Spec->CookedSizeX = OutX;
		Spec->CookedSizeY = OutY;
		Spec->CookedMipCount = (int32)FMath::FloorLog2((uint32)FMath::Max(OutX, OutY)) + 1;
	}

	Spec->bMaintainsMultipleOf4 = ((Spec->CookedSizeX % 4) == 0) && ((Spec->CookedSizeY % 4) == 0);

	const bool bEffectiveAlpha = Spec->bHasSourceAlpha && !Spec->bCompressionNoAlpha && !Spec->bAutoDXTDroppedOpaqueAlpha;

	TArray<FName> Layer0Formats;
	if (TargetPlatform)
	{
		WcwTextureResolverInternal::QueryPlatformTextureFormats(
			TargetPlatform,
			Texture,
			&ITargetPlatform::GetTextureFormats,
			Layer0Formats);
	}

	if (Layer0Formats.Num() > 0)
	{
		Spec->PlatformReportedFormat = WcwTextureResolverInternal::NormalizeCompressorFormatName(
			Layer0Formats[0], bEffectiveAlpha);
	}

	Spec->bPlatformUsesASTCForDefault =
		IsASTCFormat(Spec->PlatformReportedFormat) ||
		WcwTextureResolverInternal::IsMobileASTCIniPlatform(TargetPlatform);

	Spec->ExpectedIdealFormat = WcwTextureResolverInternal::DeduceIdealCompressedFormat(
		Spec->CompressionSettings,
		bEffectiveAlpha,
		Spec->bPlatformUsesASTCForDefault);

	Spec->bIntendsBlock4x4Compression =
		!Spec->bPlatformUsesASTCForDefault &&
		WcwTextureResolverInternal::DoesCompressionSettingIntendBlock4x4(Spec->CompressionSettings);

	FName ResolvedCookedFormat = !Spec->PlatformReportedFormat.IsNone()
		? Spec->PlatformReportedFormat
		: Spec->ExpectedIdealFormat;

	if (Spec->bIntendsBlock4x4Compression)
	{
		if (!Spec->bMaintainsMultipleOf4)
		{
			Spec->bCompressionDropped = true;
			ResolvedCookedFormat = (Spec->CompressionSettings == TC_HDR_Compressed)
				? FName(TEXT("RGBA16F"))
				: FName(TEXT("BGRA8"));

			if (Spec->bBaseWasMultipleOf4 && Spec->AppliedDownscale > 1.0f + KINDA_SMALL_NUMBER)
			{
				Spec->CompressionDropReason = EWcwCompressionDropReason::DownscaleBrokeMultipleOf4;
			}
			else
			{
				Spec->CompressionDropReason = EWcwCompressionDropReason::SourceNotMultipleOf4;
			}
		}
		else if (IsUncompressedFormat(ResolvedCookedFormat))
		{
			Spec->bCompressionDropped = true;
			Spec->CompressionDropReason = (!Spec->bBaseWasMultipleOf4)
				? EWcwCompressionDropReason::SourceNotMultipleOf4
				: EWcwCompressionDropReason::PlatformFallback;
		}
	}

	Spec->ActualCookedFormat = ResolvedCookedFormat;

	Spec->EstimatedActualBytes = EstimateTextureBytes(
		Spec->CookedSizeX,
		Spec->CookedSizeY,
		Spec->CookedMipCount,
		Spec->ActualCookedFormat);

	const FName ReferenceCompressedFmt = Spec->bPlatformUsesASTCForDefault
		? FName(TEXT("ASTC_6x6"))
		: (IsBlock4x4BCFormat(Spec->ExpectedIdealFormat) ? Spec->ExpectedIdealFormat : FName(TEXT("BC7")));

	Spec->EstimatedBlockCompressedBytes = EstimateTextureBytes(
		Spec->CookedSizeX,
		Spec->CookedSizeY,
		Spec->CookedMipCount,
		ReferenceCompressedFmt);

	return Spec;
}

bool FWcwTextureSpecResolver::InspectSourceAlphaStats(
	const UTexture* Texture,
	uint8 NearOpaqueThreshold,
	uint8& OutMinAlpha,
	uint8& OutMaxAlpha,
	double& OutNearOpaqueRatio,
	int32 MaxDimensionToInspect,
	FWcwCachedTextureSourceScan* SharedCache)
{
	OutMinAlpha = 0;
	OutMaxAlpha = 255;
	OutNearOpaqueRatio = 0.0;

	if (SharedCache && SharedCache->CachedAlphaThreshold == (int32)NearOpaqueThreshold)
	{
		if (SharedCache->bAlphaValid)
		{
			OutMinAlpha = SharedCache->MinAlpha;
			OutMaxAlpha = SharedCache->MaxAlpha;
			OutNearOpaqueRatio = SharedCache->NearOpaqueRatio;
		}
		return SharedCache->bAlphaValid;
	}

	if (!Texture || !Texture->Source.IsValid())
	{
		return false;
	}

	// Strictly guard to single-block, single-slice 2D TSF_BGRA8 source textures within safe pixel bounds.
	if (Texture->Source.GetFormat() != TSF_BGRA8 ||
		Texture->Source.GetNumBlocks() != 1 ||
		Texture->Source.GetNumSlices() != 1)
	{
		return false;
	}

	const int32 SizeX = Texture->Source.GetSizeX();
	const int32 SizeY = Texture->Source.GetSizeY();
	if (SizeX <= 0 || SizeY <= 0)
	{
		return false;
	}

	if (MaxDimensionToInspect > 0 && (SizeX > MaxDimensionToInspect || SizeY > MaxDimensionToInspect))
	{
		return false;
	}

	const int64 TotalPixels = (int64)SizeX * (int64)SizeY;
	FTextureSource& MutableSource = const_cast<UTexture*>(Texture)->Source;
	const uint8* RawBytes = MutableSource.LockMipReadOnly(0);
	if (!RawBytes)
	{
		return false;
	}

	uint8 MinA = 255;
	uint8 MaxA = 0;
	int64 NearOpaqueCount = 0;

	for (int64 Idx = 0; Idx < TotalPixels; ++Idx)
	{
		const uint8 A = RawBytes[Idx * 4 + 3];
		if (A < MinA) { MinA = A; }
		if (A > MaxA) { MaxA = A; }
		if (A >= NearOpaqueThreshold)
		{
			++NearOpaqueCount;
		}
	}

	MutableSource.UnlockMip(0);

	OutMinAlpha = MinA;
	OutMaxAlpha = MaxA;
	OutNearOpaqueRatio = (double)NearOpaqueCount / (double)TotalPixels;
	if (SharedCache)
	{
		SharedCache->CachedAlphaThreshold = (int32)NearOpaqueThreshold;
		SharedCache->bAlphaValid = true;
		SharedCache->MinAlpha = OutMinAlpha;
		SharedCache->MaxAlpha = OutMaxAlpha;
		SharedCache->NearOpaqueRatio = OutNearOpaqueRatio;
	}
	return true;
}

bool FWcwTextureSpecResolver::InspectSourceContentVariance(
	const UTexture* Texture,
	bool& OutIsFlatNormalMap,
	bool& OutIsConstantColor,
	uint8& OutMaxChannelSpread)
{
	OutIsFlatNormalMap = false;
	OutIsConstantColor = false;
	OutMaxChannelSpread = 255;

#if WITH_EDITORONLY_DATA
	if (!Texture || !Texture->Source.IsValid())
	{
		return false;
	}

	const ETextureSourceFormat SrcFmt = Texture->Source.GetFormat();
	if (SrcFmt != TSF_BGRA8 && SrcFmt != TSF_BGRE8 && SrcFmt != TSF_G8)
	{
		return false;
	}

	const int32 SizeX = Texture->Source.GetSizeX();
	const int32 SizeY = Texture->Source.GetSizeY();
	const int64 PixelCount = (int64)SizeX * (int64)SizeY;
	if (PixelCount <= 0 || PixelCount > (int64)8192 * 8192)
	{
		return false;
	}

	FTextureSource& MutableSource = const_cast<FTextureSource&>(Texture->Source);
	const uint8* MipData = MutableSource.LockMipReadOnly(0);
	if (!MipData)
	{
		return false;
	}

	uint8 MinR = 255, MaxR = 0;
	uint8 MinG = 255, MaxG = 0;
	uint8 MinB = 255, MaxB = 0;
	uint8 MinA = 255, MaxA = 0;
	int32 MaxNormalRGDev = 0;

	const int64 Step = (PixelCount > 1048576) ? 4 : 1;
	if (SrcFmt == TSF_G8)
	{
		for (int64 i = 0; i < PixelCount; i += Step)
		{
			const uint8 V = MipData[i];
			MinR = FMath::Min(MinR, V); MaxR = FMath::Max(MaxR, V);
		}
		MinG = MinB = MinR; MaxG = MaxB = MaxR;
		MinA = MaxA = 255;
	}
	else
	{
		for (int64 i = 0; i < PixelCount; i += Step)
		{
			const int64 Offset = i * 4;
			const uint8 B = MipData[Offset + 0];
			const uint8 G = MipData[Offset + 1];
			const uint8 R = MipData[Offset + 2];
			const uint8 A = MipData[Offset + 3];
			MinR = FMath::Min(MinR, R); MaxR = FMath::Max(MaxR, R);
			MinG = FMath::Min(MinG, G); MaxG = FMath::Max(MaxG, G);
			MinB = FMath::Min(MinB, B); MaxB = FMath::Max(MaxB, B);
			MinA = FMath::Min(MinA, A); MaxA = FMath::Max(MaxA, A);

			const int32 DevR = FMath::Abs((int32)R - 128);
			const int32 DevG = FMath::Abs((int32)G - 128);
			MaxNormalRGDev = FMath::Max(MaxNormalRGDev, FMath::Max(DevR, DevG));
		}
	}

	MutableSource.UnlockMip(0);

	const int32 SpreadR = (int32)MaxR - (int32)MinR;
	const int32 SpreadG = (int32)MaxG - (int32)MinG;
	const int32 SpreadB = (int32)MaxB - (int32)MinB;
	const int32 SpreadA = (int32)MaxA - (int32)MinA;
	OutMaxChannelSpread = (uint8)FMath::Clamp(FMath::Max(FMath::Max(SpreadR, SpreadG), FMath::Max(SpreadB, SpreadA)), 0, 255);

	if (Texture->CompressionSettings == TC_Normalmap)
	{
		OutIsFlatNormalMap = (MaxNormalRGDev <= 3);
	}
	else
	{
		OutIsConstantColor = (OutMaxChannelSpread <= 2);
	}
	return true;
#else
	return false;
#endif
}

FString FWcwTextureSpecResolver::GetTextureGroupDisplayName(TextureGroup Group)
{
	if (const UEnum* EnumPtr = StaticEnum<TextureGroup>())
	{
		return EnumPtr->GetDisplayNameTextByValue((int64)Group).ToString();
	}
	return FString::FromInt((int32)Group);
}

FString FWcwTextureSpecResolver::GetCompressionSettingsDisplayName(TextureCompressionSettings Settings)
{
	if (const UEnum* EnumPtr = StaticEnum<TextureCompressionSettings>())
	{
		return EnumPtr->GetNameStringByValue((int64)Settings);
	}
	return FString::FromInt((int32)Settings);
}

FString FWcwTextureSpecResolver::GetMipGenSettingsDisplayName(TextureMipGenSettings Settings)
{
	if (const UEnum* EnumPtr = StaticEnum<TextureMipGenSettings>())
	{
		return EnumPtr->GetNameStringByValue((int64)Settings);
	}
	return FString::FromInt((int32)Settings);
}

FName FWcwTextureSpecResolver::NormalizeTextureFormatName(FName FormatName)
{
	FString S = FormatName.ToString();
	static const TCHAR* KnownTokens[] = {
		TEXT("_BC1"), TEXT("_BC2"), TEXT("_BC3"), TEXT("_BC4"), TEXT("_BC5"), TEXT("_BC6"), TEXT("_BC7"),
		TEXT("_DXT1"), TEXT("_DXT3"), TEXT("_DXT5"), TEXT("_ASTC"), TEXT("_ETC2"),
		TEXT("_BGRA8"), TEXT("_RGBA8"), TEXT("_BGRE8"), TEXT("_RGBA16F"), TEXT("_RGBA16"), TEXT("_RGBA32F"), TEXT("_G8"), TEXT("_G16"), TEXT("_R16F"), TEXT("_R32F")
	};
	for (const TCHAR* Token : KnownTokens)
	{
		const int32 Pos = S.Find(Token, ESearchCase::IgnoreCase);
		if (Pos > 0)
		{
			S = S.Mid(Pos + 1);
			break;
		}
	}
	return FName(*S);
}

bool FWcwTextureSpecResolver::IsBlock4x4BCFormat(FName FormatName)
{
	const FString S = NormalizeTextureFormatName(FormatName).ToString();
	return S.Equals(TEXT("DXT1"), ESearchCase::IgnoreCase)
		|| S.Equals(TEXT("DXT3"), ESearchCase::IgnoreCase)
		|| S.Equals(TEXT("DXT5"), ESearchCase::IgnoreCase)
		|| S.StartsWith(TEXT("BC1"), ESearchCase::IgnoreCase)
		|| S.StartsWith(TEXT("BC2"), ESearchCase::IgnoreCase)
		|| S.StartsWith(TEXT("BC3"), ESearchCase::IgnoreCase)
		|| S.StartsWith(TEXT("BC4"), ESearchCase::IgnoreCase)
		|| S.StartsWith(TEXT("BC5"), ESearchCase::IgnoreCase)
		|| S.StartsWith(TEXT("BC6"), ESearchCase::IgnoreCase)
		|| S.StartsWith(TEXT("BC7"), ESearchCase::IgnoreCase);
}

bool FWcwTextureSpecResolver::IsASTCFormat(FName FormatName)
{
	return NormalizeTextureFormatName(FormatName).ToString().StartsWith(TEXT("ASTC"), ESearchCase::IgnoreCase);
}

bool FWcwTextureSpecResolver::IsUncompressedFormat(FName FormatName)
{
	const FString S = NormalizeTextureFormatName(FormatName).ToString();
	return S.Equals(TEXT("BGRA8"), ESearchCase::IgnoreCase)
		|| S.Equals(TEXT("RGBA8"), ESearchCase::IgnoreCase)
		|| S.Equals(TEXT("BGRE8"), ESearchCase::IgnoreCase)
		|| S.Equals(TEXT("RGBA16"), ESearchCase::IgnoreCase)
		|| S.Equals(TEXT("RGBA16F"), ESearchCase::IgnoreCase)
		|| S.Equals(TEXT("RGBA32F"), ESearchCase::IgnoreCase);
}

int64 FWcwTextureSpecResolver::EstimateTextureBytes(int32 SizeX, int32 SizeY, int32 MipCount, FName FormatName)
{
	if (SizeX <= 0 || SizeY <= 0)
	{
		return 0;
	}

	const FString Fmt = NormalizeTextureFormatName(FormatName).ToString();
	int32 BlockX = 1;
	int32 BlockY = 1;
	int64 BytesPerBlock = 4;

	if (Fmt.Equals(TEXT("DXT1"), ESearchCase::IgnoreCase) || Fmt.StartsWith(TEXT("BC1"), ESearchCase::IgnoreCase) || Fmt.StartsWith(TEXT("BC4"), ESearchCase::IgnoreCase))
	{
		BlockX = 4; BlockY = 4; BytesPerBlock = 8;
	}
	else if (IsBlock4x4BCFormat(FormatName))
	{
		BlockX = 4; BlockY = 4; BytesPerBlock = 16;
	}
	else if (Fmt.StartsWith(TEXT("ASTC_4x4"), ESearchCase::IgnoreCase))
	{
		BlockX = 4; BlockY = 4; BytesPerBlock = 16;
	}
	else if (Fmt.StartsWith(TEXT("ASTC_6x6"), ESearchCase::IgnoreCase))
	{
		BlockX = 6; BlockY = 6; BytesPerBlock = 16;
	}
	else if (Fmt.StartsWith(TEXT("ASTC_8x8"), ESearchCase::IgnoreCase))
	{
		BlockX = 8; BlockY = 8; BytesPerBlock = 16;
	}
	else if (Fmt.StartsWith(TEXT("ASTC_10x10"), ESearchCase::IgnoreCase))
	{
		BlockX = 10; BlockY = 10; BytesPerBlock = 16;
	}
	else if (Fmt.StartsWith(TEXT("ASTC_12x12"), ESearchCase::IgnoreCase))
	{
		BlockX = 12; BlockY = 12; BytesPerBlock = 16;
	}
	else if (Fmt.Equals(TEXT("G8"), ESearchCase::IgnoreCase))
	{
		BlockX = 1; BlockY = 1; BytesPerBlock = 1;
	}
	else if (Fmt.Equals(TEXT("G16"), ESearchCase::IgnoreCase) || Fmt.Equals(TEXT("R16F"), ESearchCase::IgnoreCase))
	{
		BlockX = 1; BlockY = 1; BytesPerBlock = 2;
	}
	else if (Fmt.Equals(TEXT("RGBA16"), ESearchCase::IgnoreCase) || Fmt.Equals(TEXT("RGBA16F"), ESearchCase::IgnoreCase))
	{
		BlockX = 1; BlockY = 1; BytesPerBlock = 8;
	}
	else if (Fmt.Equals(TEXT("RGBA32F"), ESearchCase::IgnoreCase))
	{
		BlockX = 1; BlockY = 1; BytesPerBlock = 16;
	}

	int64 TotalBytes = 0;
	int32 CurX = SizeX;
	int32 CurY = SizeY;
	const int32 SafeMips = FMath::Max(1, MipCount);

	for (int32 MipIdx = 0; MipIdx < SafeMips; ++MipIdx)
	{
		const int64 NumBlocksX = FMath::Max<int64>(1, (CurX + BlockX - 1) / BlockX);
		const int64 NumBlocksY = FMath::Max<int64>(1, (CurY + BlockY - 1) / BlockY);
		TotalBytes += NumBlocksX * NumBlocksY * BytesPerBlock;

		if (CurX == 1 && CurY == 1)
		{
			break;
		}
		CurX = FMath::Max(1, CurX >> 1);
		CurY = FMath::Max(1, CurY >> 1);
	}

	return TotalBytes;
}

static bool FindAssetTagString(const FAssetData& AssetData, FName TagName, FString& OutValue)
{
	if (AssetData.GetTagValue(TagName, OutValue) && !OutValue.IsEmpty())
	{
		OutValue.TrimStartAndEndInline();
		return !OutValue.IsEmpty();
	}
	return false;
}

static bool TryResolveEnumTagValue(const UEnum* EnumPtr, const FString& RawTag, int64& OutValue)
{
	if (!EnumPtr || RawTag.IsEmpty())
	{
		return false;
	}
	int64 Val = EnumPtr->GetValueByNameString(RawTag);
	if (Val != INDEX_NONE)
	{
		OutValue = Val;
		return true;
	}
	int32 ColonIdx = INDEX_NONE;
	if (RawTag.FindLastChar(TEXT(':'), ColonIdx) && (ColonIdx + 1) < RawTag.Len())
	{
		const FString ShortToken = RawTag.Mid(ColonIdx + 1);
		Val = EnumPtr->GetValueByNameString(ShortToken);
		if (Val != INDEX_NONE)
		{
			OutValue = Val;
			return true;
		}
	}
	return false;
}

bool FWcwTextureSpecResolver::TryParseTextureGroupTag(const FAssetData& AssetData, TextureGroup& OutGroup)
{
	FString Raw;
	if (!FindAssetTagString(AssetData, TEXT("LODGroup"), Raw))
	{
		return false;
	}
	int64 Val = INDEX_NONE;
	if (TryResolveEnumTagValue(StaticEnum<TextureGroup>(), Raw, Val) && Val >= 0 && Val < TEXTUREGROUP_MAX)
	{
		OutGroup = (TextureGroup)Val;
		return true;
	}
	return false;
}

bool FWcwTextureSpecResolver::TryParseCompressionSettingsTag(const FAssetData& AssetData, TextureCompressionSettings& OutSettings)
{
	FString Raw;
	if (!FindAssetTagString(AssetData, TEXT("CompressionSettings"), Raw))
	{
		return false;
	}
	int64 Val = INDEX_NONE;
	if (TryResolveEnumTagValue(StaticEnum<TextureCompressionSettings>(), Raw, Val) && Val >= 0 && Val < TC_MAX)
	{
		OutSettings = (TextureCompressionSettings)Val;
		return true;
	}
	return false;
}

bool FWcwTextureSpecResolver::TryParseDimensionsTag(const FAssetData& AssetData, int32& OutSizeX, int32& OutSizeY)
{
	FString Raw;
	if (!FindAssetTagString(AssetData, TEXT("Dimensions"), Raw))
	{
		return false;
	}
	TArray<FString> Parts;
	Raw.ToLower().ParseIntoArray(Parts, TEXT("x"), /*InCullEmpty=*/true);
	if (Parts.Num() >= 2)
	{
		Parts[0].TrimStartAndEndInline();
		Parts[1].TrimStartAndEndInline();
		const int32 X = FCString::Atoi(*Parts[0]);
		const int32 Y = FCString::Atoi(*Parts[1]);
		if (X > 0 && Y > 0)
		{
			OutSizeX = X;
			OutSizeY = Y;
			return true;
		}
	}
	return false;
}

bool FWcwTextureSpecResolver::TryEstimateBytesFromAssetData(
	const FAssetData& AssetData,
	const ITargetPlatform* TargetPlatform,
	int64& OutEstimatedBytes)
{
	OutEstimatedBytes = 0;

	int32 SrcX = 0;
	int32 SrcY = 0;
	TextureGroup Group = TEXTUREGROUP_World;
	TextureCompressionSettings Comp = TC_Default;
	if (!TryParseDimensionsTag(AssetData, SrcX, SrcY) ||
		!TryParseTextureGroupTag(AssetData, Group) ||
		!TryParseCompressionSettingsTag(AssetData, Comp))
	{
		return false;
	}

	bool bHasAlpha = false;
	FString AlphaTag;
	if (FindAssetTagString(AssetData, TEXT("HasAlphaChannel"), AlphaTag))
	{
		bHasAlpha = AlphaTag.Equals(TEXT("True"), ESearchCase::IgnoreCase) || AlphaTag.Equals(TEXT("1"));
	}

	bool bVT = false;
	FString VtTag;
	if (FindAssetTagString(AssetData, TEXT("VirtualTextureStreaming"), VtTag))
	{
		bVT = VtTag.Equals(TEXT("True"), ESearchCase::IgnoreCase) || VtTag.Equals(TEXT("1"));
	}

	TextureMipGenSettings AssetMipGen = TMGS_FromTextureGroup;
	FString MipTag;
	if (FindAssetTagString(AssetData, TEXT("MipGenSettings"), MipTag))
	{
		int64 MipVal = INDEX_NONE;
		if (TryResolveEnumTagValue(StaticEnum<TextureMipGenSettings>(), MipTag, MipVal) && MipVal >= 0 && MipVal < TMGS_MAX)
		{
			AssetMipGen = (TextureMipGenSettings)MipVal;
		}
	}

	const UTextureLODSettings* LODSettings = WcwTextureResolverInternal::ResolvePlatformLODSettings(TargetPlatform);
	const FTextureLODGroup* GroupEntry = LODSettings ? &LODSettings->GetTextureLODGroup(Group) : nullptr;

	const TextureMipGenSettings EffectiveMipGen = (AssetMipGen == TMGS_FromTextureGroup)
		? (GroupEntry ? (TextureMipGenSettings)GroupEntry->MipGenSettings : TMGS_SimpleAverage)
		: AssetMipGen;

	const float GroupDownscale = FMath::Clamp(GroupEntry ? (float)GroupEntry->Downscale : 1.0f, 1.0f, 8.0f);
	const int32 GroupMaxLODSize = (GroupEntry && GroupEntry->MaxLODSize > 0) ? GroupEntry->MaxLODSize : 16384;
	const int32 GroupLODBias = (GroupEntry) ? FMath::Max(0, GroupEntry->LODBias) : 0;

	const bool bIsPow2 = FMath::IsPowerOfTwo(SrcX) && FMath::IsPowerOfTwo(SrcY);
	const bool bForcedNoMipsNPOT = (EffectiveMipGen != TMGS_NoMipmaps) && !bIsPow2 && !bVT;
	const bool bGeneratesMips = (EffectiveMipGen != TMGS_NoMipmaps) && !bForcedNoMipsNPOT && (SrcX > 1 || SrcY > 1);

	int32 CookedX = SrcX;
	int32 CookedY = SrcY;
	int32 CookedMips = 1;

	if (!bGeneratesMips)
	{
		const float AppliedDownscale = (!bVT && GroupDownscale > 1.0f + KINDA_SMALL_NUMBER) ? GroupDownscale : 1.0f;
		CookedX = FMath::Max(1, FMath::FloorToInt((double)SrcX / (double)AppliedDownscale + 1e-4));
		CookedY = FMath::Max(1, FMath::FloorToInt((double)SrcY / (double)AppliedDownscale + 1e-4));
		while (GroupMaxLODSize > 0 && FMath::Max(CookedX, CookedY) > GroupMaxLODSize && (CookedX > 1 || CookedY > 1))
		{
			CookedX = FMath::Max(1, CookedX >> 1);
			CookedY = FMath::Max(1, CookedY >> 1);
		}
		CookedMips = 1;
	}
	else
	{
		CookedX = FMath::Max(1, SrcX >> GroupLODBias);
		CookedY = FMath::Max(1, SrcY >> GroupLODBias);
		while (GroupMaxLODSize > 0 && FMath::Max(CookedX, CookedY) > GroupMaxLODSize && (CookedX > 1 || CookedY > 1))
		{
			CookedX = FMath::Max(1, CookedX >> 1);
			CookedY = FMath::Max(1, CookedY >> 1);
		}
		CookedMips = (int32)FMath::FloorLog2((uint32)FMath::Max(CookedX, CookedY)) + 1;
	}

	const bool bPlatformASTC = WcwTextureResolverInternal::IsMobileASTCIniPlatform(TargetPlatform);
	FName Fmt = WcwTextureResolverInternal::DeduceIdealCompressedFormat(Comp, bHasAlpha, bPlatformASTC);
	const bool bMult4 = ((CookedX % 4) == 0) && ((CookedY % 4) == 0);
	if (!bPlatformASTC && WcwTextureResolverInternal::DoesCompressionSettingIntendBlock4x4(Comp) && !bMult4)
	{
		Fmt = (Comp == TC_HDR_Compressed) ? FName(TEXT("RGBA16F")) : FName(TEXT("BGRA8"));
	}

	OutEstimatedBytes = EstimateTextureBytes(CookedX, CookedY, CookedMips, Fmt);
	return true;
}

void FWcwTextureSpecResolver::EnsureSourceContentVariance(
	const UTexture* Texture,
	FWcwResolvedTextureSpec& InOutSpec,
	FWcwCachedTextureSourceScan* SharedCache)
{
	if (SharedCache && SharedCache->bVarianceEvaluated)
	{
		if (SharedCache->bVarianceValid)
		{
			InOutSpec.bIsFlatNormalMap = SharedCache->bIsFlatNormalMap;
			InOutSpec.bIsConstantColorTexture = SharedCache->bIsConstantColorTexture;
			InOutSpec.ColorMaxChannelSpread = SharedCache->ColorMaxChannelSpread;
		}
		return;
	}

	bool bFlatNormal = false;
	bool bConstColor = false;
	uint8 MaxSpread = 255;
	const bool bValid = InspectSourceContentVariance(Texture, bFlatNormal, bConstColor, MaxSpread);
	if (bValid)
	{
		InOutSpec.bIsFlatNormalMap = bFlatNormal;
		InOutSpec.bIsConstantColorTexture = bConstColor;
		InOutSpec.ColorMaxChannelSpread = MaxSpread;
	}

	if (SharedCache)
	{
		SharedCache->bVarianceEvaluated = true;
		SharedCache->bVarianceValid = bValid;
		SharedCache->bIsFlatNormalMap = bFlatNormal;
		SharedCache->bIsConstantColorTexture = bConstColor;
		SharedCache->ColorMaxChannelSpread = MaxSpread;
	}
}
