// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Editor preview panel: device frame, card, scanner and browser (Stash Native 3.1.0)

#include "SStashPreviewPanel.h"
#include "SStashPreviewCornerMask.h"
#include "SStashPreviewDraggableSheet.h"
#include "SStashPreviewKeyboard.h"
#include "SStashPreviewStatusIcons.h"
#include "StashEditorLog.h"
#include "StashEditorPreviewService.h"
#include "StashPreviewCallbackUrl.h"
#include "StashPreviewJsBridge.h"
#include "StashPreviewSchemeHandler.h"
#include "Async/Async.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Interfaces/IPluginManager.h"
#include "Modules/ModuleManager.h"
#if STASH_HAS_WEBBROWSER
#include "IWebBrowserSingleton.h"
#include "IWebBrowserWindow.h"
#include "SWebBrowser.h"
#include "WebBrowserModule.h"
#endif
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	/** Dark card surface behind the drag handle and the bottom paint-through. */
	const FLinearColor SheetShellColor(0.12f, 0.12f, 0.14f, 1.f);
	const FLinearColor BrowserChromeColor(0.97f, 0.97f, 0.98f, 1.f);
	constexpr float SheetCornerRadius = 12.f;
	/** Page calls logged to the console by the injected scripts start with this. */
	constexpr TCHAR ConsolePrefix[] = TEXT("__STASH_PREVIEW__:");
	constexpr int32 ConsolePrefixLen = UE_ARRAY_COUNT(ConsolePrefix) - 1;

	FString PlatformLabel(EStashPreviewPlatform Platform)
	{
		return Platform == EStashPreviewPlatform::Android ? TEXT("Android") : TEXT("iOS");
	}

	FString PresetOptionLabel(const FStashPreviewDeviceSpec& Spec)
	{
		return FString::Printf(TEXT("%s — %s"), *PlatformLabel(Spec.Platform), *Spec.DisplayName);
	}

	FText YesNo(bool bValue)
	{
		return FText::FromString(bValue ? TEXT("yes") : TEXT("no"));
	}

	/** Scanner text with the native default for empty values. */
	FText ScannerText(const FString& Value, const TCHAR* Default)
	{
		return FText::FromString(Value.IsEmpty() ? FString(Default) : Value);
	}

	/** Host part of a URL, for the browser toolbar. */
	FString UrlHost(const FString& Url)
	{
		FString Rest = Url;
		int32 SchemeEnd = INDEX_NONE;
		if (Rest.FindChar(TEXT(':'), SchemeEnd) && Rest.Mid(SchemeEnd, 3) == TEXT("://"))
		{
			Rest.RightChopInline(SchemeEnd + 3);
		}
		int32 PathStart = INDEX_NONE;
		if (Rest.FindChar(TEXT('/'), PathStart))
		{
			Rest.LeftInline(PathStart);
		}
		return Rest;
	}

	/** Schemes the card web view loads itself; anything else is a deep link. */
	bool IsWebSchemeUrl(const FString& Url)
	{
		static const TCHAR* const Schemes[] = { TEXT("http://"), TEXT("https://"), TEXT("about:"), TEXT("data:"), TEXT("blob:"), TEXT("file:"), TEXT("javascript:") };
		for (const TCHAR* Scheme : Schemes)
		{
			if (Url.StartsWith(Scheme, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}

	/** Page call for a stash-pay result deep link (any scheme), or empty. */
	FString DeepLinkResultPath(const FString& Url)
	{
		if (Url.Contains(TEXT("stash-pay/success"), ESearchCase::IgnoreCase))
		{
			return TEXT("paymentSuccess");
		}
		if (Url.Contains(TEXT("stash-pay/failure"), ESearchCase::IgnoreCase))
		{
			return TEXT("paymentFailure");
		}
		if (Url.Contains(TEXT("stash-pay/cancel"), ESearchCase::IgnoreCase))
		{
			return TEXT("close");
		}
		return FString();
	}

	FString JsonString(const FString& Value)
	{
		FString Escaped = Value;
		Escaped.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
		Escaped.ReplaceInline(TEXT("\""), TEXT("\\\""));
		return FString::Printf(TEXT("\"%s\""), *Escaped);
	}

	/** Version of the Stash plugin, which equals the Stash Native version it embeds. */
	FString StashSdkVersionJson()
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("Stash"));
		return Plugin.IsValid() ? JsonString(Plugin->GetDescriptor().VersionName) : FString(TEXT("null"));
	}

	// --- Device-chrome (notch) metrics ---------------------------------------------------------------
	// Per-notch-type geometry, kept in one table so the notch switch isn't repeated across the status bar,
	// the portrait/landscape cutout overlays, and the cutout brushes.

	/** Static per-notch metrics. Sentinel -1 = "derive from device size" (resolved in ResolveNotchDims). */
	struct FStashPreviewNotchMetrics
	{
		/** Cutout width, also the portrait status-bar center gap. -1 = derive from device width. */
		float CutoutWidth = 0.f;
		float PortraitHeight = 0.f;
		FMargin PortraitPadding = FMargin(0.f);
		float LandscapeWidth = 0.f;
		/** -1 = derive from device height. */
		float LandscapeHeight = 0.f;
		FMargin LandscapePadding = FMargin(0.f);
		/** Cutout brush corner radii (TL, TR, BR, BL). */
		FVector4 PortraitBrushCorners = FVector4(0.f);
		FVector4 LandscapeBrushCorners = FVector4(0.f);
	};

	FStashPreviewNotchMetrics GetNotchMetrics(EStashPreviewNotchType Type)
	{
		switch (Type)
		{
		case EStashPreviewNotchType::Notch:
			// Portrait: flush to the top bezel (square top, rounded bottom). Landscape: notch on the leading
			// (left) edge — square left, rounded right.
			return { -1.f, 32.f, FMargin(0.f),
			         32.f, -1.f, FMargin(0.f),
			         FVector4(0.f, 0.f, 14.f, 14.f), FVector4(0.f, 14.f, 14.f, 0.f) };
		case EStashPreviewNotchType::DynamicIsland:
			return { 125.f, 36.f, FMargin(0.f, 11.f, 0.f, 0.f),
			         36.f, 125.f, FMargin(11.f, 0.f, 0.f, 0.f),
			         FVector4(18.f, 18.f, 18.f, 18.f), FVector4(18.f, 18.f, 18.f, 18.f) };
		case EStashPreviewNotchType::PunchHole:
			return { 20.f, 20.f, FMargin(0.f, 8.f, 0.f, 0.f),
			         20.f, 20.f, FMargin(8.f, 0.f, 0.f, 0.f),
			         FVector4(10.f, 10.f, 10.f, 10.f), FVector4(10.f, 10.f, 10.f, 10.f) };
		default:
			return FStashPreviewNotchMetrics();
		}
	}

	/** Cutout box dimensions resolved for the given orientation and device size. */
	struct FStashPreviewNotchDims
	{
		float Width = 0.f;
		float Height = 0.f;
		FMargin Padding = FMargin(0.f);
	};

	FStashPreviewNotchDims ResolveNotchDims(EStashPreviewNotchType Type, const FVector2D& DeviceSize, bool bLandscape)
	{
		const FStashPreviewNotchMetrics M = GetNotchMetrics(Type);
		FStashPreviewNotchDims Out;
		if (!bLandscape)
		{
			Out.Width = M.CutoutWidth < 0.f ? FMath::Clamp(DeviceSize.X * 0.45f, 120.f, 180.f) : M.CutoutWidth;
			Out.Height = M.PortraitHeight;
			Out.Padding = M.PortraitPadding;
		}
		else
		{
			Out.Width = M.LandscapeWidth;
			Out.Height = M.LandscapeHeight < 0.f ? FMath::Clamp(DeviceSize.Y * 0.42f, 110.f, 175.f) : M.LandscapeHeight;
			Out.Padding = M.LandscapePadding;
		}
		return Out;
	}

	/** Presets in combo order: catalog entries followed by Custom. */
	TArray<EStashPreviewDevicePreset> BuildPresetOrder()
	{
		TArray<EStashPreviewDevicePreset> Order;
		for (const FStashPreviewDeviceSpec& Spec : StashPreviewGetDeviceCatalog())
		{
			Order.Add(Spec.Preset);
		}
		Order.Add(EStashPreviewDevicePreset::Custom);
		return Order;
	}

#if STASH_HAS_WEBBROWSER
	/**
	 * CEF request-context callback (game thread): stamps the selected device's mobile user-agent and
	 * client-hint headers onto every request so the checkout page serves its true iOS/Android experience.
	 * Reads the singleton service, so it stays valid across preview-panel lifetimes.
	 */
	void StashPreviewInjectMobileHeaders(FString /*Url*/, FString /*ResourceType*/, FContextRequestHeaders& AdditionalHeaders, const bool /*bAllowCredentials*/)
	{
		const TSharedRef<FStashEditorPreviewService> Service = FStashEditorPreviewService::Get();
		const FString& UserAgent = Service->GetPreviewUserAgent();
		if (UserAgent.IsEmpty())
		{
			return;
		}
		AdditionalHeaders.Add(TEXT("User-Agent"), UserAgent);
		AdditionalHeaders.Add(TEXT("sec-ch-ua-mobile"), Service->IsPreviewMobile() ? TEXT("?1") : TEXT("?0"));
		AdditionalHeaders.Add(TEXT("sec-ch-ua-platform"), FString::Printf(TEXT("\"%s\""), *Service->GetPreviewPlatformHint()));
	}

	/** CEF's net::ERR_ABORTED: a load replaced by another one or a cancelled navigation, not a network failure. */
	constexpr int32 CefErrorAborted = -3;
#endif
}

void SStashPreviewPanel::Construct(const FArguments& InArgs)
{
	const UStashEditorSettings* Settings = GetDefault<UStashEditorSettings>();
	DevicePreset = Settings ? Settings->DefaultDevicePreset : EStashPreviewDevicePreset::iPhone14;

	DevicePresetOptions.Reset();
	int32 SelectedIndex = INDEX_NONE;
	const TArray<EStashPreviewDevicePreset> PresetOrder = BuildPresetOrder();
	for (int32 Index = 0; Index < PresetOrder.Num(); ++Index)
	{
		const EStashPreviewDevicePreset Preset = PresetOrder[Index];
		const FString Label = Preset == EStashPreviewDevicePreset::Custom
			? FString(TEXT("Custom (Project Settings)"))
			: PresetOptionLabel(StashPreviewGetDeviceSpec(Preset, EStashPreviewPlatform::iOS, 0.f, 0.f));
		DevicePresetOptions.Add(MakeShared<FString>(Label));
		if (Preset == DevicePreset)
		{
			SelectedIndex = Index;
		}
	}
	if (SelectedIndex == INDEX_NONE)
	{
		DevicePreset = EStashPreviewDevicePreset::iPhone14;
		SelectedIndex = PresetOrder.IndexOfByKey(DevicePreset);
	}
	SelectedDevicePreset = DevicePresetOptions[SelectedIndex];

	RebuildDeviceChromeBrushes();
	FStashEditorPreviewService::Get()->RegisterPreviewPanel(SharedThis(this));
	LastSyncedActivePlatform = GetSelectedDeviceSpec().Platform;
	FStashEditorPreviewService::Get()->SetActivePlatform(LastSyncedActivePlatform);
	PushDeviceEmulation(false);
	ChildSlot
	[
		SNew(SSplitter)
		.Orientation(Orient_Horizontal)
		+ SSplitter::Slot()
		.Value(0.28f)
		[
			BuildControlsPanel()
		]
		+ SSplitter::Slot()
		.Value(0.72f)
		[
			BuildDevicePreviewArea()
		]
	];
	RefreshFromSession();
}

SStashPreviewPanel::~SStashPreviewPanel()
{
	// Symmetric with RegisterPreviewPanel in Construct. Passing an empty pointer removes the now-expired
	// weak entry (this instance) without a shared ref to a destructing object.
	FStashEditorPreviewService::Get()->UnregisterPreviewPanel(nullptr);
}

void SStashPreviewPanel::RefreshFromSession()
{
	const FStashPreviewSession& Session = FStashEditorPreviewService::Get()->GetSession();

	if (Session.Serial != LastSessionSerial)
	{
		// New presentation: start from the resting card and fresh web views.
		LastSessionSerial = Session.Serial;
		bCardExpanded = false;
		CardDragContentHeight = 0.f;
		bAutoExpandedForKeyboard = false;
		CardWebBrowser.Reset();
		CardBrowserWindow.Reset();
		BrowserWebBrowser.Reset();
		LastCardUrl.Reset();
		LastBrowserUrl.Reset();
	}

	if (IsPortraitCardApplied())
	{
		// A real device only flashes when the game was landscape before the portrait card. The latch keeps
		// it one flash per card.
		if (!bPortraitEpisodeActive)
		{
			bPortraitEpisodeActive = true;
			if (bDeviceLandscape)
			{
				bRestoreLandscapeAfterSession = true;
				bDeviceLandscape = false;
				if (IsAndroidPreset() && Session.BackdropBytes.Num() == 0)
				{
					// Without a backdrop bitmap the real Android rotation flashes white.
					BackdropFlashRemaining = BackdropFlashSeconds;
					bShowBackdropFlashHint = true;
				}
			}
		}
	}
	else
	{
		bPortraitEpisodeActive = false;
		// A browser opened from a portrait card keeps portrait until it closes, as on iOS.
		if (!Session.bIsOpen)
		{
			if (bRestoreLandscapeAfterSession)
			{
				bRestoreLandscapeAfterSession = false;
				bDeviceLandscape = true;
			}
			BackdropFlashRemaining = -1.f;
		}
	}
	if (Session.bIsOpen && Session.BackdropBytes.Num() > 0)
	{
		bShowBackdropFlashHint = false;
	}

	const bool bKeyboardNowVisible = Session.bIsOpen && Session.bKeyboardVisible;
	if (bKeyboardNowVisible && !bLastKeyboardVisible)
	{
		// Native expands the card while the keyboard is up.
		if (Session.IsCardOpen() && !bCardExpanded && CardDragContentHeight <= 0.f && ComputeSheetGeometry().CanExpand())
		{
			bAutoExpandedForKeyboard = true;
			ApplyCardExpandedState(true);
		}
#if STASH_HAS_WEBBROWSER
		// Keep the focused field visible above the keyboard, as WKWebView and Chrome do.
		const TSharedPtr<SWebBrowser> FocusedBrowser = Session.IsBrowserSurfaceOpen() ? BrowserWebBrowser : CardWebBrowser;
		if (FocusedBrowser.IsValid())
		{
			FocusedBrowser->ExecuteJavascript(TEXT("setTimeout(function(){var el=document.activeElement;if(el&&el.scrollIntoView){try{el.scrollIntoView({block:'nearest'});}catch(e){}}},50);"));
		}
#endif
	}
	else if (!bKeyboardNowVisible && bLastKeyboardVisible && bAutoExpandedForKeyboard)
	{
		bAutoExpandedForKeyboard = false;
		if (Session.IsCardOpen())
		{
			ApplyCardExpandedState(false);
		}
	}
	if (bKeyboardNowVisible != bLastKeyboardVisible)
	{
		LastSyncedCardViewport = FVector2D::ZeroVector;
		LastSyncedBrowserViewport = FVector2D::ZeroVector;
	}
	bLastKeyboardVisible = bKeyboardNowVisible;

	if (Session.IsCardOpen())
	{
		EnsureCardBrowser(Session.CurrentUrl);
	}
	else
	{
		NetworkTimeoutRemaining = -1.f;
		LastCardUrl.Reset();
		LastSyncedCardViewport = FVector2D::ZeroVector;
		CardWebBrowser.Reset();
		CardBrowserWindow.Reset();
		if (CardWebContentBox.IsValid())
		{
			CardWebContentBox->SetContent(SNullWidget::NullWidget);
		}
	}

	if (Session.IsBrowserSurfaceOpen())
	{
		EnsureBrowserSurface(Session.bOverlayBrowserOpen ? Session.OverlayBrowserUrl : Session.CurrentUrl);
	}
	else
	{
		LastBrowserUrl.Reset();
		LastSyncedBrowserViewport = FVector2D::ZeroVector;
		BrowserWebBrowser.Reset();
		if (BrowserWebContentBox.IsValid())
		{
			BrowserWebContentBox->SetContent(SNullWidget::NullWidget);
		}
	}

	RebuildPreviewChrome();
}

const FStashPreviewDeviceSpec& SStashPreviewPanel::GetSelectedDeviceSpec() const
{
	return CachedDeviceSpec;
}

void SStashPreviewPanel::RefreshCachedDeviceSpec()
{
	const UStashEditorSettings* Settings = GetDefault<UStashEditorSettings>();
	CachedDeviceSpec = StashPreviewGetDeviceSpec(
		DevicePreset,
		Settings ? Settings->CustomDevicePlatform : EStashPreviewPlatform::iOS,
		Settings ? Settings->CustomDeviceWidth : 390.f,
		Settings ? Settings->CustomDeviceHeight : 844.f);
}

bool SStashPreviewPanel::IsTabletDevice() const
{
	return GetSelectedDeviceSpec().bTablet;
}

bool SStashPreviewPanel::IsAndroidPreset() const
{
	return GetSelectedDeviceSpec().Platform == EStashPreviewPlatform::Android;
}

bool SStashPreviewPanel::IsDeviceChromeEnabled() const
{
	const UStashEditorSettings* Settings = GetDefault<UStashEditorSettings>();
	return Settings && Settings->bShowDeviceChrome;
}

FMargin SStashPreviewPanel::GetEffectiveInsets() const
{
	return GetSelectedDeviceSpec().GetInsets(GetEffectiveLandscape());
}

bool SStashPreviewPanel::IsStatusContentLight() const
{
	return FStashEditorPreviewService::Get()->GetSession().IsBrowserSurfaceOpen();
}

FLinearColor SStashPreviewPanel::GetStatusGlyphColor() const
{
	return IsStatusContentLight()
		? FLinearColor(0.05f, 0.05f, 0.06f, 1.f)
		: FLinearColor::White;
}

float SStashPreviewPanel::GetStatusCutoutWidth() const
{
	if (GetEffectiveLandscape())
	{
		// Landscape status bar isn't split by a center cutout.
		return 0.f;
	}
	return ResolveNotchDims(GetSelectedDeviceSpec().NotchType, GetSelectedDeviceSize(), false).Width;
}

bool SStashPreviewPanel::ShouldShowCellular() const
{
	// Tablets are treated as wifi-only (no cellular glyph).
	return !GetSelectedDeviceSpec().bTablet;
}

float SStashPreviewPanel::GetKeyboardHeight() const
{
	const FStashPreviewDeviceSpec& Spec = GetSelectedDeviceSpec();
	const bool bLandscape = GetEffectiveLandscape();
	// Never let the keyboard swallow more than half the (short) landscape screen.
	return FMath::Min(Spec.GetKeyboardHeight(bLandscape), static_cast<float>(Spec.GetSize(bLandscape).Y) * 0.5f);
}

bool SStashPreviewPanel::IsPortraitCardApplied() const
{
	// Native applies the portrait preference on phones and ignores it on tablets.
	return FStashEditorPreviewService::Get()->GetSession().WantsPortraitCard() && !IsTabletDevice();
}

bool SStashPreviewPanel::GetEffectiveLandscape() const
{
	return IsPortraitCardApplied() ? false : bDeviceLandscape;
}

bool SStashPreviewPanel::IsSheetPresentation() const
{
	const FStashPreviewSession& Session = FStashEditorPreviewService::Get()->GetSession();
	return Session.IsCardOpen() || Session.IsScannerOpen();
}

bool SStashPreviewPanel::IsCardDragDismissEnabled() const
{
	return IsSheetPresentation() && FStashEditorPreviewService::Get()->GetSession().AllowsUserDismiss();
}

bool SStashPreviewPanel::IsCardExpandDragEnabled() const
{
	const FStashPreviewSession& Session = FStashEditorPreviewService::Get()->GetSession();
	if (!Session.IsCardOpen() || Session.bLocked)
	{
		return false;
	}
	const FStashPreviewCardGeometry Geometry = ComputeSheetGeometry();
	return Geometry.bBottomAttached && Geometry.CanExpand();
}

FStashPreviewCardGeometry SStashPreviewPanel::ComputeSheetGeometry() const
{
	const FStashPreviewSession& Session = FStashEditorPreviewService::Get()->GetSession();
	const bool bCard = Session.IsCardOpen();
	// The scanner uses the card frame with the default sizes.
	return StashPreviewComputeCardGeometry(
		bCard ? Session.CardConfig : FStashCardConfig(),
		GetSelectedDeviceSize(),
		GetEffectiveInsets(),
		DragHandleChromeHeight,
		Session.bKeyboardVisible ? GetKeyboardHeight() : 0.f,
		bCard && bCardExpanded,
		bCard ? CardDragContentHeight : 0.f);
}

FMargin SStashPreviewPanel::ComputeSheetPadding() const
{
	const FStashPreviewCardGeometry Geometry = ComputeSheetGeometry();
	const FVector2D DeviceSize = GetSelectedDeviceSize();
	return FMargin(
		static_cast<float>(Geometry.Position.X),
		static_cast<float>(Geometry.Position.Y),
		FMath::Max(0.f, static_cast<float>(DeviceSize.X - Geometry.Position.X - Geometry.Size.X)),
		FMath::Max(0.f, static_cast<float>(DeviceSize.Y - Geometry.Position.Y - Geometry.Size.Y)));
}

float SStashPreviewPanel::GetWebContentBottomInset() const
{
	const FStashPreviewCardGeometry Geometry = ComputeSheetGeometry();
	float Inset = Geometry.BottomPaintThrough;
	if (Geometry.bBottomAttached && FStashEditorPreviewService::Get()->GetSession().bKeyboardVisible)
	{
		Inset = FMath::Max(Inset, GetKeyboardHeight());
	}
	// Leave some content visible above a tall keyboard.
	const float MaxInset = FMath::Max(0.f, static_cast<float>(Geometry.Size.Y) - DragHandleChromeHeight - 40.f);
	return FMath::Min(Inset, MaxInset);
}

FVector2D SStashPreviewPanel::GetCardWebViewportSize() const
{
	if (!FStashEditorPreviewService::Get()->GetSession().IsCardOpen())
	{
		return FVector2D::ZeroVector;
	}
	const FStashPreviewCardGeometry Geometry = ComputeSheetGeometry();
	return FVector2D(
		Geometry.Size.X,
		FMath::Max(1.f, static_cast<float>(Geometry.Size.Y) - DragHandleChromeHeight - GetWebContentBottomInset()));
}

FVector2D SStashPreviewPanel::GetBrowserWebViewportSize() const
{
	const FStashPreviewSession& Session = FStashEditorPreviewService::Get()->GetSession();
	if (!Session.IsBrowserSurfaceOpen())
	{
		return FVector2D::ZeroVector;
	}
	FVector2D Size = GetSelectedDeviceSize();
	float Height = static_cast<float>(Size.Y) - GetEffectiveInsets().Top - BrowserToolbarHeight;
	if (Session.bKeyboardVisible)
	{
		Height -= GetKeyboardHeight();
	}
	Size.Y = FMath::Max(1.f, Height);
	return Size;
}

// --- Player input -------------------------------------------------------------------------------------

FReply SStashPreviewPanel::OnDimOverlayClicked()
{
	const TSharedRef<FStashEditorPreviewService> Service = FStashEditorPreviewService::Get();
	if (Service->GetSession().bKeyboardVisible)
	{
		// Tapping outside an input dismisses the keyboard first, like on device.
		Service->SetKeyboardVisible(false, FString());
		return FReply::Handled();
	}
	Service->HandleUserDismiss();
	return FReply::Handled();
}

FReply SStashPreviewPanel::OnBrowserCloseClicked()
{
	FStashEditorPreviewService::Get()->HandleBrowserCloseButton();
	return FReply::Handled();
}

void SStashPreviewPanel::HandleDragDismiss()
{
	FStashEditorPreviewService::Get()->HandleUserDismiss();
}

void SStashPreviewPanel::SetCardExpanded(bool bExpanded)
{
	if (!FStashEditorPreviewService::Get()->GetSession().IsCardOpen())
	{
		return;
	}
	// The page took over the card height.
	bAutoExpandedForKeyboard = false;
	ApplyCardExpandedState(bExpanded);
}

void SStashPreviewPanel::ApplyCardExpandedState(bool bExpanded)
{
	bCardExpanded = bExpanded;
	CardDragContentHeight = 0.f;
	InvalidateSheetLayout();
}

void SStashPreviewPanel::InvalidateSheetLayout()
{
	LastSyncedCardViewport = FVector2D::ZeroVector;
	if (PreviewOverlay.IsValid())
	{
		PreviewOverlay->Invalidate(EInvalidateWidget::LayoutAndVolatility);
	}
	if (DraggableSheet.IsValid())
	{
		DraggableSheet->Invalidate(EInvalidateWidget::LayoutAndVolatility);
	}
}

void SStashPreviewPanel::HandleCardSheetHeightDrag(float ProvisionalSurfaceHeight)
{
	const FStashPreviewCardGeometry Geometry = ComputeSheetGeometry();
	const float ChromeHeight = static_cast<float>(Geometry.Size.Y) - Geometry.ContentHeight;
	CardDragContentHeight = FMath::Clamp(ProvisionalSurfaceHeight - ChromeHeight, Geometry.RestingContentHeight, Geometry.ExpandedContentHeight);
	InvalidateSheetLayout();
}

void SStashPreviewPanel::HandleCardSheetDragEnded(float FinalSurfaceHeight, bool bDismissRequested)
{
	if (bDismissRequested)
	{
		bCardExpanded = false;
		CardDragContentHeight = 0.f;
		return;
	}
	const FStashPreviewCardGeometry Geometry = ComputeSheetGeometry();
	const float ChromeHeight = static_cast<float>(Geometry.Size.Y) - Geometry.ContentHeight;
	const float SnapThreshold = Geometry.RestingContentHeight + (Geometry.ExpandedContentHeight - Geometry.RestingContentHeight) * 0.5f;
	ApplyCardExpandedState(FinalSurfaceHeight - ChromeHeight >= SnapThreshold);
}

void SStashPreviewPanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	// Resolve the device spec once per frame instead of in every attribute lambda. Refreshing here keeps
	// live Project Settings edits (Custom device dimensions) reflecting with at most one frame of latency.
	RefreshCachedDeviceSpec();
	if (CachedDeviceSpec.Platform != LastSyncedActivePlatform)
	{
		// Editing the Custom device platform must also update behavior that reads Session.ActivePlatform
		// (Close Browser, backdrop, keep-alive), not just the live chrome.
		LastSyncedActivePlatform = CachedDeviceSpec.Platform;
		FStashEditorPreviewService::Get()->SetActivePlatform(CachedDeviceSpec.Platform);
	}
	if (CachedDeviceSpec.UserAgent != LastPushedUserAgent)
	{
		// Live Project Settings edits (Custom platform, or a size crossing the tablet threshold) change the
		// emulated user-agent; push it and reload so the page re-fetches with the new platform identity.
		PushDeviceEmulation(true);
	}

	const TSharedRef<FStashEditorPreviewService> Service = FStashEditorPreviewService::Get();
	if (Service->GetSession().IsCardOpen() && NetworkTimeoutRemaining >= 0.f)
	{
		NetworkTimeoutRemaining -= InDeltaTime;
		if (NetworkTimeoutRemaining <= 0.f)
		{
			NetworkTimeoutRemaining = -1.f;
			if (!Service->GetSession().bPageLoadedFired)
			{
				UE_LOG(LogStashEditor, Log, TEXT("[StashPreview] Checkout did not load within %.0f s"), LoadTimeoutSeconds);
				Service->NotifyLoadFailed();
			}
		}
	}
	if (BackdropFlashRemaining > 0.f)
	{
		BackdropFlashRemaining -= InDeltaTime;
		if (PreviewOverlay.IsValid())
		{
			PreviewOverlay->Invalidate(EInvalidateWidget::LayoutAndVolatility);
		}
	}
#if STASH_HAS_WEBBROWSER
	if (CardWebBrowser.IsValid() && CardWebContentBox.IsValid())
	{
		const FVector2D TargetSize = GetCardWebViewportSize();
		if (!TargetSize.Equals(LastSyncedCardViewport, 1.f))
		{
			LastSyncedCardViewport = TargetSize;
			CardWebContentBox->Invalidate(EInvalidateWidget::LayoutAndVolatility);
			CardWebBrowser->Invalidate(EInvalidateWidget::LayoutAndVolatility);
			PushTelemetryState();
		}
	}
	if (BrowserWebBrowser.IsValid() && BrowserWebContentBox.IsValid())
	{
		const FVector2D TargetSize = GetBrowserWebViewportSize();
		if (!TargetSize.Equals(LastSyncedBrowserViewport, 1.f))
		{
			LastSyncedBrowserViewport = TargetSize;
			BrowserWebContentBox->Invalidate(EInvalidateWidget::LayoutAndVolatility);
			BrowserWebBrowser->Invalidate(EInvalidateWidget::LayoutAndVolatility);
		}
	}
#endif
}

FReply SStashPreviewPanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape && IsAndroidPreset())
	{
		FStashEditorPreviewService::Get()->HandleAndroidBack();
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

FVector2D SStashPreviewPanel::GetSelectedDeviceSize() const
{
	return GetSelectedDeviceSpec().GetSize(GetEffectiveLandscape());
}

FVector2D SStashPreviewPanel::GetDeviceFrameSize() const
{
	FVector2D Size = GetSelectedDeviceSize();
	if (IsDeviceChromeEnabled())
	{
		Size.X += 2.f * DeviceBezelThickness;
		Size.Y += 2.f * DeviceBezelThickness;
	}
	return Size;
}

// --- Controls -----------------------------------------------------------------------------------------

FReply SStashPreviewPanel::OnReloadClicked()
{
#if STASH_HAS_WEBBROWSER
	const FStashPreviewSession& Session = FStashEditorPreviewService::Get()->GetSession();
	if (Session.IsBrowserSurfaceOpen() && BrowserWebBrowser.IsValid())
	{
		BrowserWebBrowser->Reload();
	}
	else if (Session.IsCardOpen() && CardWebBrowser.IsValid())
	{
		StartCardLoad(Session.CurrentUrl);
	}
#endif
	return FReply::Handled();
}

FReply SStashPreviewPanel::OnDismissClicked()
{
	const TSharedRef<FStashEditorPreviewService> Service = FStashEditorPreviewService::Get();
	if (Service->GetSession().IsBrowserSurfaceOpen())
	{
		Service->HandleBrowserCloseButton();
	}
	else
	{
		Service->HandleUserDismiss();
	}
	return FReply::Handled();
}

FReply SStashPreviewPanel::OnAndroidBackClicked()
{
	FStashEditorPreviewService::Get()->HandleAndroidBack();
	return FReply::Handled();
}

FReply SStashPreviewPanel::OnToggleKeyboardClicked()
{
	const FStashPreviewSession& Session = FStashEditorPreviewService::Get()->GetSession();
	FStashEditorPreviewService::Get()->SetKeyboardVisible(!Session.bKeyboardVisible, TEXT("text"));
	return FReply::Handled();
}

FReply SStashPreviewPanel::OnSimulateSuccessClicked()
{
	FStashEditorPreviewService::Get()->HandlePaymentSuccess(SimulatedOrder);
	return FReply::Handled();
}

FReply SStashPreviewPanel::OnSimulateFailureClicked()
{
	FStashEditorPreviewService::Get()->HandlePaymentFailure();
	return FReply::Handled();
}

FReply SStashPreviewPanel::OnToggleLockClicked()
{
	const TSharedRef<FStashEditorPreviewService> Service = FStashEditorPreviewService::Get();
	Service->SetLocked(!Service->GetSession().bLocked);
	return FReply::Handled();
}

FReply SStashPreviewPanel::OnSimulateNetworkErrorClicked()
{
	FStashEditorPreviewService::Get()->SimulateNetworkError();
	return FReply::Handled();
}

FReply SStashPreviewPanel::OnSimulateScanClicked()
{
	FStashEditorPreviewService::Get()->SimulateQrCodeScan(SimulatedQrPayload);
	return FReply::Handled();
}

FReply SStashPreviewPanel::OnSimulateCameraDeniedClicked()
{
	FStashEditorPreviewService::Get()->SimulateCameraPermissionDenied();
	return FReply::Handled();
}

void SStashPreviewPanel::OnDevicePresetChanged(TSharedPtr<FString> NewSelection, ESelectInfo::Type SelectInfo)
{
	if (!NewSelection.IsValid())
	{
		return;
	}
	const int32 Index = DevicePresetOptions.IndexOfByKey(NewSelection);
	const TArray<EStashPreviewDevicePreset> PresetOrder = BuildPresetOrder();
	if (!PresetOrder.IsValidIndex(Index))
	{
		return;
	}
	SelectedDevicePreset = NewSelection;
	DevicePreset = PresetOrder[Index];
	bCardExpanded = false;
	CardDragContentHeight = 0.f;
	RebuildDeviceChromeBrushes();
	LastSyncedActivePlatform = GetSelectedDeviceSpec().Platform;
	FStashEditorPreviewService::Get()->SetActivePlatform(LastSyncedActivePlatform);
	// New device, new mobile user-agent: reload so the checkout re-fetches with the new platform identity.
	PushDeviceEmulation(true);
	RebuildPreviewChrome();
}

// --- Web views and page calls -------------------------------------------------------------------------

TSharedPtr<SWebBrowser> SStashPreviewPanel::CreateWebBrowser(const FString& Url, bool bCard)
{
#if STASH_HAS_WEBBROWSER
	EnsureStashPreviewSchemeHandlerRegistered();
	if (!FModuleManager::Get().IsModuleLoaded(TEXT("WebBrowser")))
	{
		FModuleManager::Get().LoadModule(TEXT("WebBrowser"));
	}
	// Make sure the emulated UA is live before the window's first request goes out.
	PushDeviceEmulation(false);

	// Build the window inside a request context whose resource-load hook injects the mobile user-agent,
	// so the page renders its per-platform experience.
	TSharedPtr<IWebBrowserWindow> BrowserWindow;
	if (IWebBrowserSingleton* Singleton = IWebBrowserModule::Get().GetSingleton())
	{
		FCreateBrowserWindowSettings WindowSettings;
		WindowSettings.InitialURL = Url;
		WindowSettings.bUseTransparency = false;
		WindowSettings.BackgroundColor = FColor(255, 255, 255, 255);
		FBrowserContextSettings ContextSettings(TEXT("StashPreviewMobileEmu"));
		ContextSettings.OnBeforeContextResourceLoad =
			FOnBeforeContextResourceLoadDelegate::CreateStatic(&StashPreviewInjectMobileHeaders);
		WindowSettings.Context = ContextSettings;
		BrowserWindow = Singleton->CreateBrowserWindow(WindowSettings);
	}

	// If the window could not be created, SWebBrowser falls back to its own (global-context) window.
	if (bCard)
	{
		CardBrowserWindow = BrowserWindow;
		return SNew(SWebBrowser, BrowserWindow)
			.InitialURL(Url)
			.ShowControls(false)
			.ShowAddressBar(false)
			.SupportsTransparency(false)
			.UseSmoothResizing(true)
			.ViewportSize_Lambda([this]() { return GetCardWebViewportSize(); })
			.OnBeforeNavigation(this, &SStashPreviewPanel::HandleCardBeforeNavigation)
			.OnUrlChanged(this, &SStashPreviewPanel::HandleCardUrlChanged)
			.OnLoadCompleted(this, &SStashPreviewPanel::HandleCardLoadCompleted)
			.OnLoadError(this, &SStashPreviewPanel::HandleCardLoadError)
			.OnLoadUrl(this, &SStashPreviewPanel::HandleCardLoadUrl)
			.OnConsoleMessage(this, &SStashPreviewPanel::HandleCardConsoleMessage);
	}
	return SNew(SWebBrowser, BrowserWindow)
		.InitialURL(Url)
		.ShowControls(false)
		.ShowAddressBar(false)
		.SupportsTransparency(false)
		.UseSmoothResizing(true)
		.ViewportSize_Lambda([this]() { return GetBrowserWebViewportSize(); })
		.OnLoadCompleted(this, &SStashPreviewPanel::HandleBrowserLoadCompleted)
		.OnConsoleMessage(this, &SStashPreviewPanel::HandleBrowserConsoleMessage);
#else
	return nullptr;
#endif
}

void SStashPreviewPanel::EnsureCardBrowser(const FString& Url)
{
#if STASH_HAS_WEBBROWSER
	if (!CardWebBrowser.IsValid())
	{
		CardWebBrowser = CreateWebBrowser(Url, true);
		LastCardUrl = Url;
		// The initial URL starts loading; arm the load timeout for it.
		NetworkTimeoutRemaining = LoadTimeoutSeconds;
		FStashEditorPreviewService::Get()->NotifyLoadStarted();
		if (CardWebContentBox.IsValid() && CardWebBrowser.IsValid())
		{
			CardWebContentBox->SetContent(CardWebBrowser.ToSharedRef());
		}
	}
	else if (LastCardUrl != Url)
	{
		StartCardLoad(Url);
	}
#endif
}

void SStashPreviewPanel::EnsureBrowserSurface(const FString& Url)
{
#if STASH_HAS_WEBBROWSER
	if (!BrowserWebBrowser.IsValid())
	{
		BrowserWebBrowser = CreateWebBrowser(Url, false);
		LastBrowserUrl = Url;
		if (BrowserWebContentBox.IsValid() && BrowserWebBrowser.IsValid())
		{
			BrowserWebContentBox->SetContent(BrowserWebBrowser.ToSharedRef());
		}
	}
	else if (LastBrowserUrl != Url)
	{
		LastBrowserUrl = Url;
		BrowserWebBrowser->LoadURL(Url);
	}
#endif
}

void SStashPreviewPanel::StartCardLoad(const FString& Url)
{
#if STASH_HAS_WEBBROWSER
	if (!CardWebBrowser.IsValid())
	{
		return;
	}
	LastCardUrl = Url;
	NetworkTimeoutRemaining = LoadTimeoutSeconds;
	FStashEditorPreviewService::Get()->NotifyLoadStarted();
	CardWebBrowser->LoadURL(Url);
#endif
}

void SStashPreviewPanel::PushDeviceEmulation(bool bReload)
{
	const FStashPreviewDeviceSpec& Spec = GetSelectedDeviceSpec();
	const FString PlatformHint = Spec.Platform == EStashPreviewPlatform::Android ? TEXT("Android") : TEXT("iOS");
	FStashEditorPreviewService::Get()->SetPreviewDeviceEmulation(Spec.UserAgent, !Spec.bTablet, PlatformHint);
	// Remember what this panel pushed so the per-Tick UA sync compares against its own state, not the global.
	LastPushedUserAgent = Spec.UserAgent;
#if STASH_HAS_WEBBROWSER
	if (bReload)
	{
		const FStashPreviewSession& Session = FStashEditorPreviewService::Get()->GetSession();
		if (Session.IsCardOpen() && CardWebBrowser.IsValid())
		{
			StartCardLoad(Session.CurrentUrl);
		}
		if (Session.IsBrowserSurfaceOpen() && BrowserWebBrowser.IsValid())
		{
			BrowserWebBrowser->Reload();
		}
	}
#endif
}

void SStashPreviewPanel::HandlePreviewSchemeNavigation(const FString& Url, bool bRestoreAfterBlank)
{
	if (!Url.StartsWith(StashPreviewJsBridge::SchemePrefix))
	{
		return;
	}
	FStashEditorPreviewService::Get()->DispatchPreviewCallbackUrl(Url);

#if STASH_HAS_WEBBROWSER
	// Only the OnLoadUrl scheme-handler path blanks the webview (it answers the request with an empty
	// document), so it alone needs the checkout page restored. Console-message and blocked-navigation
	// calls leave the page intact; reloading them would wipe in-page state.
	if (bRestoreAfterBlank && CardWebBrowser.IsValid())
	{
		CardWebBrowser->StopLoad();
		if (FStashEditorPreviewService::Get()->GetSession().IsCardOpen() && !LastCardUrl.IsEmpty())
		{
			StartCardLoad(LastCardUrl);
		}
		else if (CardWebBrowser->CanGoBack())
		{
			CardWebBrowser->GoBack();
		}
	}
#endif
}

bool SStashPreviewPanel::HandleCardBeforeNavigation(const FString& Url, const FWebNavigationRequest& Request)
{
	if (Url.StartsWith(StashPreviewJsBridge::SchemePrefix))
	{
		HandlePreviewSchemeNavigation(Url);
		return true;
	}
	if (IsWebSchemeUrl(Url) || !Request.bIsMainFrame)
	{
		return false;
	}
	// Deep links with a stash-pay result act like the matching window.stash_sdk call.
	const FString ResultPath = DeepLinkResultPath(Url);
	if (!ResultPath.IsEmpty())
	{
		FStashEditorPreviewService::Get()->DispatchPreviewCallbackUrl(StashPreviewCallbackUrl::BuildPreviewCallbackUrl(ResultPath));
	}
	else
	{
		// On device the OS opens other schemes and the card stays open; the editor does not hand them to the OS.
		UE_LOG(LogStashEditor, Log, TEXT("[StashPreview] Deep link not opened in the editor preview: %s"), *Url);
	}
	return true;
}

bool SStashPreviewPanel::HandleCardLoadUrl(const FString& Method, const FString& Url, FString& OutResponse)
{
	if (!Url.StartsWith(StashPreviewJsBridge::SchemePrefix))
	{
		return false;
	}
	// This path answers the request with a blank document below, so ask for the checkout page to be restored.
	HandlePreviewSchemeNavigation(Url, /*bRestoreAfterBlank*/ true);
	OutResponse = TEXT("<!DOCTYPE html><html><body></body></html>");
	return true;
}

void SStashPreviewPanel::HandleCardConsoleMessage(const FString& Message, const FString& Source, int32 Line, EWebBrowserConsoleLogSeverity Severity)
{
	if (!Message.StartsWith(ConsolePrefix))
	{
		return;
	}
	const FString Payload = Message.Mid(ConsolePrefixLen);
	FString Path;
	FString Query;
	if (!Payload.Split(TEXT("?"), &Path, &Query))
	{
		Path = Payload;
	}
	if (!Path.IsEmpty())
	{
		HandlePreviewSchemeNavigation(StashPreviewCallbackUrl::BuildPreviewCallbackUrl(Path, Query));
	}
}

void SStashPreviewPanel::HandleBrowserConsoleMessage(const FString& Message, const FString& Source, int32 Line, EWebBrowserConsoleLogSeverity Severity)
{
	if (!Message.StartsWith(ConsolePrefix))
	{
		return;
	}
	// The browser has no window.stash_sdk; it reports only keyboard focus.
	const FString Payload = Message.Mid(ConsolePrefixLen);
	FString Path;
	FString Query;
	if (!Payload.Split(TEXT("?"), &Path, &Query))
	{
		Path = Payload;
	}
	if (StashPreviewCallbackUrl::IsPassiveCallbackPath(Path))
	{
		FStashEditorPreviewService::Get()->DispatchPreviewCallbackUrl(StashPreviewCallbackUrl::BuildPreviewCallbackUrl(Path, Query));
	}
}

void SStashPreviewPanel::HandleCardUrlChanged(const FText& InText)
{
	HandlePreviewSchemeNavigation(InText.ToString());
}

void SStashPreviewPanel::HandleCardLoadCompleted()
{
#if STASH_HAS_WEBBROWSER
	NetworkTimeoutRemaining = -1.f;
	if (CardWebBrowser.IsValid())
	{
		InjectPageScripts(*CardWebBrowser, true);
		PushTelemetryState();
	}
	FStashEditorPreviewService::Get()->NotifyLoadCompleted();
#endif
}

void SStashPreviewPanel::HandleCardLoadError()
{
#if STASH_HAS_WEBBROWSER
	// A load replaced by Reload or a device change reports ERR_ABORTED; only real failures end checkout.
	// Without the window (SWebBrowser created its own) the error code is unknown and the timeout applies.
	if (!CardBrowserWindow.IsValid() || CardBrowserWindow->GetLoadError() == CefErrorAborted)
	{
		return;
	}
	const FStashPreviewSession& Session = FStashEditorPreviewService::Get()->GetSession();
	if (!Session.IsCardOpen() || Session.bPageLoadedFired)
	{
		return;
	}
	UE_LOG(LogStashEditor, Log, TEXT("[StashPreview] Checkout failed to load (error %d)"), CardBrowserWindow->GetLoadError());
	// Closing the card destroys this web view, so leave its callback first.
	const uint32 Serial = Session.Serial;
	AsyncTask(ENamedThreads::GameThread, [Serial]()
	{
		const TSharedRef<FStashEditorPreviewService> Service = FStashEditorPreviewService::Get();
		if (Service->GetSession().Serial == Serial && !Service->GetSession().bPageLoadedFired)
		{
			Service->NotifyLoadFailed();
		}
	});
#endif
}

void SStashPreviewPanel::HandleBrowserLoadCompleted()
{
#if STASH_HAS_WEBBROWSER
	if (BrowserWebBrowser.IsValid())
	{
		InjectPageScripts(*BrowserWebBrowser, false);
	}
#endif
}

void SStashPreviewPanel::InjectPageScripts(SWebBrowser& Browser, bool bWithStashSdk)
{
#if STASH_HAS_WEBBROWSER
	// navigator.* reflects CEF's desktop UA regardless of request headers, so also spoof it in JS for
	// client-side platform checks. Runs after load, so it complements the header UA on a best-effort basis.
	const FStashPreviewDeviceSpec& Spec = GetSelectedDeviceSpec();
	Browser.ExecuteJavascript(StashPreviewJsBridge::GetNavigatorSpoofScript(
		Spec.UserAgent,
		!Spec.bTablet,
		Spec.Platform == EStashPreviewPlatform::Android));
	Browser.ExecuteJavascript(StashPreviewJsBridge::GetPageHelperScript());
	if (bWithStashSdk)
	{
		Browser.ExecuteJavascript(StashPreviewJsBridge::GetStashSdkScript());
	}
#endif
}

void SStashPreviewPanel::PushTelemetryState()
{
#if STASH_HAS_WEBBROWSER
	const FStashPreviewSession& Session = FStashEditorPreviewService::Get()->GetSession();
	if (!CardWebBrowser.IsValid() || !Session.IsCardOpen())
	{
		return;
	}
	const FStashPreviewDeviceSpec& Spec = GetSelectedDeviceSpec();
	const bool bAndroid = Spec.Platform == EStashPreviewPlatform::Android;
	const FStashPreviewCardGeometry Geometry = ComputeSheetGeometry();
	const FVector2D DeviceSize = GetSelectedDeviceSize();
	const FMargin Insets = GetEffectiveInsets();
	const bool bExpanded = Geometry.ContentHeight > Geometry.RestingContentHeight + 0.5f;
	const FString State = FString::Printf(
		TEXT("{\"platform\":\"%s\",\"manufacturer\":%s,\"model\":%s,\"sdkVersion\":%s,\"webViewEngine\":\"%s\",")
		TEXT("\"state\":\"%s\",\"keyboardVisible\":%s,\"windowWidth\":%.0f,\"windowHeight\":%.0f,\"cardWidth\":%.0f,\"cardHeight\":%.0f,")
		TEXT("\"insetTop\":%.0f,\"insetRight\":%.0f,\"insetBottom\":%.0f,\"insetLeft\":%.0f,")
		TEXT("\"orientationPreference\":\"%s\",\"portraitApplied\":%s,\"multiWindow\":%s}"),
		bAndroid ? TEXT("android") : TEXT("ios"),
		bAndroid ? TEXT("null") : TEXT("\"Apple\""),
		*JsonString(Spec.DisplayName),
		*StashSdkVersionJson(),
		bAndroid ? TEXT("chromium") : TEXT("webkit"),
		bExpanded ? TEXT("expanded") : TEXT("resting"),
		Session.bKeyboardVisible ? TEXT("true") : TEXT("false"),
		DeviceSize.X, DeviceSize.Y, Geometry.Size.X, Geometry.Size.Y,
		Insets.Top, Insets.Right, Insets.Bottom, Insets.Left,
		Session.WantsPortraitCard() ? TEXT("portrait") : TEXT("followHost"),
		IsPortraitCardApplied() ? TEXT("true") : TEXT("false"),
		bAndroid ? TEXT("false") : TEXT("null"));
	CardWebBrowser->ExecuteJavascript(FString::Printf(TEXT("window.__stashUnrealPreviewTelemetry=%s;"), *State));
#endif
}

void SStashPreviewPanel::UpdateBackdropBrush()
{
	const FStashPreviewSession& Session = FStashEditorPreviewService::Get()->GetSession();
	BackdropBrush.Reset();
	// The checkout backdrop is an Android-only mechanism (hides the portrait rotation).
	if (Session.BackdropBytes.Num() > 0 && Session.ActivePlatform == EStashPreviewPlatform::Android)
	{
		IImageWrapperModule& ImageWrapperModule = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const EImageFormat Format = ImageWrapperModule.DetectImageFormat(Session.BackdropBytes.GetData(), Session.BackdropBytes.Num());
		if (Format != EImageFormat::Invalid)
		{
			const TSharedPtr<IImageWrapper> Wrapper = ImageWrapperModule.CreateImageWrapper(Format);
			if (Wrapper.IsValid() && Wrapper->SetCompressed(Session.BackdropBytes.GetData(), Session.BackdropBytes.Num()))
			{
				TArray<uint8> RawData;
				if (Wrapper->GetRaw(ERGBFormat::BGRA, 8, RawData))
				{
					BackdropBrush = FSlateDynamicImageBrush::CreateWithImageData(
						TEXT("StashPreviewBackdrop"),
						FVector2D(static_cast<float>(Wrapper->GetWidth()), static_cast<float>(Wrapper->GetHeight())),
						RawData);
				}
			}
		}
	}
	if (BackdropImage.IsValid())
	{
		BackdropImage->SetImage(BackdropBrush.Get());
		BackdropImage->Invalidate(EInvalidateWidget::LayoutAndVolatility);
	}
}

// --- Device chrome (bezel, notch, status bar, home indicator) ----------------------------------------

void SStashPreviewPanel::RebuildDeviceChromeBrushes()
{
	// Keep the cache current: this runs from Construct and on preset change, before the spec is read below.
	RefreshCachedDeviceSpec();
	const FStashPreviewDeviceSpec& Spec = GetSelectedDeviceSpec();
	const FLinearColor BezelColor(0.015f, 0.015f, 0.02f, 1.f);
	const float BezelRadius = FMath::Max(Spec.DeviceCornerRadius, 6.f) + DeviceBezelThickness * 0.5f;
	BezelBrush = MakeShared<FSlateRoundedBoxBrush>(BezelColor, BezelRadius);

	const FLinearColor CutoutColor(0.f, 0.f, 0.f, 1.f);
	if (Spec.NotchType == EStashPreviewNotchType::None)
	{
		NotchBrush.Reset();
		NotchBrushLandscape.Reset();
	}
	else
	{
		// Corner radii per notch type come from the shared metrics table (notch is square on the bezel-flush
		// edge, rounded on the free edge; island/punch-hole are uniform pills).
		const FStashPreviewNotchMetrics Metrics = GetNotchMetrics(Spec.NotchType);
		NotchBrush = MakeShared<FSlateRoundedBoxBrush>(CutoutColor, Metrics.PortraitBrushCorners);
		NotchBrushLandscape = MakeShared<FSlateRoundedBoxBrush>(CutoutColor, Metrics.LandscapeBrushCorners);
	}

	// White brush; the overlay tints it to contrast with the content beneath.
	HomeIndicatorBrush = MakeShared<FSlateRoundedBoxBrush>(FLinearColor::White, 2.5f);
	KeepAliveBrush = MakeShared<FSlateRoundedBoxBrush>(FLinearColor(0.09f, 0.09f, 0.11f, 0.97f), 10.f);
	KeepAliveIconBrush = MakeShared<FSlateRoundedBoxBrush>(FLinearColor(0.95f, 0.35f, 0.25f, 1.f), 7.f);
	BottomSheetBrush = MakeShared<FSlateRoundedBoxBrush>(SheetShellColor, FVector4(SheetCornerRadius, SheetCornerRadius, 0.f, 0.f));
	FloatingSheetBrush = MakeShared<FSlateRoundedBoxBrush>(SheetShellColor, SheetCornerRadius);
	ScannerFrameBrush = MakeShared<FSlateRoundedBoxBrush>(FLinearColor::Transparent, 16.f, FLinearColor(1.f, 1.f, 1.f, 0.9f), 3.f);
	CalloutBrush = MakeShared<FSlateRoundedBoxBrush>(FLinearColor(1.f, 1.f, 1.f, 0.08f), 12.f);
}

void SStashPreviewPanel::RebuildPreviewChrome()
{
	if (!PreviewOverlay.IsValid())
	{
		return;
	}
	UpdateBackdropBrush();
	LastSyncedCardViewport = FVector2D::ZeroVector;
	LastSyncedBrowserViewport = FVector2D::ZeroVector;
	PreviewOverlay->Invalidate(EInvalidateWidget::LayoutAndVolatility);
}

TSharedRef<SWidget> SStashPreviewPanel::BuildDeviceChromeOverlays()
{
	const FSlateFontInfo StatusFont = FCoreStyle::GetDefaultFontStyle("Bold", 9);
	const FSlateFontInfo KeepAliveTitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 9);
	const FSlateFontInfo KeepAliveTextFont = FCoreStyle::GetDefaultFontStyle("Regular", 8);

	const auto ChromeVisible = [this]() -> EVisibility
	{
		return IsDeviceChromeEnabled() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
	};

	return SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)

		// Simulated soft keyboard (behavior aid — shown regardless of the chrome toggle).
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Bottom)
		[
			SNew(SBox)
			.HeightOverride_Lambda([this]() { return GetKeyboardHeight(); })
			.Visibility_Lambda([this]()
			{
				const FStashPreviewSession& S = FStashEditorPreviewService::Get()->GetSession();
				return S.bIsOpen && S.bKeyboardVisible ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			[
				SNew(SStashPreviewKeyboard)
				.Platform_Lambda([this]() { return GetSelectedDeviceSpec().Platform; })
				.InputType_Lambda([this]()
				{
					return FStashEditorPreviewService::Get()->GetSession().KeyboardInputType;
				})
			]
		]

		// Status bar (transparent — content shows through; glyphs adapt to luminance beneath).
		// Split into left ear (clock) / center cutout gap / right ear (indicators), like iOS.
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Top)
		[
			SNew(SBox)
			.HeightOverride_Lambda([this]() { return FMath::Max(GetEffectiveInsets().Top, 0.f); })
			.Padding(FMargin(18.f, 0.f))
			.Visibility_Lambda([this, ChromeVisible]()
			{
				return GetEffectiveInsets().Top >= 16.f ? ChromeVisible() : EVisibility::Collapsed;
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.VAlign(VAlign_Center)
				.HAlign(HAlign_Left)
				[
					SNew(STextBlock)
					.Text(NSLOCTEXT("StashEditor", "StatusBarTime", "9:41"))
					.Font(StatusFont)
					.ColorAndOpacity_Lambda([this]() { return FSlateColor(GetStatusGlyphColor()); })
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox)
					.WidthOverride_Lambda([this]() { return GetStatusCutoutWidth(); })
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.VAlign(VAlign_Center)
				.HAlign(HAlign_Right)
				[
					SNew(SStashPreviewStatusIcons)
					.GlyphColor_Lambda([this]() { return GetStatusGlyphColor(); })
					.bShowCellular_Lambda([this]() { return ShouldShowCellular(); })
				]
			]
		]

		// Portrait cutout: notch flush to the top bezel; island/punch-hole inset slightly.
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		[
			SNew(SBox)
			.WidthOverride_Lambda([this]() -> FOptionalSize
			{
				return ResolveNotchDims(GetSelectedDeviceSpec().NotchType, GetSelectedDeviceSize(), false).Width;
			})
			.HeightOverride_Lambda([this]() -> FOptionalSize
			{
				return ResolveNotchDims(GetSelectedDeviceSpec().NotchType, GetSelectedDeviceSize(), false).Height;
			})
			.Padding(0.f)
			.Visibility_Lambda([this, ChromeVisible]()
			{
				if (GetEffectiveLandscape() || GetSelectedDeviceSpec().NotchType == EStashPreviewNotchType::None)
				{
					return EVisibility::Collapsed;
				}
				return ChromeVisible();
			})
			[
				SNew(SBox)
				.Padding_Lambda([this]()
				{
					return ResolveNotchDims(GetSelectedDeviceSpec().NotchType, GetSelectedDeviceSize(), false).Padding;
				})
				[
					SNew(SImage)
					.Image_Lambda([this]() { return NotchBrush.Get(); })
				]
			]
		]

		// Landscape cutout: camera moves to the leading (left) edge when rotated.
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride_Lambda([this]() -> FOptionalSize
			{
				return ResolveNotchDims(GetSelectedDeviceSpec().NotchType, GetSelectedDeviceSize(), true).Width;
			})
			.HeightOverride_Lambda([this]() -> FOptionalSize
			{
				return ResolveNotchDims(GetSelectedDeviceSpec().NotchType, GetSelectedDeviceSize(), true).Height;
			})
			.Padding_Lambda([this]()
			{
				return ResolveNotchDims(GetSelectedDeviceSpec().NotchType, GetSelectedDeviceSize(), true).Padding;
			})
			.Visibility_Lambda([this, ChromeVisible]()
			{
				if (!GetEffectiveLandscape() || GetSelectedDeviceSpec().NotchType == EStashPreviewNotchType::None)
				{
					return EVisibility::Collapsed;
				}
				return ChromeVisible();
			})
			[
				SNew(SImage)
				.Image_Lambda([this]() { return NotchBrushLandscape.Get(); })
			]
		]

		// Home indicator (iOS) / gesture bar pill (Android) — tinted to contrast with content.
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.f, 0.f, 0.f, 8.f))
		[
			SNew(SBox)
			.WidthOverride_Lambda([this]() { return IsAndroidPreset() ? 108.f : 134.f; })
			.HeightOverride_Lambda([this]() { return IsAndroidPreset() ? 4.f : 5.f; })
			.Padding(0.f)
			.Visibility_Lambda([this, ChromeVisible]()
			{
				return GetEffectiveInsets().Bottom > 0.f ? ChromeVisible() : EVisibility::Collapsed;
			})
			[
				SNew(SImage)
				.Image_Lambda([this]() { return HomeIndicatorBrush.Get(); })
				.ColorAndOpacity_Lambda([this]() -> FSlateColor
				{
					// Dark pill over the light browser page, light pill over the dark sheet or game.
					return IsStatusContentLight()
						? FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.55f))
						: FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.85f));
				})
			]
		]

		// Safe-area guides (debug toggle): thin lines at the inset boundaries.
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Top)
		.Padding(TAttribute<FMargin>::CreateLambda([this]() { return FMargin(0.f, GetEffectiveInsets().Top, 0.f, 0.f); }))
		[
			SNew(SBox).HeightOverride(1.f)
			.Visibility_Lambda([this]()
			{
				const UStashEditorSettings* Settings = GetDefault<UStashEditorSettings>();
				return Settings && Settings->bShowSafeAreaGuides && GetEffectiveInsets().Top > 0.f
					? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			[
				SNew(SImage).Image(FAppStyle::GetBrush("WhiteBrush")).ColorAndOpacity(FLinearColor(0.2f, 0.8f, 1.f, 0.5f))
			]
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Bottom)
		.Padding(TAttribute<FMargin>::CreateLambda([this]() { return FMargin(0.f, 0.f, 0.f, GetEffectiveInsets().Bottom); }))
		[
			SNew(SBox).HeightOverride(1.f)
			.Visibility_Lambda([this]()
			{
				const UStashEditorSettings* Settings = GetDefault<UStashEditorSettings>();
				return Settings && Settings->bShowSafeAreaGuides && GetEffectiveInsets().Bottom > 0.f
					? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			[
				SNew(SImage).Image(FAppStyle::GetBrush("WhiteBrush")).ColorAndOpacity(FLinearColor(0.2f, 0.8f, 1.f, 0.5f))
			]
		]

		// Keep-alive foreground-service notification mock (Android, while a browser is open).
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Top)
		.Padding(TAttribute<FMargin>::CreateLambda([this]()
		{
			return FMargin(10.f, GetEffectiveInsets().Top + 8.f, 10.f, 0.f);
		}))
		[
			SNew(SBorder)
			.BorderImage_Lambda([this]() { return KeepAliveBrush.Get(); })
			.Padding(FMargin(10.f, 8.f))
			.Visibility_Lambda([this]()
			{
				const FStashPreviewSession& S = FStashEditorPreviewService::Get()->GetSession();
				const bool bShow = S.IsBrowserSurfaceOpen()
					&& S.ActivePlatform == EStashPreviewPlatform::Android
					&& S.bKeepAliveEnabled;
				return bShow ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(SBox)
					.WidthOverride(14.f)
					.HeightOverride(14.f)
					[
						SNew(SImage)
						.Image_Lambda([this]() { return KeepAliveIconBrush.Get(); })
					]
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Font(KeepAliveTitleFont)
						.ColorAndOpacity(FLinearColor::White)
						.Text_Lambda([]()
						{
							const FStashPreviewSession& S = FStashEditorPreviewService::Get()->GetSession();
							return FText::FromString(S.KeepAliveConfig.NotificationTitle.IsEmpty()
								? TEXT("Stash Pay") : *S.KeepAliveConfig.NotificationTitle);
						})
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Font(KeepAliveTextFont)
						.ColorAndOpacity(FLinearColor(0.75f, 0.75f, 0.78f, 1.f))
						.Text_Lambda([]()
						{
							const FStashPreviewSession& S = FStashEditorPreviewService::Get()->GetSession();
							return FText::FromString(S.KeepAliveConfig.NotificationText.IsEmpty()
								? TEXT("Completing your purchase…") : *S.KeepAliveConfig.NotificationText);
						})
					]
				]
			]
		]

		// White rotation flash (Android portrait card without a backdrop).
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor::White)
			.Visibility_Lambda([this]()
			{
				return BackdropFlashRemaining > 0.f ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
		]

		// Topmost: round the device screen corners over the (rectangular) webview and keyboard.
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		[
			SNew(SStashPreviewCornerMask)
			.Radius_Lambda([this]() { return IsDeviceChromeEnabled() ? GetSelectedDeviceSpec().DeviceCornerRadius : 0.f; })
			.MaskColor(FLinearColor(0.015f, 0.015f, 0.02f, 1.f))
		];
}

// --- Widget builders (preview area & controls panel) -------------------------------------------------

TSharedRef<SWidget> SStashPreviewPanel::BuildDevicePreviewArea()
{
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
		.Padding(12.f)
		[
			SNew(SBox)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(NSLOCTEXT("StashEditor", "PreviewIdle", "Call Open Card, Open Browser, or Open Scanner during PIE to preview them here."))
					.AutoWrapText(true)
					.Visibility_Lambda([]()
					{
						return FStashEditorPreviewService::Get()->GetSession().bIsOpen
							? EVisibility::Collapsed : EVisibility::Visible;
					})
				]
				+ SOverlay::Slot()
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(SBox)
					.WidthOverride_Lambda([this]() { return GetDeviceFrameSize().X; })
					.HeightOverride_Lambda([this]() { return GetDeviceFrameSize().Y; })
					.Visibility_Lambda([]()
					{
						return FStashEditorPreviewService::Get()->GetSession().bIsOpen
							? EVisibility::Visible : EVisibility::Collapsed;
					})
					[
						SNew(SBorder)
						.BorderImage_Lambda([this]() -> const FSlateBrush*
						{
							return IsDeviceChromeEnabled() && BezelBrush.IsValid()
								? BezelBrush.Get()
								: FAppStyle::GetBrush("ToolPanel.GroupBorder");
						})
						.Padding_Lambda([this]()
						{
							return FMargin(IsDeviceChromeEnabled() ? DeviceBezelThickness : 0.f);
						})
						[
							SNew(SBorder)
							.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
							.Padding(0.f)
							.Clipping(EWidgetClipping::ClipToBounds)
							[
								SAssignNew(PreviewOverlay, SOverlay)
								// The game: the Android backdrop when one is set, else a dark stand-in.
								+ SOverlay::Slot()
								[
									SAssignNew(BackdropImage, SImage)
									.Visibility_Lambda([this]()
									{
										return BackdropBrush.IsValid() ? EVisibility::Visible : EVisibility::Collapsed;
									})
								]
								+ SOverlay::Slot()
								[
									SNew(SBorder)
									.BorderBackgroundColor(FLinearColor(0.05f, 0.05f, 0.06f, 1.f))
									.Visibility_Lambda([this]()
									{
										return BackdropBrush.IsValid() ? EVisibility::Collapsed : EVisibility::Visible;
									})
								]
								// Dim behind the card or scanner; a tap outside dismisses when the player may.
								+ SOverlay::Slot()
								[
									SNew(SButton)
									.ButtonStyle(FAppStyle::Get(), "NoBorder")
									.ContentPadding(FMargin(0.f))
									.Visibility_Lambda([this]()
									{
										return IsSheetPresentation() ? EVisibility::Visible : EVisibility::Collapsed;
									})
									.OnClicked(this, &SStashPreviewPanel::OnDimOverlayClicked)
									[
										SNew(SBorder)
										.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.45f))
									]
								]
								+ SOverlay::Slot()
								.HAlign(HAlign_Fill)
								.VAlign(VAlign_Fill)
								.Padding(TAttribute<FMargin>::CreateLambda([this]() { return ComputeSheetPadding(); }))
								[
									SNew(SBox)
									.WidthOverride_Lambda([this]() -> FOptionalSize { return static_cast<float>(ComputeSheetGeometry().Size.X); })
									.HeightOverride_Lambda([this]() -> FOptionalSize { return static_cast<float>(ComputeSheetGeometry().Size.Y); })
									.Clipping(EWidgetClipping::ClipToBounds)
									.Visibility_Lambda([this]()
									{
										return IsSheetPresentation() ? EVisibility::Visible : EVisibility::Collapsed;
									})
									[
										BuildSheet()
									]
								]
								+ SOverlay::Slot()
								[
									BuildBrowserSurface()
								]
								+ SOverlay::Slot()
								[
									BuildDeviceChromeOverlays()
								]
							]
						]
					]
				]
			]
		];
}

TSharedRef<SWidget> SStashPreviewPanel::BuildSheet()
{
	return SAssignNew(DraggableSheet, SStashPreviewDraggableSheet)
		// Match the drag hit region to the visible handle strip; the web view below consumes mouse-downs.
		.DragHeaderHeight(DragHandleChromeHeight)
		.SheetHeight_Lambda([this]() { return static_cast<float>(ComputeSheetGeometry().Size.Y); })
		.BaseSheetHeight_Lambda([this]()
		{
			const FStashPreviewCardGeometry Geometry = ComputeSheetGeometry();
			return Geometry.SurfaceHeightFor(Geometry.RestingContentHeight, DragHandleChromeHeight);
		})
		.MaxExpandHeight_Lambda([this]()
		{
			const FStashPreviewCardGeometry Geometry = ComputeSheetGeometry();
			return Geometry.SurfaceHeightFor(Geometry.ExpandedContentHeight, DragHandleChromeHeight);
		})
		.bEnableDragDismiss_Lambda([this]() { return IsCardDragDismissEnabled(); })
		.bEnableExpandDrag_Lambda([this]() { return IsCardExpandDragEnabled(); })
		.OnDismissRequested(FSimpleDelegate::CreateSP(this, &SStashPreviewPanel::HandleDragDismiss))
		.OnSheetHeightDragChanged(FOnStashPreviewCardSheetHeightDrag::CreateSP(this, &SStashPreviewPanel::HandleCardSheetHeightDrag))
		.OnSheetDragEnded(FOnStashPreviewCardSheetDragEnded::CreateSP(this, &SStashPreviewPanel::HandleCardSheetDragEnded))
		[
			SNew(SBorder)
			.BorderImage_Lambda([this]() -> const FSlateBrush*
			{
				return ComputeSheetGeometry().bBottomAttached ? BottomSheetBrush.Get() : FloatingSheetBrush.Get();
			})
			.Padding(0.f)
			.Clipping(EWidgetClipping::ClipToBounds)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 8.f, 0.f, 6.f)
				.HAlign(HAlign_Center)
				[
					SNew(SBox)
					.WidthOverride(36.f)
					.HeightOverride(4.f)
					.Visibility_Lambda([]()
					{
						// lock() hides the handle; the strip keeps its height so the page does not resize.
						return FStashEditorPreviewService::Get()->GetSession().bLocked ? EVisibility::Hidden : EVisibility::Visible;
					})
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
						.BorderBackgroundColor(FLinearColor(0.75f, 0.75f, 0.78f, 0.9f))
					]
				]
				+ SVerticalBox::Slot()
				.FillHeight(1.f)
				.Padding(TAttribute<FMargin>::CreateLambda([this]()
				{
					// Home-indicator / gesture / keyboard zone: the sheet color shows beneath the web content.
					return FMargin(0.f, 0.f, 0.f, GetWebContentBottomInset());
				}))
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SAssignNew(CardWebContentBox, SBox)
						.Clipping(EWidgetClipping::ClipToBounds)
						.Visibility_Lambda([]()
						{
							return FStashEditorPreviewService::Get()->GetSession().IsCardOpen() ? EVisibility::Visible : EVisibility::Collapsed;
						})
					]
					+ SOverlay::Slot()
					[
						SNew(SBox)
						.Visibility_Lambda([]()
						{
							return FStashEditorPreviewService::Get()->GetSession().IsScannerOpen() ? EVisibility::Visible : EVisibility::Collapsed;
						})
						[
							BuildScannerContent()
						]
					]
				]
			]
		];
}

TSharedRef<SWidget> SStashPreviewPanel::BuildScannerContent()
{
	const auto ScannerConfig = []() -> const FStashScannerConfig&
	{
		return FStashEditorPreviewService::Get()->GetSession().ScannerConfig;
	};
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(16.f, 0.f, 8.f, 8.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
				.ColorAndOpacity(FLinearColor::White)
				.Text_Lambda([ScannerConfig]() { return ScannerText(ScannerConfig().HeaderText, TEXT("Scan QR code")); })
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SButton)
				.Text(NSLOCTEXT("StashEditor", "ScannerClose", "Close"))
				.ToolTipText(NSLOCTEXT("StashEditor", "ScannerCloseTip", "Closes the scanner and fires On Scanner Dismissed."))
				.OnClicked_Lambda([]()
				{
					FStashEditorPreviewService::Get()->HandleUserDismiss();
					return FReply::Handled();
				})
			]
		]
		+ SVerticalBox::Slot()
		.FillHeight(1.f)
		.Padding(16.f, 0.f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.02f, 0.02f, 0.025f, 1.f))
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SBox)
					.WidthOverride(180.f)
					.HeightOverride(180.f)
					[
						SNew(SImage)
						.Image_Lambda([this]() { return ScannerFrameBrush.Get(); })
					]
				]
				+ SOverlay::Slot()
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
					.Justification(ETextJustify::Center)
					.ColorAndOpacity_Lambda([]()
					{
						const FStashPreviewSession& S = FStashEditorPreviewService::Get()->GetSession();
						if (S.bScannerConnected)
						{
							return FSlateColor(FLinearColor(0.3f, 0.85f, 0.45f, 1.f));
						}
						return FSlateColor(S.bScannerInvalidCode
							? FLinearColor(1.f, 0.45f, 0.4f, 1.f)
							: FLinearColor(1.f, 1.f, 1.f, 0.85f));
					})
					.Text_Lambda([ScannerConfig]()
					{
						const FStashPreviewSession& S = FStashEditorPreviewService::Get()->GetSession();
						if (S.bScannerConnected)
						{
							return ScannerText(ScannerConfig().ConnectedText, TEXT("Connected"));
						}
						if (S.bScannerInvalidCode)
						{
							return ScannerText(ScannerConfig().InvalidCodeText, TEXT("Not valid linking code"));
						}
						if (S.bScannerCameraDenied)
						{
							return ScannerText(ScannerConfig().CameraUnavailableText, TEXT("Camera unavailable"));
						}
						return FText::GetEmpty();
					})
				]
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(16.f, 12.f, 16.f, 16.f)
		[
			SNew(SBorder)
			.BorderImage_Lambda([this]() { return CalloutBrush.Get(); })
			.Padding(12.f)
			.Visibility_Lambda([ScannerConfig]() { return ScannerConfig().bShowCallout ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
					.ColorAndOpacity(FLinearColor::White)
					.Text_Lambda([ScannerConfig]() { return ScannerText(ScannerConfig().CalloutTitle, TEXT("Scan the webshop code")); })
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 2.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.ColorAndOpacity(FLinearColor(0.75f, 0.75f, 0.78f, 1.f))
					.AutoWrapText(true)
					.Text_Lambda([ScannerConfig]() { return ScannerText(ScannerConfig().CalloutSubtitle, TEXT("Keep the QR code centered inside the frame.")); })
				]
			]
		];
}

TSharedRef<SWidget> SStashPreviewPanel::BuildBrowserSurface()
{
	// Stand-in for Safari View Controller or Chrome Custom Tabs: toolbar with a close button over the page.
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
		.BorderBackgroundColor(BrowserChromeColor)
		.Padding(0.f)
		.Visibility_Lambda([]()
		{
			return FStashEditorPreviewService::Get()->GetSession().IsBrowserSurfaceOpen() ? EVisibility::Visible : EVisibility::Collapsed;
		})
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBox)
				.HeightOverride_Lambda([this]() -> FOptionalSize { return GetEffectiveInsets().Top; })
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBox)
				.HeightOverride(BrowserToolbarHeight)
				.Padding(FMargin(8.f, 0.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(SButton)
						.ButtonStyle(FAppStyle::Get(), "SimpleButton")
						.OnClicked(this, &SStashPreviewPanel::OnBrowserCloseClicked)
						.ToolTipText_Lambda([]()
						{
							return FStashEditorPreviewService::Get()->GetSession().bOverlayBrowserOpen
								? NSLOCTEXT("StashEditor", "BrowserCloseOverlayTip", "Returns to the checkout card. No event fires.")
								: NSLOCTEXT("StashEditor", "BrowserCloseTip", "Closes the browser and fires On Browser Dismissed.");
						})
						[
							SNew(STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
							.ColorAndOpacity(FLinearColor(0.f, 0.48f, 1.f, 1.f))
							.Text_Lambda([this]()
							{
								return IsAndroidPreset()
									? NSLOCTEXT("StashEditor", "BrowserCloseAndroid", "Close")
									: NSLOCTEXT("StashEditor", "BrowserDone", "Done");
							})
						]
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.VAlign(VAlign_Center)
					.HAlign(HAlign_Center)
					.Padding(8.f, 0.f, 48.f, 0.f)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
						.ColorAndOpacity(FLinearColor(0.1f, 0.1f, 0.12f, 1.f))
						.Text_Lambda([]()
						{
							const FStashPreviewSession& S = FStashEditorPreviewService::Get()->GetSession();
							return FText::FromString(UrlHost(S.bOverlayBrowserOpen ? S.OverlayBrowserUrl : S.CurrentUrl));
						})
					]
				]
			]
			+ SVerticalBox::Slot()
			.FillHeight(1.f)
			.Padding(TAttribute<FMargin>::CreateLambda([this]()
			{
				// The keyboard shrinks the page from the bottom (adjustResize / visualViewport).
				const bool bKeyboard = FStashEditorPreviewService::Get()->GetSession().bKeyboardVisible;
				return FMargin(0.f, 0.f, 0.f, bKeyboard ? GetKeyboardHeight() : 0.f);
			}))
			[
				SAssignNew(BrowserWebContentBox, SBox)
				.Clipping(EWidgetClipping::ClipToBounds)
			]
		];
}

FText SStashPreviewPanel::DescribeActiveConfig() const
{
	const FStashPreviewSession& S = FStashEditorPreviewService::Get()->GetSession();
	const FMargin Insets = GetEffectiveInsets();
	FString Text = FString::Printf(TEXT("safe area: T=%.0f B=%.0f L=%.0f R=%.0f"), Insets.Top, Insets.Bottom, Insets.Left, Insets.Right);
	if (S.bIsOpen && S.PresentationMode == EStashPreviewPresentationMode::Browser)
	{
		Text += TEXT("\nBrowser: full screen");
		return FText::FromString(Text);
	}
	const FStashPreviewCardGeometry G = ComputeSheetGeometry();
	if (S.IsScannerOpen())
	{
		Text += FString::Printf(TEXT("\nScanner card: %.0f x %.0f"), G.Size.X, G.ContentHeight);
		return FText::FromString(Text);
	}
	const FStashCardConfig& C = S.CardConfig;
	const TCHAR* Orientation = C.OrientationPreference == EStashOrientationPreference::Portrait
		? (IsTabletDevice() ? TEXT("Portrait (ignored on tablets)") : TEXT("Portrait"))
		: TEXT("Follow host");
	Text += FString::Printf(
		TEXT("\nCard: %s, %s\ncontent: %.0f x %.0f (resting %.0f, expanded %.0f)\npreferred: %.0f x %.0f, maximum height: %s, edge margin: %.0f\nallowDismiss: %s, autoClose: %s\norientation: %s"),
		G.bBottomAttached ? TEXT("bottom") : TEXT("centered"),
		G.ContentHeight > G.RestingContentHeight + 0.5f ? TEXT("expanded") : TEXT("resting"),
		G.Size.X, G.ContentHeight, G.RestingContentHeight, G.ExpandedContentHeight,
		C.PreferredContentWidth, C.PreferredContentHeight,
		C.MaximumContentHeight > 0.f ? *FString::Printf(TEXT("%.0f"), C.MaximumContentHeight) : TEXT("none"),
		C.EdgeMargin,
		C.bAllowDismiss ? TEXT("yes") : TEXT("no"),
		C.bAutoClose ? TEXT("yes") : TEXT("no"),
		Orientation);
	if (S.bOverlayBrowserOpen)
	{
		Text += TEXT("\nBrowser open over the card (keepOpen)");
	}
	return FText::FromString(Text);
}

TSharedRef<SWidget> SStashPreviewPanel::BuildControlsPanel()
{
	const auto CardVisible = []()
	{
		return FStashEditorPreviewService::Get()->GetSession().IsCardOpen() ? EVisibility::Visible : EVisibility::Collapsed;
	};
	const auto ScannerVisible = []()
	{
		return FStashEditorPreviewService::Get()->GetSession().IsScannerOpen() ? EVisibility::Visible : EVisibility::Collapsed;
	};
	const auto OpenVisible = []()
	{
		return FStashEditorPreviewService::Get()->GetSession().bIsOpen ? EVisibility::Visible : EVisibility::Collapsed;
	};

	return SNew(SScrollBox)
		+ SScrollBox::Slot()
		.Padding(8.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(STextBlock)
				.Text(NSLOCTEXT("StashEditor", "PreviewHelp", "Test Stash checkout in the editor. Calls from the checkout page fire the same events as on device; the buttons below simulate them."))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text_Lambda([]()
				{
					const FStashPreviewSession& S = FStashEditorPreviewService::Get()->GetSession();
					FText Mode = NSLOCTEXT("StashEditor", "ModeNone", "none");
					if (S.IsCardOpen())
					{
						Mode = NSLOCTEXT("StashEditor", "ModeCard", "Card");
					}
					else if (S.IsScannerOpen())
					{
						Mode = NSLOCTEXT("StashEditor", "ModeScanner", "Scanner");
					}
					else if (S.bIsOpen)
					{
						Mode = NSLOCTEXT("StashEditor", "ModeBrowser", "Browser");
					}
					return FText::Format(NSLOCTEXT("StashEditor", "PreviewModeFmt", "Mode: {0}"), Mode);
				})
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 4.f)
			[
				SNew(STextBlock)
				.Text_Lambda([]()
				{
					const FStashPreviewSession& S = FStashEditorPreviewService::Get()->GetSession();
					return FText::Format(NSLOCTEXT("StashEditor", "PreviewUrlFmt", "URL: {0}"), FText::FromString(S.CurrentUrl.IsEmpty() ? TEXT("(none)") : S.CurrentUrl));
				})
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 8.f)
			[
				SNew(STextBlock)
				.Text(NSLOCTEXT("StashEditor", "DevicePresetLabel", "Preview device:"))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SComboBox<TSharedPtr<FString>>)
				.OptionsSource(&DevicePresetOptions)
				.InitiallySelectedItem(SelectedDevicePreset)
				.OnSelectionChanged(this, &SStashPreviewPanel::OnDevicePresetChanged)
				.OnGenerateWidget_Lambda([](TSharedPtr<FString> Item)
				{
					return SNew(STextBlock).Text(FText::FromString(*Item));
				})
				[
					SNew(STextBlock)
					.Text_Lambda([this]()
					{
						return FText::FromString(SelectedDevicePreset.IsValid() ? *SelectedDevicePreset : TEXT("iPhone 14"));
					})
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 4.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]()
				{
					const FStashPreviewDeviceSpec& Spec = GetSelectedDeviceSpec();
					const FVector2D Physical = Spec.LogicalSize * Spec.ScaleFactor;
					return FText::FromString(FString::Printf(
						TEXT("%s %s · @%.3gx → %.0f x %.0f px"),
						*PlatformLabel(Spec.Platform),
						Spec.bTablet ? TEXT("tablet") : TEXT("phone"),
						Spec.ScaleFactor,
						Physical.X, Physical.Y));
				})
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 6.f, 0.f, 0.f)
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([]()
				{
					const UStashEditorSettings* Settings = GetDefault<UStashEditorSettings>();
					return Settings && Settings->bShowDeviceChrome ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
				})
				.OnCheckStateChanged_Lambda([this](ECheckBoxState NewState)
				{
					if (UStashEditorSettings* Settings = GetMutableDefault<UStashEditorSettings>())
					{
						Settings->bShowDeviceChrome = NewState == ECheckBoxState::Checked;
						Settings->SaveConfig();
					}
					RebuildPreviewChrome();
				})
				[
					SNew(STextBlock)
					.Text(NSLOCTEXT("StashEditor", "ShowDeviceChrome", "Show device chrome"))
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 8.f, 0.f, 4.f)
			[
				SNew(STextBlock)
				.Text(NSLOCTEXT("StashEditor", "ActiveConfigLabel", "Active config:"))
				.Visibility_Lambda(OpenVisible)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return DescribeActiveConfig(); })
				.AutoWrapText(true)
				.Visibility_Lambda(OpenVisible)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 0.f, 0.f, 4.f)
			[
				SNew(STextBlock)
				.Text(NSLOCTEXT("StashEditor", "BackdropFlashHint", "Tip: real Android devices flash white when a portrait card rotates a landscape game. Set a backdrop with Capture Viewport For Android Checkout Backdrop to hide it."))
				.AutoWrapText(true)
				.ColorAndOpacity(FLinearColor(1.f, 0.7f, 0.3f, 1.f))
				.Visibility_Lambda([this]()
				{
					return bShowBackdropFlashHint ? EVisibility::Visible : EVisibility::Collapsed;
				})
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 4.f)
			[
				SNew(SButton)
				.Text_Lambda([this]()
				{
					return IsPortraitCardApplied()
						? NSLOCTEXT("StashEditor", "ToggleLandscapePortraitCard", "Landscape (portrait card open)")
						: NSLOCTEXT("StashEditor", "ToggleLandscape", "Toggle landscape");
				})
				.IsEnabled_Lambda([this]() { return !IsPortraitCardApplied(); })
				.OnClicked_Lambda([this]()
				{
					if (!IsPortraitCardApplied())
					{
						bDeviceLandscape = !bDeviceLandscape;
						RebuildPreviewChrome();
					}
					return FReply::Handled();
				})
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 8.f)
			[
				SNew(SButton)
				.Text(NSLOCTEXT("StashEditor", "ReloadPreview", "Reload"))
				.OnClicked(this, &SStashPreviewPanel::OnReloadClicked)
				.IsEnabled_Lambda([]()
				{
					const FStashPreviewSession& S = FStashEditorPreviewService::Get()->GetSession();
					return S.IsCardOpen() || S.IsBrowserSurfaceOpen();
				})
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SButton)
				.Text(NSLOCTEXT("StashEditor", "DismissPreview", "Dismiss (player)"))
				.ToolTipText(NSLOCTEXT("StashEditor", "DismissPreviewTip", "Closes the card, scanner or browser as the player would. A card stays open while the page has locked it or when Allow Dismiss is off."))
				.OnClicked(this, &SStashPreviewPanel::OnDismissClicked)
				.IsEnabled_Lambda([]()
				{
					const FStashPreviewSession& S = FStashEditorPreviewService::Get()->GetSession();
					return S.IsBrowserSurfaceOpen() || S.AllowsUserDismiss();
				})
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SButton)
				.Text(NSLOCTEXT("StashEditor", "AndroidBack", "Back (Android)"))
				.ToolTipText(NSLOCTEXT("StashEditor", "AndroidBackTip", "Simulates the Android back gesture: hides the keyboard first, then closes the browser, scanner or card (a card only when the player may dismiss it). Esc does the same while the panel has focus."))
				.OnClicked(this, &SStashPreviewPanel::OnAndroidBackClicked)
				.Visibility_Lambda([this]()
				{
					return IsAndroidPreset() ? EVisibility::Visible : EVisibility::Collapsed;
				})
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SButton)
				.Text_Lambda([]()
				{
					return FStashEditorPreviewService::Get()->GetSession().bKeyboardVisible
						? NSLOCTEXT("StashEditor", "HideKeyboard", "Hide keyboard")
						: NSLOCTEXT("StashEditor", "ShowKeyboard", "Show keyboard");
				})
				.ToolTipText(NSLOCTEXT("StashEditor", "ToggleKeyboardTip", "Simulates the soft keyboard. It also appears when a checkout input field gets focus."))
				.OnClicked(this, &SStashPreviewPanel::OnToggleKeyboardClicked)
				.IsEnabled_Lambda([]()
				{
					const FStashPreviewSession& S = FStashEditorPreviewService::Get()->GetSession();
					return S.IsCardOpen() || S.IsBrowserSurfaceOpen();
				})
			]

			// Checkout page calls
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 12.f, 0.f, 4.f)
			[
				SNew(STextBlock)
				.Text(NSLOCTEXT("StashEditor", "SimulatePage", "Simulate checkout page:"))
				.Visibility_Lambda(CardVisible)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 0.f, 0.f, 2.f)
			[
				SNew(SEditableTextBox)
				.HintText(NSLOCTEXT("StashEditor", "SimOrderHint", "Order (optional)"))
				.ToolTipText(NSLOCTEXT("StashEditor", "SimOrderTip", "Passed to On Payment Success, like the argument of window.stash_sdk.onPaymentSuccess(order)."))
				.Text_Lambda([this]() { return FText::FromString(SimulatedOrder); })
				.OnTextChanged_Lambda([this](const FText& NewText) { SimulatedOrder = NewText.ToString(); })
				.Visibility_Lambda(CardVisible)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SButton)
				.Text(NSLOCTEXT("StashEditor", "SimSuccess", "Payment Success"))
				.OnClicked(this, &SStashPreviewPanel::OnSimulateSuccessClicked)
				.Visibility_Lambda(CardVisible)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SButton)
				.Text(NSLOCTEXT("StashEditor", "SimFailure", "Payment Failure"))
				.OnClicked(this, &SStashPreviewPanel::OnSimulateFailureClicked)
				.Visibility_Lambda(CardVisible)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SButton)
				.Text_Lambda([]()
				{
					return FStashEditorPreviewService::Get()->GetSession().bLocked
						? NSLOCTEXT("StashEditor", "SimUnlock", "Unlock")
						: NSLOCTEXT("StashEditor", "SimLock", "Lock");
				})
				.ToolTipText(NSLOCTEXT("StashEditor", "SimLockTip", "window.stash_sdk.lock() / unlock(). While locked the player cannot close the card and Is Purchase Processing returns true."))
				.OnClicked(this, &SStashPreviewPanel::OnToggleLockClicked)
				.Visibility_Lambda(CardVisible)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SButton)
				.Text(NSLOCTEXT("StashEditor", "SimNetworkError", "Network Error"))
				.ToolTipText(NSLOCTEXT("StashEditor", "SimNetworkErrorTip", "Closes the card and fires On Network Error, without On Card Dismissed."))
				.OnClicked(this, &SStashPreviewPanel::OnSimulateNetworkErrorClicked)
				.Visibility_Lambda(CardVisible)
			]

			// Scanner
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 12.f, 0.f, 4.f)
			[
				SNew(STextBlock)
				.Text(NSLOCTEXT("StashEditor", "SimulateScanner", "Simulate scanner:"))
				.Visibility_Lambda(ScannerVisible)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 0.f, 0.f, 2.f)
			[
				SNew(SEditableTextBox)
				.HintText(NSLOCTEXT("StashEditor", "SimQrHint", "QR code content"))
				.Text_Lambda([this]() { return FText::FromString(SimulatedQrPayload); })
				.OnTextChanged_Lambda([this](const FText& NewText) { SimulatedQrPayload = NewText.ToString(); })
				.Visibility_Lambda(ScannerVisible)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SButton)
				.Text(NSLOCTEXT("StashEditor", "SimScan", "Simulate scan"))
				.ToolTipText(NSLOCTEXT("StashEditor", "SimScanTip", "Reads the content above as a QR code. A webshop linking QR code shows the Connected text, closes the scanner, then fires On Qr Code Scanned with the linking code. Other content shows the Invalid Code Text and the scanner stays open."))
				.OnClicked(this, &SStashPreviewPanel::OnSimulateScanClicked)
				.IsEnabled_Lambda([]() { return !FStashEditorPreviewService::Get()->GetSession().bScannerConnected; })
				.Visibility_Lambda(ScannerVisible)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SButton)
				.Text(NSLOCTEXT("StashEditor", "SimCameraDenied", "Simulate camera denied"))
				.ToolTipText(NSLOCTEXT("StashEditor", "SimCameraDeniedTip", "Fires On Scanner Error with Camera Permission Denied. The scanner stays open."))
				.OnClicked(this, &SStashPreviewPanel::OnSimulateCameraDeniedClicked)
				.IsEnabled_Lambda([]() { return !FStashEditorPreviewService::Get()->GetSession().bScannerCameraDenied; })
				.Visibility_Lambda(ScannerVisible)
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.f, 12.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text_Lambda([]()
				{
					const FStashPreviewSession& S = FStashEditorPreviewService::Get()->GetSession();
					return FText::Format(
						NSLOCTEXT("StashEditor", "PreviewStatusFmt", "Open: {0}  Locked: {1}  Keyboard: {2}\nKeep-alive: {3}"),
						YesNo(S.bIsOpen),
						YesNo(S.bLocked),
						YesNo(S.bKeyboardVisible),
						FText::FromString(S.bKeepAliveEnabled ? TEXT("on") : TEXT("off")));
				})
				.AutoWrapText(true)
			]
		];
}
