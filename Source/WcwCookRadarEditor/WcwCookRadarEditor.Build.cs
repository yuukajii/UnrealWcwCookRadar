// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

using UnrealBuildTool;

public class WcwCookRadarEditor : ModuleRules
{
	public WcwCookRadarEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DeveloperSettings"
		});

		// UE 5.5+ moved FInstancedStruct / TInstancedStruct into CoreUObject.
		if (Target.Version.MajorVersion == 5 && Target.Version.MinorVersion < 5)
		{
			PublicDependencyModuleNames.Add("StructUtils");
		}

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"UnrealEd",
			"TargetPlatform",
			"TextureFormat",
			"Settings",
			"AssetRegistry",
			"MessageLog",
			"ToolMenus",
			"ContentBrowser",
			"Slate",
			"SlateCore",
			"Json",
			"JsonUtilities",
			"Sockets",
			"Networking",
			"RHI",
			"RenderCore"
		});
	}
}
