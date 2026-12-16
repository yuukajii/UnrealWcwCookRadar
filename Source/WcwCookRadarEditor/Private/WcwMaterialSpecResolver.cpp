// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#include "WcwMaterialSpecResolver.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialFunctionInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "UObject/UnrealType.h"

namespace WcwMaterialResolverInternal
{
	static FString DescribeMaterialDomain(EMaterialDomain Domain)
	{
		switch (Domain)
		{
		case MD_Surface:       return TEXT("Surface");
		case MD_DeferredDecal: return TEXT("DeferredDecal");
		case MD_LightFunction: return TEXT("LightFunction");
		case MD_Volume:        return TEXT("Volume");
		case MD_PostProcess:   return TEXT("PostProcess");
		case MD_UI:            return TEXT("UI");
		default:               return TEXT("Other");
		}
	}

	static FString DescribeBlendMode(EBlendMode Mode)
	{
		switch (Mode)
		{
		case BLEND_Opaque:          return TEXT("Opaque");
		case BLEND_Masked:          return TEXT("Masked");
		case BLEND_Translucent:     return TEXT("Translucent");
		case BLEND_Additive:        return TEXT("Additive");
		case BLEND_Modulate:        return TEXT("Modulate");
		case BLEND_AlphaComposite:  return TEXT("AlphaComposite");
		case BLEND_AlphaHoldout:    return TEXT("AlphaHoldout");
		default:                    return TEXT("Other");
		}
	}

	static int32 ReadObjectIntProperty(const UObject* Obj, FName PropName, int32 Fallback = 0)
	{
		if (!Obj)
		{
			return Fallback;
		}
		if (const FIntProperty* IntProp = CastField<FIntProperty>(Obj->GetClass()->FindPropertyByName(PropName)))
		{
			return IntProp->GetPropertyValue_InContainer(Obj);
		}
		return Fallback;
	}

#if WITH_EDITORONLY_DATA
	static void TraverseExpressions(
		TConstArrayView<TObjectPtr<UMaterialExpression>> Expressions,
		TSet<const UMaterialFunctionInterface*>& ActiveCallStack,
		int32& TotalFunctionVisits,
		TSet<const UMaterialParameterCollection*>& UniqueMPCs,
		FWcwResolvedMaterialSpec& OutSpec)
	{
		constexpr int32 MaxDepth = 32;
		constexpr int32 MaxFunctionVisits = 256;

		for (const TObjectPtr<UMaterialExpression>& ExprPtr : Expressions)
		{
			const UMaterialExpression* Expr = ExprPtr.Get();
			if (!Expr)
			{
				continue;
			}

			if (const UMaterialExpressionCollectionParameter* MPCExpr = Cast<UMaterialExpressionCollectionParameter>(Expr))
			{
				if (const UMaterialParameterCollection* MPC = MPCExpr->Collection.Get())
				{
					if (!UniqueMPCs.Contains(MPC))
					{
						UniqueMPCs.Add(MPC);
						OutSpec.UniqueMPCNames.Add(MPC->GetName());
					}
				}
			}
			else if (Expr->IsA<UMaterialExpressionVertexInterpolator>())
			{
				OutSpec.VertexInterpolatorCount++;
			}
			else if (const UMaterialExpressionTextureSample* TexSample = Cast<UMaterialExpressionTextureSample>(Expr))
			{
				OutSpec.TotalTextureSampleCount++;
				if (TexSample->SamplerSource == SSM_FromTextureAsset)
				{
					OutSpec.DedicatedTextureSamplerCount++;
				}
				else
				{
					OutSpec.SharedTextureSamplerCount++;
				}
			}
			else if (const UMaterialExpressionMaterialFunctionCall* FuncCall = Cast<UMaterialExpressionMaterialFunctionCall>(Expr))
			{
				if (const UMaterialFunctionInterface* FuncIfc = FuncCall->MaterialFunction.Get())
				{
					if (!ActiveCallStack.Contains(FuncIfc) && ActiveCallStack.Num() < MaxDepth && TotalFunctionVisits < MaxFunctionVisits)
					{
						ActiveCallStack.Add(FuncIfc);
						TotalFunctionVisits++;
						OutSpec.CalledMaterialFunctionCount++;
						if (const UMaterialFunction* BaseFunc = Cast<UMaterialFunction>(FuncIfc->GetBaseFunction()))
						{
							TraverseExpressions(BaseFunc->GetExpressions(), ActiveCallStack, TotalFunctionVisits, UniqueMPCs, OutSpec);
						}
						ActiveCallStack.Remove(FuncIfc);
					}
				}
			}
		}
	}
#endif
}

TSharedPtr<FWcwResolvedMaterialSpec> FWcwMaterialSpecResolver::ResolveMaterial(const UMaterial* Material)
{
	if (!Material)
	{
		return nullptr;
	}

	TSharedPtr<FWcwResolvedMaterialSpec> Spec = MakeShared<FWcwResolvedMaterialSpec>();
	Spec->MaterialDomainLabel = WcwMaterialResolverInternal::DescribeMaterialDomain(Material->MaterialDomain);
	Spec->BlendModeLabel = WcwMaterialResolverInternal::DescribeBlendMode(Material->GetBlendMode());

	int32 CustomUVs = WcwMaterialResolverInternal::ReadObjectIntProperty(Material, TEXT("NumCustomizedUVs"), 0);
#if WITH_EDITORONLY_DATA
	if (CustomUVs == 0)
	{
		if (const UObject* EditorData = reinterpret_cast<const UObject*>(Material->GetEditorOnlyData()))
		{
			CustomUVs = WcwMaterialResolverInternal::ReadObjectIntProperty(EditorData, TEXT("NumCustomizedUVs"), 0);
		}
	}
	Spec->CustomizedUVCount = FMath::Max(0, CustomUVs);

	TSet<const UMaterialFunctionInterface*> ActiveCallStack;
	int32 TotalFunctionVisits = 0;
	TSet<const UMaterialParameterCollection*> UniqueMPCs;
	WcwMaterialResolverInternal::TraverseExpressions(Material->GetExpressions(), ActiveCallStack, TotalFunctionVisits, UniqueMPCs, *Spec);
	Spec->UniqueMPCCount = UniqueMPCs.Num();
#else
	Spec->CustomizedUVCount = FMath::Max(0, CustomUVs);
#endif

	Spec->TotalVertexInterpolatorAndCustomUVs = Spec->VertexInterpolatorCount + Spec->CustomizedUVCount;
	return Spec;
}
