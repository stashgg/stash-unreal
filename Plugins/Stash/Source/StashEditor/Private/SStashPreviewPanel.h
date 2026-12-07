// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Editor preview panel: device frame, card, scanner and browser (Stash Native 3.1.0)

#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Widgets/SCompoundWidget.h"
#include "StashEditorSettings.h"
#include "StashPreviewDeviceCatalog.h"
#include "StashPreviewLayout.h"

class SBorder;
class SBox;
class SImage;
class SOverlay;
class IWebBrowserWindow;
class SWebBrowser;
class SStashPreviewDraggableSheet;
struct FSlateRoundedBoxBrush;
struct FWebNavigationRequest;
enum class EWebBrowserConsoleLogSeverity;

class SStashPreviewPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SStashPreviewPanel) {}
	SLATE_END_ARGS()

	virtual ~SStashPreviewPanel() override;

	void Construct(const FArguments& InArgs);
	void RefreshFromSession();
	/** window.stash_sdk.expand() / collapse(). */
	void SetCardExpanded(bool bExpanded);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	/** Drag-handle strip above the card content: 8 + 4 (pill) + 6. */
	static constexpr float DragHandleChromeHeight = 18.f;
	static constexpr float BrowserToolbarHeight = 44.f;
	static constexpr float DeviceBezelThickness = 12.f;
	static constexpr float BackdropFlashSeconds = 0.25f;
	/** Native ends checkout with a network error when the page has not loaded after 15 seconds. */
	static constexpr float LoadTimeoutSeconds = 15.f;

	// Controls
	FReply OnReloadClicked();
	FReply OnDismissClicked();
	FReply OnAndroidBackClicked();
	FReply OnToggleKeyboardClicked();
	FReply OnSimulateSuccessClicked();
	FReply OnSimulateFailureClicked();
	FReply OnToggleLockClicked();
	FReply OnSimulateNetworkErrorClicked();
	FReply OnSimulateScanClicked();
	FReply OnSimulateCameraDeniedClicked();
	FReply OnDimOverlayClicked();
	FReply OnBrowserCloseClicked();
	void OnDevicePresetChanged(TSharedPtr<FString> NewSelection, ESelectInfo::Type SelectInfo);

	// Card sheet drag and expansion
	void HandleDragDismiss();
	void HandleCardSheetHeightDrag(float ProvisionalSurfaceHeight);
	void HandleCardSheetDragEnded(float FinalSurfaceHeight, bool bDismissRequested);
	void ApplyCardExpandedState(bool bExpanded);
	void InvalidateSheetLayout();

	// Web views
	TSharedPtr<SWebBrowser> CreateWebBrowser(const FString& Url, bool bCard);
	void EnsureCardBrowser(const FString& Url);
	void EnsureBrowserSurface(const FString& Url);
	void StartCardLoad(const FString& Url);
	bool HandleCardBeforeNavigation(const FString& Url, const FWebNavigationRequest& Request);
	void HandleCardUrlChanged(const FText& InText);
	bool HandleCardLoadUrl(const FString& Method, const FString& Url, FString& OutResponse);
	void HandleCardConsoleMessage(const FString& Message, const FString& Source, int32 Line, EWebBrowserConsoleLogSeverity Severity);
	void HandleBrowserConsoleMessage(const FString& Message, const FString& Source, int32 Line, EWebBrowserConsoleLogSeverity Severity);
	void HandleCardLoadCompleted();
	void HandleCardLoadError();
	void HandleBrowserLoadCompleted();
	/** @param bRestoreAfterBlank true only for the OnLoadUrl scheme-handler path, which blanks the webview. */
	void HandlePreviewSchemeNavigation(const FString& Url, bool bRestoreAfterBlank = false);
	void InjectPageScripts(SWebBrowser& Browser, bool bWithStashSdk);
	/** Pushes the simulated device and card state that window.stash_sdk.getTelemetry() reports. */
	void PushTelemetryState();
	/** Push the selected device's mobile-emulation params (UA / mobile flag / platform) to the service; optionally reload. */
	void PushDeviceEmulation(bool bReload);

	// Layout
	FStashPreviewCardGeometry ComputeSheetGeometry() const;
	FMargin ComputeSheetPadding() const;
	FVector2D GetCardWebViewportSize() const;
	FVector2D GetBrowserWebViewportSize() const;
	/** Padding under the card web content: the bottom paint-through, or the keyboard when it is taller. */
	float GetWebContentBottomInset() const;
	bool IsCardDragDismissEnabled() const;
	bool IsCardExpandDragEnabled() const;
	bool IsSheetPresentation() const;
	bool IsPortraitCardApplied() const;
	FText DescribeActiveConfig() const;

	// Chrome
	void RebuildPreviewChrome();
	void RebuildDeviceChromeBrushes();
	void UpdateBackdropBrush();
	TSharedRef<SWidget> BuildControlsPanel();
	TSharedRef<SWidget> BuildDevicePreviewArea();
	TSharedRef<SWidget> BuildSheet();
	TSharedRef<SWidget> BuildScannerContent();
	TSharedRef<SWidget> BuildBrowserSurface();
	TSharedRef<SWidget> BuildDeviceChromeOverlays();
	/** Resolved device spec for the current preset + settings. Cached; refreshed each Tick and on preset change. */
	const FStashPreviewDeviceSpec& GetSelectedDeviceSpec() const;
	/** Recompute CachedDeviceSpec from the current preset and Project Settings (Custom device dims/platform). */
	void RefreshCachedDeviceSpec();
	FVector2D GetSelectedDeviceSize() const;
	FVector2D GetDeviceFrameSize() const;
	FMargin GetEffectiveInsets() const;
	/** True when a browser covers the status bar (light page) and the status glyphs turn dark. */
	bool IsStatusContentLight() const;
	FLinearColor GetStatusGlyphColor() const;
	/** Width of the top-center cutout, used to split the status bar into left/right ears (0 = no gap). */
	float GetStatusCutoutWidth() const;
	bool ShouldShowCellular() const;
	float GetKeyboardHeight() const;
	bool IsDeviceChromeEnabled() const;
	bool IsAndroidPreset() const;
	bool IsTabletDevice() const;
	bool GetEffectiveLandscape() const;

	TSharedPtr<SWebBrowser> CardWebBrowser;
	/** Window behind CardWebBrowser, kept for its load error code. Null when SWebBrowser created its own. */
	TSharedPtr<IWebBrowserWindow> CardBrowserWindow;
	/** Standalone browser, or the keepOpen browser over the card. Gets no window.stash_sdk. */
	TSharedPtr<SWebBrowser> BrowserWebBrowser;
	TSharedPtr<SOverlay> PreviewOverlay;
	TSharedPtr<SStashPreviewDraggableSheet> DraggableSheet;
	TSharedPtr<SBox> CardWebContentBox;
	TSharedPtr<SBox> BrowserWebContentBox;
	TSharedPtr<SImage> BackdropImage;

	TArray<TSharedPtr<FString>> DevicePresetOptions;
	TSharedPtr<FString> SelectedDevicePreset;
	EStashPreviewDevicePreset DevicePreset = EStashPreviewDevicePreset::iPhone14;
	/** Cached resolved spec, so Slate attribute lambdas do not rebuild an FString-bearing struct per call. */
	FStashPreviewDeviceSpec CachedDeviceSpec;
	/** Last platform pushed to the preview service; used to detect Custom-platform edits made in Project Settings. */
	EStashPreviewPlatform LastSyncedActivePlatform = EStashPreviewPlatform::iOS;
	/** Last user-agent this panel pushed to the service. Compared against the panel's own spec (not the
	 *  service-global UA) so multiple panels can't ping-pong reloads against each other. */
	FString LastPushedUserAgent;
	uint32 LastSessionSerial = 0;
	bool bDeviceLandscape = false;
	/** Landscape state to restore when a portrait card closes. */
	bool bRestoreLandscapeAfterSession = false;
	/** Latches a portrait-card rotation episode so the white flash fires once, not on every session refresh. */
	bool bPortraitEpisodeActive = false;
	bool bLastKeyboardVisible = false;
	/** Set when the keyboard expanded the card, so it collapses back when the keyboard hides. */
	bool bAutoExpandedForKeyboard = false;
	/** Android portrait card without a backdrop: brief white flash, as the rotation shows on device. */
	float BackdropFlashRemaining = -1.f;
	bool bShowBackdropFlashHint = false;

	FString LastCardUrl;
	FString LastBrowserUrl;
	float NetworkTimeoutRemaining = -1.f;
	FVector2D LastSyncedCardViewport = FVector2D::ZeroVector;
	FVector2D LastSyncedBrowserViewport = FVector2D::ZeroVector;

	bool bCardExpanded = false;
	/** Content height while the player drags the handle, or 0. */
	float CardDragContentHeight = 0.f;

	/** Simulate controls input. */
	FString SimulatedOrder;
	/** A webshop linking page URL, as the shop's QR code holds it; Simulate scan delivers its code, stash-link-preview. */
	FString SimulatedQrPayload = TEXT("https://hub.example.com/verify-custom-login?redirect=game%3A%2F%2Flogin%3Fcode%3Dstash-link-preview");

	TSharedPtr<FSlateBrush> BackdropBrush;
	TSharedPtr<FSlateRoundedBoxBrush> BottomSheetBrush;
	TSharedPtr<FSlateRoundedBoxBrush> FloatingSheetBrush;
	TSharedPtr<FSlateRoundedBoxBrush> ScannerFrameBrush;
	TSharedPtr<FSlateRoundedBoxBrush> CalloutBrush;
	TSharedPtr<FSlateRoundedBoxBrush> BezelBrush;
	TSharedPtr<FSlateRoundedBoxBrush> NotchBrush;
	TSharedPtr<FSlateRoundedBoxBrush> NotchBrushLandscape;
	TSharedPtr<FSlateRoundedBoxBrush> HomeIndicatorBrush;
	TSharedPtr<FSlateRoundedBoxBrush> KeepAliveBrush;
	TSharedPtr<FSlateRoundedBoxBrush> KeepAliveIconBrush;
};
