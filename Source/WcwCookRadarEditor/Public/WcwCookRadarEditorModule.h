// Copyright (c) 2026 WinterCrownWORKS. All Rights Reserved.
// Licensed under the MIT License. See LICENSE file in the project root.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleInterface.h"

class FWcwCookRadarEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

private:
	void RegisterMenus();
	void RegisterAssetContextMenuFor(const TCHAR* MenuName);
	void RegisterContentBrowserFolderExtender();
	void UnregisterContentBrowserFolderExtender();
	void StartLocalHttpBridge();
	void StopLocalHttpBridge();

	FDelegateHandle FolderExtenderDelegateHandle;
};
