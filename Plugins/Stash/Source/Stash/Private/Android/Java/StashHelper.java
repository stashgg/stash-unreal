// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Android bridge to Stash Native (Stash Native 3.1.0)

package com.Plugins.Stash;

import android.app.Activity;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;

import androidx.annotation.Keep;

import com.stash.stashnative.StashNative;

/**
 * Forwards calls from C++ (StashBlueprint.cpp, through JNI by method name) to StashNative, and
 * listener callbacks back to C++ (StashAndroidNativeCallbacks.cpp), which queues them for the game
 * thread. SDK calls run on the Android main thread; C++ calls in from the game thread.
 *
 * Uses only the public StashNative API. @Keep and the UPL ProGuard rules stop R8 from renaming
 * anything C++ reaches by name.
 */
@Keep
public final class StashHelper {
    private static final String TAG = "StashHelper";
    private static final String SCANNER_CLASS = "com.stash.stashnative.codelink.StashScannerSupport";
    private static final Handler MAIN = new Handler(Looper.getMainLooper());
    private static final Listener LISTENER = new Listener();

    /** Set while an open is queued for the main thread, so isCurrentlyPresented() is true in the frame that opened. */
    private static volatile boolean openPending;

    private StashHelper() {}

    // ---- callbacks into C++ (StashAndroidNativeCallbacks.cpp) ---------------------------------

    private static native void nativeOnPaymentSuccess(String order);
    private static native void nativeOnPaymentFailure();
    private static native void nativeOnCardDismissed();
    private static native void nativeOnPageLoaded(long loadTimeMs);
    private static native void nativeOnNetworkError();
    private static native void nativeOnExternalPayment(String url);
    private static native void nativeOnBrowserDismissed();
    private static native void nativeOnQrCodeScanned(String content);
    private static native void nativeOnScannerDismissed();
    private static native void nativeOnScannerError(String error);

    /** Forwards every SDK event, in order, on the main thread where the SDK calls it. */
    private static final class Listener implements StashNative.StashNativeListener {
        @Override public void onPaymentSuccess(String order) { deliver(() -> nativeOnPaymentSuccess(order != null ? order : "")); }
        @Override public void onPaymentFailure() { deliver(StashHelper::nativeOnPaymentFailure); }
        @Override public void onCardDismissed() { deliver(StashHelper::nativeOnCardDismissed); }
        @Override public void onPageLoaded(long loadTimeMs) { deliver(() -> nativeOnPageLoaded(loadTimeMs)); }
        @Override public void onNetworkError() { deliver(StashHelper::nativeOnNetworkError); }
        @Override public void onExternalPayment(String url) { deliver(() -> nativeOnExternalPayment(url != null ? url : "")); }
        @Override public void onBrowserDismissed() { deliver(StashHelper::nativeOnBrowserDismissed); }
        @Override public void onQrCodeScanned(String content) { deliver(() -> nativeOnQrCodeScanned(content != null ? content : "")); }
        @Override public void onScannerDismissed() { deliver(StashHelper::nativeOnScannerDismissed); }
        @Override public void onScannerError(StashNative.ScannerError error) {
            // Enum name, for example "CAMERA_PERMISSION_DENIED"; C++ maps it to EStashScannerError.
            deliver(() -> nativeOnScannerError(error != null ? error.name() : ""));
        }
    }

    private static void deliver(Runnable call) {
        try {
            call.run();
        } catch (UnsatisfiedLinkError e) {
            Log.e(TAG, "Event dropped: the game library is not loaded", e);
        }
    }

    // ---- helpers ------------------------------------------------------------------------------

    private static void runOnMain(Runnable r) {
        if (Looper.myLooper() == Looper.getMainLooper()) {
            r.run();
        } else {
            MAIN.post(r);
        }
    }

    /** Main thread only. Registers the listener, or restores it if other code replaced it. */
    private static void ensureListener() {
        StashNative sdk = StashNative.getInstance();
        if (sdk.getListener() != LISTENER) {
            sdk.setListener(LISTENER);
        }
    }

    private static String emptyToNull(String s) {
        return (s == null || s.isEmpty()) ? null : s;
    }

    /** Runs an open on the main thread; isCurrentlyPresented() stays true until the SDK has it. */
    private static void open(String what, Runnable call) {
        openPending = true;
        runOnMain(() -> {
            try {
                ensureListener();
                call.run();
            } catch (Throwable t) {
                Log.e(TAG, what + " failed", t);
            } finally {
                openPending = false;
            }
        });
    }

    private static void onMain(String what, Runnable call) {
        runOnMain(() -> {
            try {
                call.run();
            } catch (Throwable t) {
                Log.e(TAG, what + " failed", t);
            }
        });
    }

    // ---- entry points from C++ ----------------------------------------------------------------

    /** Registers the listener before the first open. Called at module startup. */
    public static void initialize() {
        onMain("initialize", StashHelper::ensureListener);
    }

    public static void openCard(Activity activity, String url) {
        open("openCard", () -> StashNative.getInstance().openCard(activity, url, null));
    }

    /**
     * @param orientationPreference 0 follow host, 1 portrait
     * @param backdrop PNG or JPEG bytes for the portrait backdrop; empty for none. Set in the same main-thread
     *     task as the open, so no other open can consume it.
     */
    public static void openCardWithConfig(Activity activity, String url,
            float preferredContentWidth, float preferredContentHeight, float maximumContentHeight, float edgeMargin,
            boolean allowDismiss, boolean autoClose, int orientationPreference, byte[] backdrop) {
        StashNative.CardConfig config = new StashNative.CardConfig();
        config.preferredContentWidth = preferredContentWidth;
        config.preferredContentHeight = preferredContentHeight;
        config.maximumContentHeight = maximumContentHeight;
        config.edgeMargin = edgeMargin;
        config.allowDismiss = allowDismiss;
        config.autoClose = autoClose;
        config.orientationPreference = orientationPreference == 1
                ? StashNative.CardConfig.ORIENTATION_PORTRAIT
                : StashNative.CardConfig.ORIENTATION_FOLLOW_HOST;
        final byte[] backdropBytes = (backdrop != null && backdrop.length > 0) ? backdrop : null;
        open("openCard", () -> {
            if (backdropBytes != null) {
                StashNative.setBackdropBytes(backdropBytes);
            }
            StashNative.getInstance().openCard(activity, url, config);
        });
    }

    public static void openBrowser(Activity activity, String url) {
        onMain("openBrowser", () -> {
            ensureListener();
            StashNative.getInstance().openBrowser(activity, url);
        });
    }

    /** Empty strings keep the SDK's built-in text. */
    public static void openScanner(Activity activity, String headerText, String calloutTitle, String calloutSubtitle,
            String cameraUnavailableText, String connectedText, String invalidCodeText, boolean showCallout) {
        StashNative.ScannerConfig config = new StashNative.ScannerConfig();
        config.headerText = emptyToNull(headerText);
        config.calloutTitle = emptyToNull(calloutTitle);
        config.calloutSubtitle = emptyToNull(calloutSubtitle);
        config.cameraUnavailableText = emptyToNull(cameraUnavailableText);
        config.connectedText = emptyToNull(connectedText);
        config.invalidCodeText = emptyToNull(invalidCodeText);
        config.showCallout = showCallout;
        open("openScanner", () -> StashNative.getInstance().openScanner(activity, config));
    }

    public static void closeBrowser() {
        onMain("closeBrowser", () -> StashNative.getInstance().closeBrowser());
    }

    public static void dismiss() {
        onMain("dismiss", () -> StashNative.getInstance().dismiss());
    }

    public static void resetPresentationState() {
        onMain("resetPresentationState", () -> StashNative.getInstance().resetPresentationState());
    }

    /** Safe from any thread on Android. */
    public static boolean isCurrentlyPresented() {
        try {
            return openPending || StashNative.getInstance().isCurrentlyPresented();
        } catch (Throwable t) {
            Log.e(TAG, "isCurrentlyPresented failed", t);
            return false;
        }
    }

    /** Safe from any thread on Android. */
    public static boolean isPurchaseProcessing() {
        try {
            return StashNative.getInstance().isPurchaseProcessing();
        } catch (Throwable t) {
            Log.e(TAG, "isPurchaseProcessing failed", t);
            return false;
        }
    }

    /** True when the StashCodeLink AAR and its CameraX and ZXing libraries are in the build. */
    public static boolean isScannerAvailable() {
        ClassLoader loader = StashHelper.class.getClassLoader();
        try {
            Class.forName(SCANNER_CLASS, false, loader);
            Class.forName("androidx.camera.core.ImageAnalysis", false, loader);
            Class.forName("com.google.zxing.MultiFormatReader", false, loader);
            return true;
        } catch (Throwable t) {
            return false;
        }
    }

    public static String getSdkVersion() {
        try {
            return StashNative.getVersion();
        } catch (Throwable t) {
            return "";
        }
    }

    public static void setInspectableWebViewsEnabled(boolean enabled) {
        StashNative.setInspectableWebViewsEnabled(enabled);
    }

    public static boolean isInspectableWebViewsEnabled() {
        return StashNative.isInspectableWebViewsEnabled();
    }

    // ---- keep-alive and backdrop --------------------------------------------------------------

    public static void setKeepAliveEnabled(boolean enabled) {
        StashNative.getInstance().setKeepAliveEnabled(enabled);
    }

    public static boolean isKeepAliveEnabled() {
        return StashNative.getInstance().isKeepAliveEnabled();
    }

    /** @param iconDrawableName drawable base name in the game APK; empty for the SDK default icon. */
    public static void setKeepAliveConfig(Activity activity, String title, String text, String iconDrawableName) {
        StashNative.KeepAliveConfig config = new StashNative.KeepAliveConfig();
        config.notificationTitle = emptyToNull(title);
        config.notificationText = emptyToNull(text);
        if (activity != null && iconDrawableName != null && !iconDrawableName.isEmpty()) {
            int resId = activity.getResources().getIdentifier(iconDrawableName, "drawable", activity.getPackageName());
            if (resId == 0) {
                Log.w(TAG, "Keep-alive icon drawable '" + iconDrawableName + "' not found; using the SDK default");
            }
            config.notificationIconResId = resId;
        }
        StashNative.getInstance().setKeepAliveConfig(config);
    }

    /** PNG or JPEG bytes for the next card's portrait backdrop. */
    public static void setBackdropBytes(byte[] bytes) {
        StashNative.setBackdropBytes(bytes != null && bytes.length > 0 ? bytes : null);
    }

    /** Drops a backdrop set for an open that never happened. */
    public static void clearBackdrop() {
        StashNative.setBackdropBytes(null);
    }
}
