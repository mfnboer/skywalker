// Copyright (C) 2026 Michel de Boer
// License: GPLv3

package com.gmail.mfnboer;

import com.gmail.mfnboer.SkywalkerApplication;

import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.webkit.CookieManager;
import android.webkit.WebStorage;
import android.webkit.WebView;

public class WebUtils {
    private static final String LOGTAG = "WebUtils";

    public static void clearAllWebViewData() {
        Log.d(LOGTAG, "Clear all WebView data");
        Context context = SkywalkerApplication.getContext();

        if (context == null) {
            Log.w(LOGTAG, "No context");
            return;
        }

        new Handler(Looper.getMainLooper()).post(new Runnable() {
                @Override
                public void run() {
                    // 1. Wipe HTTP disk & memory cache via a temporary WebView
                    WebView tempWebView = new WebView(context.getApplicationContext());
                    tempWebView.clearCache(true);
                    tempWebView.destroy();

                    // 2. Wipe localStorage, IndexedDB, and Service Workers
                    WebStorage.getInstance().deleteAllData();

                    // 3. Wipe all cookies
                    CookieManager.getInstance().removeAllCookies(null);
                    CookieManager.getInstance().flush();
                    Log.d(LOGTAG, "WebView data deleted");
                }
            });
        }
}
