// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Editor module: preview bridge, tab and PIE hooks (Stash Native 3.1.0)

#include "Modules/ModuleManager.h"
#include "Editor.h"
#include "StashEditorLog.h"
#include "StashEditorPreviewBridge.h"
#include "StashEditorPreviewService.h"
#include "StashEditorPreviewTab.h"
#include "StashPreviewSchemeHandler.h"
#include "ToolMenus.h"

DEFINE_LOG_CATEGORY(LogStashEditor);

class FStashEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		PreviewService = FStashEditorPreviewService::Get();
		FStashEditorPreviewBridge::Register(PreviewService);

		FStashEditorPreviewTab::RegisterTabSpawner();
		ToolMenusStartupHandle = UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&FStashEditorPreviewTab::RegisterMenuEntry));

		// Tear down any live preview session when PIE stops so state (open card, running CEF page,
		// late callbacks) never survives into the next PIE run. Stopping PIE fires no events.
		BeginPIEHandle = FEditorDelegates::BeginPIE.AddRaw(this, &FStashEditorModule::HandleBeginPIE);
		EndPIEHandle = FEditorDelegates::EndPIE.AddRaw(this, &FStashEditorModule::HandleEndPIE);

		// The scheme handler registers lazily, before the first preview web view, so editor startup does not
		// initialize CEF.
	}

	virtual void ShutdownModule() override
	{
		FEditorDelegates::BeginPIE.Remove(BeginPIEHandle);
		FEditorDelegates::EndPIE.Remove(EndPIEHandle);

		UnregisterStashPreviewSchemeHandler();

		FStashEditorPreviewBridge::Unregister();
		PreviewService.Reset();

		UToolMenus::UnRegisterStartupCallback(ToolMenusStartupHandle);
		if (UObjectInitialized() && UToolMenus::IsToolMenuUIEnabled() && UToolMenus::Get())
		{
			// Owner name must match the FToolMenuOwnerScoped in FStashEditorPreviewTab::RegisterMenuEntry.
			UToolMenus::Get()->UnregisterOwnerByName(FStashEditorPreviewTab::GetMenuOwnerName());
		}

		FStashEditorPreviewTab::UnregisterTabSpawner();
	}

private:
	void HandleBeginPIE(bool /*bIsSimulating*/)
	{
		// Clear transient flags so an aborted earlier session cannot carry into the next PIE run.
		FStashEditorPreviewService::Get()->ResetTransientSessionState();
	}

	void HandleEndPIE(bool /*bIsSimulating*/)
	{
		FStashEditorPreviewService::Get()->ResetPresentationState();
	}

	TSharedPtr<IStashEditorPreviewBridge> PreviewService;
	FDelegateHandle ToolMenusStartupHandle;
	FDelegateHandle BeginPIEHandle;
	FDelegateHandle EndPIEHandle;
};

IMPLEMENT_MODULE(FStashEditorModule, StashEditor);
