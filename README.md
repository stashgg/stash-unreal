# Stash for Unreal Engine [![Lint](https://github.com/stashgg/stash-unreal/actions/workflows/lint.yml/badge.svg)](https://github.com/stashgg/stash-unreal/actions/workflows/lint.yml)

<p align="left">
  <img src="https://github.com/stashgg/stash-native/raw/main/docs/assets/images/stash_unreal_rounded.png" width="128" height="128" alt="Stash for Unreal Engine"/>
</p>

Unreal Engine plugin for the [Stash Native SDK](https://stashgg.github.io/stash-native/) 3.1.0: Stash Pay checkout, pre-authenticated webshops and QR code account linking inside your Unreal game on Android and iOS, from Blueprint or C++.

This README covers what is specific to Unreal: installing the plugins, the Blueprint and C++ API, packaging, and the editor preview. How the card, browser, scanner and callbacks behave is documented once, for every platform, in the native docs:

- [Checkout Card](https://stashgg.github.io/stash-native/usage/checkout-card.html)
- [In-Game Browser](https://stashgg.github.io/stash-native/usage/browser.html)
- [QR Code Linking](https://stashgg.github.io/stash-native/usage/codelink.html)
- [Callbacks](https://stashgg.github.io/stash-native/usage/callbacks.html)
- [Engine wrappers](https://stashgg.github.io/stash-native/architecture/engine-wrappers.html)

> **3.0.0 is a breaking update from 2.x.** See [Upgrading from 2.x](#upgrading-from-2x).

## Requirements

- Unreal Engine 5, tested with 5.8 (the sample project's engine)
- iOS 15.0+
- Android: the engine's minimum (API 26 on UE 5.8), compileSdk 34+
- The engine's iOS and Android target platforms, with Xcode and the Android SDK and NDK the engine asks for

## Installation

Copy the plugin folders into your project's `Plugins/` folder, then enable them under **Edit → Plugins → Mobile** and restart the editor.

| Plugin | Folder |
|--------|--------|
| **Stash** (required) | `Plugins/Stash` |
| **Stash Code Link** (optional, QR scanner) | `Plugins/StashCodeLink` |

Both plugins carry their native binaries (`ThirdParty/`), so there is nothing to download.

### Android

`Plugins/Stash/Source/Stash/Stash_UPL_Android.xml` adds the Stash Native AAR and the libraries it needs to the Gradle project when you package: `androidx.core:core:1.12.0`, `androidx.webkit:webkit:1.11.0`, `androidx.window:window:1.4.0`, `androidx.window:window-java:1.4.0` and `androidx.browser:browser:1.7.0` (Chrome Custom Tabs). Stash Code Link adds CameraX 1.4.2 and ZXing 3.5.3, and its AAR merges the `CAMERA` permission into your manifest.

- **R8 needs no extra rules.** The AAR ships its consumer rules, and the UPL keeps the plugin's JNI classes (`com.Plugins.**`).
- **The UPL also touches the Gradle project.** It sets `android.useAndroidX` and `android.enableJetifier`, and rewrites legacy `android.support.*` references in the generated Java sources to AndroidX; packaging logs show those as `Updating ... in file ...`.

### iOS

`StashNative.framework` (and `StashNativeCodeLink.framework`) are embedded and signed with your app; no setup needed. For the QR scanner, add a camera usage text under **Project Settings → Platforms → iOS → Additional Plist Data**:

```xml
<key>NSCameraUsageDescription</key><string>Scan a Stash webshop QR code to link your account.</string>
```

### Sample

Open `StashUnreal5.uproject` in Unreal Engine 5.8, open the map `Content/StashUnrealSample/Maps/Stash_SampleScene` and press **Play**. The sample app has the same tabs as the native and Unity sample apps:

- **Test**: opens the checkout card, the in-game browser and the QR scanner, with the native test page (`https://test.stashpreview.com/`) or a generated link. Every Stash event shows up as a callback chip.
- **Settings**: the card, browser and scanner options, and **Lock app to landscape**.
- **Sample Shop**: a mock game store with four bundles. A purchase signs a checkout link with the selected instance, opens it in the checkout card with the Settings tab's card options, and adds the items to a saved inventory. With an instance that has no App ID or secret it opens the test page instead, whose buttons report each payment result.
- **Instances**: App ID and ingress secret pairs from Stash Studio. The sample signs its checkout and webshop links with the selected one. It ships the Howling Woods test instance that every Stash sample uses, selected on first launch; instances you add stay on the device. **Paste** imports instances exported from the native sample.

The app's UI is C++ in `Source/StashUnreal5/Sample`; the Stash calls and events are in `StashSampleSubsystem.cpp`. For Blueprint, `Content/StashUnrealSample/Blueprints/WBP_StashUI` wires every Stash node and event. The app no longer shows it, but you can open it to see or copy the graph. The ingress secret belongs on your backend: the sample signs links on the device only so it can run without one.

The sample rotates with the device (on Android it follows the system auto-rotate setting) and lays out for phones and tablets in either orientation. With **Lock app to landscape** on it behaves like a landscape-only game, which is the case portrait checkout is for. It signs iOS builds with the Stash team; set your team under **Project Settings → Platforms → iOS** before packaging for your devices. The example keep-alive notification icon (`stash_icon`) ships in `StashUnrealSample/Android/res/drawable/` and is copied by the sample's own UPL, not by the plugin.

## Usage

Generate checkout links on your backend ([integration guide](https://docs.stash.gg/guides/stash-pay/integration)), then open them with the **Stash** nodes in Blueprint or the matching static functions on `UStashBlueprint` in C++. Results arrive as events on the **Stash Subsystem**.

### Checkout card

In Blueprint: **Get Stash Subsystem** → **Bind Event to On Payment Success** (and the other events you need), then **Open Card** with the URL.

```cpp
#include "StashBlueprint.h"
#include "StashSubsystem.h"

if (UStashSubsystem* Stash = UStashBlueprint::GetStashSubsystem(this))
{
	Stash->OnPaymentSuccess.AddDynamic(this, &AMyShop::HandlePaymentSuccess); // verify on your backend before granting
	Stash->OnPaymentFailure.AddDynamic(this, &AMyShop::HandlePaymentFailure);
	Stash->OnCardDismissed.AddDynamic(this, &AMyShop::HandleCardDismissed);
	Stash->OnNetworkError.AddDynamic(this, &AMyShop::HandleNetworkError);
}
UStashBlueprint::OpenCard(CheckoutUrl);
```

- Each card ends with one event: On Payment Success, On Payment Failure, On Card Dismissed or On Network Error, or after a browser handoff On External Payment followed by On Browser Dismissed. See [Callbacks](https://stashgg.github.io/stash-native/usage/callbacks.html).
- **Open Card** does nothing while a card or the scanner is open, or on iOS while Safari from **Open Browser** is open; **Is Currently Presented** tells you.
- Landscape game? Use **Make Stash Card Config** with Orientation Preference **Portrait** and **Open Card With Config**. On Android, also pass a backdrop: **Capture Viewport For Android Checkout Backdrop** → set **Android Checkout Backdrop** on the config → **Open Card With Config**.

### In-game browser

```cpp
UStashBlueprint::OpenBrowser(Url);

// When your payment deep link arrives:
UStashBlueprint::CloseBrowser();   // iOS: closes Safari, fires On Browser Dismissed
UStashBlueprint::DismissBrowser(); // iOS only: closes Safari without an event
```

On Android, Chrome Custom Tabs from **Open Browser** can't be closed by the game; **Close Browser** only closes a browser that checkout opened over a card that stays open, without an event.

### QR code linking

Needs the Stash Code Link plugin.

```cpp
if (UStashBlueprint::IsScannerAvailable())
{
	UStashBlueprint::OpenScanner(); // On Qr Code Scanned, On Scanner Dismissed or On Scanner Error
}
```

**On Qr Code Scanned** receives the linking code from the webshop's QR code, read from the shop's linking page URL or from your game's deep link; use it to complete [account linking](https://docs.stash.gg/guides/stash-webshop/player-authentication/account-linking#integrate-account-linking). Other QR codes keep the scanner open with "Not valid linking code" (**Invalid Code Text** on the scanner config) and fire no event. See [linking codes](https://stashgg.github.io/stash-native/usage/codelink.html#linking-codes).

### Good to know

- **Events arrive on the game thread, in the order the SDK sent them.** They live on the Stash Subsystem (one per game instance); the Stash function library has no events.
- **Checkout URLs and payloads are not logged.** `LogStash` prints their length only.
- **The Android backdrop matters only for portrait checkout in a landscape game.** iOS keeps the game visible behind the card and ignores it.
- **Unreal's Android `GameActivity` is `singleTask`.** A payment deep link delivered to it closes an open card, which then reports a dismissal. Receive deep links in a separate activity as described in [handling results](https://stashgg.github.io/stash-native/usage/browser.html#handling-results).

## API

The Blueprint and C++ API mirrors the native SDK, so the native docs describe each call, option and event. Blueprint nodes are in the **Stash** category; in C++ they are static functions on `UStashBlueprint` (`StashBlueprint.h`) and events on `UStashSubsystem` (`StashSubsystem.h`).

- **Checkout card**: **Open Card**, **Open Card With Config** with **Make Stash Card Config** (Orientation Preference, Preferred Content Width and Height, Maximum Content Height, Edge Margin, Allow Dismiss, Auto Close, Android Checkout Backdrop). See [opening the card](https://stashgg.github.io/stash-native/usage/checkout-card.html#open-the-card), [configuration](https://stashgg.github.io/stash-native/usage/checkout-card.html#configuration), [portrait checkout](https://stashgg.github.io/stash-native/usage/checkout-card.html#forcing-portrait-card) and the Android [backdrop](https://stashgg.github.io/stash-native/usage/checkout-card.html#portrait-backdrop-android) (**Capture Viewport For Android Checkout Backdrop**, **Set Android Checkout Backdrop Bytes**, **Clear Android Checkout Backdrop**).
- **In-game browser**: **Open Browser**, **Open Browser With Config** (iOS orientation), **Close Browser**, **Dismiss Browser (iOS)**, and the Android keep-alive service (**Set Android Keep Alive Enabled**, **Set Android Keep Alive Config** with **Make Stash Keep Alive Config**). See [opening the browser](https://stashgg.github.io/stash-native/usage/browser.html#open-the-browser), [handling results](https://stashgg.github.io/stash-native/usage/browser.html#handling-results) and [keep-alive](https://stashgg.github.io/stash-native/usage/browser.html#keep-alive-service-android).
- **QR code linking**: **Open Scanner**, **Open Scanner With Config** with **Make Stash Scanner Config**, and **Is Scanner Available**. See [opening the scanner](https://stashgg.github.io/stash-native/usage/codelink.html#open-the-scanner), [configuration](https://stashgg.github.io/stash-native/usage/codelink.html#configuration) and [errors](https://stashgg.github.io/stash-native/usage/codelink.html#errors).
- **Events** on the Stash Subsystem: On Payment Success (Order), On Payment Failure, On Card Dismissed, On Page Loaded, On Network Error, On External Payment (URL), On Browser Dismissed, On Qr Code Scanned (Content, the linking code), On Scanner Dismissed, On Scanner Error (Error, Message). See [Callbacks](https://stashgg.github.io/stash-native/usage/callbacks.html#order-of-events).
- **State and control**: **Is Currently Presented**, **Is Purchase Processing**, **Dismiss**, **Reset Presentation State**, **Get Stash SDK Version**, **Set Inspectable Web Views Enabled**. See [checking state](https://stashgg.github.io/stash-native/usage/checkout-card.html#checking-state) and [WebView debugging](https://stashgg.github.io/stash-native/usage/checkout-card.html#webview-debugging).

Every node and member has a tooltip from the comments in those headers.

## Unreal Editor preview

The Stash plugin includes an editor preview, so you can try checkout flows during Play In Editor on macOS and Windows without a device. It needs the engine's **Web Browser** plugin (**Edit → Plugins → Web Browser**); the plugin itself does not, and device builds are unaffected.

Open **Window → Stash Preview**. While it is enabled (**Project Settings → Plugins → Stash**), **Open Card**, **Open Browser** and **Open Scanner** during Play In Editor show in the panel instead of logging a warning:

- **Devices.** iPhone, iPad, Pixel, Galaxy and custom presets with their safe areas, cutouts, keyboard heights and a mobile user agent, so the checkout page renders its phone layout. Android presets add the back gesture and the keep-alive notification.
- **Checkout card.** Sized from your card config, with the injected `window.stash_sdk` bridge, so the test page's buttons fire the same events as on a device. Simulate buttons cover success, failure, dismissal, locking and network errors.
- **Scanner.** A stand-in card with a QR content field instead of the camera. **Simulate scan** reads the field as the device scanner does: a webshop linking page URL or deep link fires On Qr Code Scanned with its code, anything else shows the Invalid Code Text.
- **Not simulated.** Real payments, Apple Pay and Google Pay sheets, and the device web engines: the preview runs Chromium, so verify WebKit-only behavior on an iPhone.

## Debugging

- **Runtime logs** use the `LogStash` category. `Log LogStash Verbose` in the console (or `-LogCmds="LogStash Verbose"` on launch) adds per-call JNI traces on Android. On a device: `adb logcat | grep -iE 'LogStash|StashHelper'`.
- **Packaging logs**: set `STASH_UPL_VERBOSE=1` in the shell that packages (or launches the editor) to trace each UPL step and dump its variables.

## Upgrading from 2.x

Blueprints saved with 2.x load with the renamed nodes and events through the CoreRedirects in `Plugins/Stash/Config/DefaultStash.ini`. Removed nodes stay as deprecated, so compiling a Blueprint points at each one.

**Removed**

- **Open Modal**, **Open Modal With Config** and **Make Stash Modal Config**. Stash Native 3 has no modal; the deprecated nodes open a checkout card. Replace them with **Open Card**; the card adapts to tablets and large screens.
- **Set Landscape Lock When Card Closed**. Portrait checkout no longer rotates the game, so there is nothing to lock; the node does nothing.
- **On Opt In Response**, **On Purchase Processing** and **On Processing Completed**. The checkout page handles channel selection itself; use **Is Purchase Processing** to check processing.
- **Background Color** on the configs. The checkout themes itself through the `theme` URL parameter.
- The static C++ delegates on `UStashBlueprint` (`UStashBlueprint::OnPaymentSuccess` and the others). Bind the same events on `UStashSubsystem`.

**Renamed**

- **Is Card Open** is now **Is Currently Presented**, and **Dismiss Card** is now **Dismiss** (it also closes the scanner).
- **On Dialog Dismissed** is now **On Card Dismissed**.
- **Force Portrait** is now Orientation Preference **Portrait**.

**Changed**

- Card sizing uses points instead of screen ratios: Preferred Content Width, Preferred Content Height, Maximum Content Height and Edge Margin. Remove the old ratio pins from **Make Stash Card Config** nodes; the editor shows them as orphaned.
- **On Payment Success** has an Order string. Refresh the events bound to it (right-click → **Refresh Nodes**).
- **On Card Dismissed** no longer fires after a payment closed the card, a network error, or an external-payment handoff. Handle On Payment Success, On Payment Failure and On Network Error too.
- Android: the plugin uses only the public SDK API (no more reflection into SDK internals or the blanket `-keep class com.stash.**` rule), and the forced Kotlin 1.8.22 version is gone.
- iOS: portrait checkout runs in the SDK's own window. The plugin no longer swizzles the engine's rotation or root view controller.

**Requirements**

- iOS 15.0 is the minimum (was 13.0).
- QR code linking is the separate Stash Code Link plugin.
- The sample project targets Unreal Engine 5.8.

## Troubleshooting

- **Get Stash Subsystem returns null.** Pass a world context from a running game (Self in a Level Blueprint, Actor or widget). In the editor there is no game instance before Play In Editor.
- **Blueprint shows old pins or "Only exactly matching structures" errors after upgrading.** Close the editor, delete `Binaries` and `Intermediate` in your project, reopen, and use **Refresh All Nodes** on the Blueprint.
- **On Scanner Error with Scanner Unavailable.** Enable the Stash Code Link plugin and repackage.
- **On Scanner Error with Missing Camera Usage Description (iOS).** Add `NSCameraUsageDescription` as shown under [iOS](#ios).
- **Xcode reports "ExternalBuildToolExecution failed".** The real error is in `~/Library/Application Support/Epic/UnrealBuildTool/Log.txt`. Package from the editor or `RunUAT` instead, or delete `~/Library/Developer/Xcode/DerivedData` and regenerate the project files.

## Versioning and Support

The plugin version equals the Stash Native version it embeds: 3.1.0 embeds Stash Native 3.1.0 (`VersionName` in both `.uplugin` files). See the [Stash Native changelog](https://github.com/stashgg/stash-native/blob/main/CHANGELOG.md) for what each version changes.

- [Stash Native SDK docs](https://stashgg.github.io/stash-native/) and [Stash Documentation](https://docs.stash.gg)
- Support: developers@stash.gg
