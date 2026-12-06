// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Editor preview page scripts and the window.stash_sdk shim (Stash Native 3.0.0)

#pragma once

#include "CoreMinimal.h"

namespace StashPreviewJsBridge
{
	inline constexpr TCHAR SchemePrefix[] = TEXT("stash-unreal-preview://");

	/**
	 * Spoofs navigator.* to match the emulated device for client-side platform checks.
	 * The HTTP request UA is set via the CEF request context; this covers JS that reads navigator
	 * (which otherwise reports CEF's desktop UA). Injected post-load, so it's best-effort for early sniffers.
	 */
	inline FString GetNavigatorSpoofScript(const FString& UserAgent, bool bMobile, bool bAndroid)
	{
		FString Escaped = UserAgent;
		Escaped.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
		Escaped.ReplaceInline(TEXT("\""), TEXT("\\\""));
		const TCHAR* Platform = bAndroid ? TEXT("Linux armv8l") : (bMobile ? TEXT("iPhone") : TEXT("iPad"));
		const TCHAR* Vendor = bAndroid ? TEXT("Google Inc.") : TEXT("Apple Computer, Inc.");

		// navigator.userAgentData is Chromium-only. On Android we spoof it (mobile/platform/brands) and
		// forward getHighEntropyValues() as a resolved Promise, so pages that await it don't throw
		// TypeError only in the preview. On iOS, WebKit exposes no userAgentData at all, so we remove it
		// to match a real device rather than leaving a Chromium object behind.
		FString UserAgentDataBlock;
		if (bAndroid)
		{
			UserAgentDataBlock = FString::Printf(TEXT(
				"    (function() {\n"
				"      var brands = (navigator.userAgentData && navigator.userAgentData.brands) || [];\n"
				"      var mobile = %s;\n"
				"      var uaPlatform = 'Android';\n"
				"      var high = { architecture: 'arm', bitness: '64', brands: brands, fullVersionList: brands, mobile: mobile, model: '', platform: uaPlatform, platformVersion: '', uaFullVersion: '', wow64: false };\n"
				"      var spoof = { brands: brands, mobile: mobile, platform: uaPlatform,\n"
				"        getHighEntropyValues: function() { return Promise.resolve(high); },\n"
				"        toJSON: function() { return { brands: brands, mobile: mobile, platform: uaPlatform }; } };\n"
				"      def(navigator, 'userAgentData', spoof);\n"
				"    })();\n"),
				bMobile ? TEXT("true") : TEXT("false"));
		}
		else
		{
			UserAgentDataBlock = TEXT(
				"    try { Object.defineProperty(navigator, 'userAgentData', { get: function() { return undefined; }, configurable: true }); } catch (e) {}\n");
		}

		return FString::Printf(TEXT(R"JS(
(function() {
  try {
    var ua = "%s";
    function def(obj, prop, val) {
      try { Object.defineProperty(obj, prop, { get: function() { return val; }, configurable: true }); } catch (e) {}
    }
    def(navigator, 'userAgent', ua);
    def(navigator, 'appVersion', ua.replace('Mozilla/', ''));
    def(navigator, 'platform', '%s');
    def(navigator, 'vendor', '%s');
    def(navigator, 'maxTouchPoints', %d);
%s
    if (!('ontouchstart' in window)) { window.ontouchstart = null; }
  } catch (e) {}
})();
)JS"),
			*Escaped,
			Platform,
			Vendor,
			5,
			*UserAgentDataBlock);
	}

	/** Mobile viewport, drag-to-scroll and soft-keyboard tracking. Runs in every preview page (card and browser). */
	inline FString GetPageHelperScript()
	{
		// Split into adjacent literals: MSVC caps a single string literal at ~16 KB (C2026).
		return TEXT(R"JS(
(function() {
  function applyMobilePreviewStyles() {
    try {
      var meta = document.querySelector('meta[name="viewport"]');
      if (!meta) {
        meta = document.createElement('meta');
        meta.name = 'viewport';
        meta.content = 'width=device-width, initial-scale=1, maximum-scale=1, user-scalable=no';
        (document.head || document.documentElement).appendChild(meta);
      }
      if (!document.getElementById('stash-unreal-preview-mobile')) {
        var style = document.createElement('style');
        style.id = 'stash-unreal-preview-mobile';
        (document.head || document.documentElement).appendChild(style);
      }
      var mobileStyle = document.getElementById('stash-unreal-preview-mobile');
      if (mobileStyle) {
        mobileStyle.textContent = 'html, body { overflow-x: hidden !important; overflow-y: auto !important; overscroll-behavior: none; -webkit-overflow-scrolling: touch; -ms-overflow-style: none; scrollbar-width: none; } html::-webkit-scrollbar, body::-webkit-scrollbar { display: none; width: 0; height: 0; } html.stash-unreal-preview-dragging, html.stash-unreal-preview-dragging * { -webkit-user-select: none !important; user-select: none !important; -webkit-touch-callout: none !important; }';
      }
    } catch (e) {}
  }

  function applyDragToScroll() {
    if (window.__stashUnrealPreviewDragScroll) { return; }
    window.__stashUnrealPreviewDragScroll = true;

    var dragThreshold = 6;
    var active = null;

    function findScrollable(node) {
      var el = node;
      while (el && el !== document.documentElement) {
        try {
          var style = window.getComputedStyle(el);
          var overflowY = style.overflowY;
          if ((overflowY === 'auto' || overflowY === 'scroll' || overflowY === 'overlay') && el.scrollHeight > el.clientHeight + 1) {
            return el;
          }
        } catch (e) {}
        el = el.parentElement;
      }
      return document.scrollingElement || document.documentElement || document.body;
    }

    function pointerY(e) {
      if (e.touches && e.touches.length) { return e.touches[0].clientY; }
      if (e.changedTouches && e.changedTouches.length) { return e.changedTouches[0].clientY; }
      return e.clientY;
    }

    function clearTextSelection() {
      try {
        var sel = window.getSelection ? window.getSelection() : null;
        if (sel && sel.removeAllRanges) { sel.removeAllRanges(); }
        if (document.selection && document.selection.empty) { document.selection.empty(); }
      } catch (e) {}
    }

    function setDragScrolling(on) {
      try {
        if (on) {
          document.documentElement.classList.add('stash-unreal-preview-dragging');
          clearTextSelection();
        } else {
          document.documentElement.classList.remove('stash-unreal-preview-dragging');
        }
      } catch (e) {}
    }

    function onPointerDown(e) {
      if (e.type === 'mousedown' && e.button !== 0) { return; }
      active = {
        scrollEl: findScrollable(e.target),
        startY: pointerY(e),
        startScrollTop: 0,
        dragging: false
      };
      active.startScrollTop = active.scrollEl.scrollTop;
    }

    function onPointerMove(e) {
      if (!active) { return; }
      var y = pointerY(e);
      if (y === undefined) { return; }
      var deltaY = y - active.startY;
      if (!active.dragging) {
        if (Math.abs(deltaY) < dragThreshold) { return; }
        active.dragging = true;
        setDragScrolling(true);
      }
      try { e.preventDefault(); } catch (err) {}
      clearTextSelection();
      active.scrollEl.scrollTop = active.startScrollTop - deltaY;
    }

    function onPointerUp() {
      setDragScrolling(false);
      active = null;
    }

    function onSelectStart(e) {
      if (active && active.dragging) {
        try { e.preventDefault(); } catch (err) {}
      }
    }

    function onDragStart(e) {
      if (active && active.dragging) {
        try { e.preventDefault(); } catch (err) {}
      }
    }

    var opts = { passive: false };
    document.addEventListener('mousedown', onPointerDown, opts);
    document.addEventListener('mousemove', onPointerMove, opts);
    document.addEventListener('mouseup', onPointerUp, opts);
    document.addEventListener('mouseleave', onPointerUp, opts);
    document.addEventListener('touchstart', onPointerDown, opts);
    document.addEventListener('touchmove', onPointerMove, opts);
    document.addEventListener('touchend', onPointerUp, opts);
    document.addEventListener('touchcancel', onPointerUp, opts);
    document.addEventListener('selectstart', onSelectStart, opts);
    document.addEventListener('dragstart', onDragStart, opts);
  }

)JS")
		TEXT(R"JS(
  function applyKeyboardFocusTracking() {
    if (window.__stashUnrealPreviewKeyboardTracking) { return; }
    window.__stashUnrealPreviewKeyboardTracking = true;

    // Keyboard events are "passive": console-only, never navigation, so the host
    // never treats them like page-leaving callbacks.
    function notifyPassive(path, query) {
      try {
        var q = query ? ('?' + query) : '';
        console.log('__STASH_PREVIEW__:' + path + q);
      } catch (e) {}
    }

    function isEditable(el) {
      if (!el || !el.tagName) { return false; }
      var tag = el.tagName.toUpperCase();
      if (tag === 'TEXTAREA') { return true; }
      if (tag === 'INPUT') {
        var type = (el.getAttribute('type') || 'text').toLowerCase();
        return ['button', 'checkbox', 'radio', 'submit', 'reset', 'range', 'color', 'file', 'image', 'hidden'].indexOf(type) === -1;
      }
      return el.isContentEditable === true;
    }

    function inputModeFor(el) {
      try {
        var mode = (el.getAttribute('inputmode') || '').toLowerCase();
        if (mode) { return mode; }
        var type = (el.getAttribute('type') || '').toLowerCase();
        if (type === 'number' || type === 'tel') { return 'numeric'; }
      } catch (e) {}
      return 'text';
    }

    var hideTimer = null;
    document.addEventListener('focusin', function(e) {
      if (!isEditable(e.target)) { return; }
      if (hideTimer) { clearTimeout(hideTimer); hideTimer = null; }
      notifyPassive('keyboardShow', 'type=' + encodeURIComponent(inputModeFor(e.target)));
    }, true);
    document.addEventListener('focusout', function(e) {
      if (!isEditable(e.target)) { return; }
      if (hideTimer) { clearTimeout(hideTimer); }
      // Debounced so focus hopping between fields doesn't flicker the keyboard.
      hideTimer = setTimeout(function() {
        hideTimer = null;
        if (!isEditable(document.activeElement)) {
          notifyPassive('keyboardHide');
        }
      }, 120);
    }, true);
  }

  applyMobilePreviewStyles();
  applyDragToScroll();
  applyKeyboardFocusTracking();

})();
)JS");
	}

	/**
	 * window.stash_sdk as Stash Native 3.0.0 injects it into the checkout card (docs/stash-sdk-js.md).
	 * Each call goes to the host twice, as a console message and as a stash-unreal-preview:// navigation;
	 * the per-call id lets the host drop the second copy, so repeated payment events stay distinct.
	 * Injected into the card page only: the system browser gets no bridge on device either.
	 */
	inline FString GetStashSdkScript()
	{
		return TEXT(R"JS(
(function() {
  if (window !== window.top) { return; }
  var callPrefix = Math.random().toString(36).slice(2) + Date.now().toString(36);
  var callCount = 0;
  var firstTelemetryCallAt = null;

  function notify(path, params) {
    try {
      var query = 'id=' + callPrefix + '-' + (++callCount);
      if (params) {
        for (var key in params) {
          if (Object.prototype.hasOwnProperty.call(params, key)) {
            query += '&' + key + '=' + encodeURIComponent(params[key]);
          }
        }
      }
      console.log('__STASH_PREVIEW__:' + path + '?' + query);
      window.location.href = 'stash-unreal-preview:///' + path + '?' + query;
    } catch (e) {}
  }

  // externalBrowser and openLink accept http and https only; other values are ignored, as on device.
  function webUrl(url) {
    var text = (url !== undefined && url !== null) ? String(url) : '';
    return /^https?:\/\//i.test(text) ? text : null;
  }

  var sdk = window.stash_sdk = window.stash_sdk || {};

  sdk.onPaymentSuccess = function(order) {
    var payload = '';
    if (order !== undefined && order !== null) {
      try { payload = (typeof order === 'string') ? order : JSON.stringify(order); } catch (e) { return; }
      if (typeof payload !== 'string') { payload = ''; }
    }
    notify('paymentSuccess', { order: payload });
  };
  sdk.onPaymentFailure = function() { notify('paymentFailure'); };
  sdk.lock = function() { notify('lock'); };
  sdk.unlock = function() { notify('unlock'); };
  // Older page names that native keeps as aliases; openExternalBrowser below likewise.
  sdk.onPurchaseProcessing = sdk.lock;
  sdk.onProcessingCompleted = sdk.unlock;
  sdk.expand = function() { notify('expand'); };
  sdk.collapse = function() { notify('collapse'); };
  sdk.externalBrowser = function(url, options) {
    var target = webUrl(url);
    if (!target) { return; }
    var keepOpen = options === true || !!(options && options.keepOpen === true);
    notify('externalBrowser', { url: target, keepOpen: keepOpen ? '1' : '0' });
  };
  sdk.openExternalBrowser = function(url) { sdk.externalBrowser(url); };
  sdk.openLink = function(url) {
    var target = webUrl(url);
    if (target) { notify('openLink', { url: target }); }
  };
  // The editor has no haptics.
  sdk.triggerHaptic = function(type) {};

  // Same keys in the same order as the device; the host pushes what it simulates into
  // window.__stashUnrealPreviewTelemetry, and values the preview cannot know are null.
  sdk.getTelemetry = function() {
    return new Promise(function(resolve, reject) {
      var host = window.__stashUnrealPreviewTelemetry;
      if (!host) { reject(new Error('Stash telemetry is not ready')); return; }
      if (firstTelemetryCallAt === null) { firstTelemetryCallAt = Date.now(); }
      var origin = null;
      var loadTime = null;
      try {
        origin = performance.timeOrigin ? Math.round(performance.timeOrigin) : null;
        var nav = performance.getEntriesByType('navigation')[0];
        if (nav && nav.loadEventEnd > 0) { loadTime = Math.round(nav.loadEventEnd); }
      } catch (e) {}
      resolve({
        schemaVersion: 1,
        platform: host.platform,
        hardware: { manufacturer: host.manufacturer, model: host.model, memoryBytes: null },
        os: { version: null, apiLevel: null },
        app: { id: null, version: null, build: null, targetSdkVersion: null },
        runtime: { sdkVersion: host.sdkVersion, webViewEngine: host.webViewEngine, webViewPackage: null, webViewVersion: null },
        presentation: {
          state: host.state,
          keyboardVisible: host.keyboardVisible,
          window: { width: host.windowWidth, height: host.windowHeight },
          card: { width: host.cardWidth, height: host.cardHeight },
          safeAreaInsets: { top: host.insetTop, right: host.insetRight, bottom: host.insetBottom, left: host.insetLeft },
          fold: { state: null, orientation: null, separating: null },
          orientationPreference: host.orientationPreference,
          portraitApplied: host.portraitApplied,
          multiWindow: host.multiWindow
        },
        power: { lowPowerMode: null, thermalState: null },
        timing: {
          firstCallAt: firstTelemetryCallAt,
          pageLoadStartedAt: origin,
          pageLoadedAt: (origin !== null && loadTime !== null) ? origin + loadTime : null,
          pageLoadTimeMs: loadTime
        }
      });
    });
  };

  try { window.close = function() { notify('close'); }; } catch (e) {}
})();
)JS");
	}
}
