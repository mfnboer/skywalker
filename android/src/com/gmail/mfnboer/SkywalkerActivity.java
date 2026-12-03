// Copyright (C) 2023 Michel de Boer
// License: GPLv3

package com.gmail.mfnboer;

import com.gmail.mfnboer.ScreenUtils;
import com.gmail.mfnboer.VirtualKeyboardListener;

import com.gmail.mfnboer.FileUtils;
import com.gmail.mfnboer.NewMessageChecker;
import com.gmail.mfnboer.NewMessageNotifier;
import com.gmail.mfnboer.VideoTranscoder;

import org.qtproject.qt.android.QtNative;
import org.qtproject.qt.android.bindings.QtActivity;

import java.lang.String;
import java.util.ArrayList;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.accessibility.AccessibilityEvent;
import android.view.View;

import androidx.browser.customtabs.CustomTabsClient;
import androidx.browser.customtabs.CustomTabsIntent;

// For EdgeToEdge
import androidx.core.view.WindowCompat;

public class SkywalkerActivity extends QtActivity {
    private static final String LOGTAG = "SkywalkerActivity";
    private static final int MAX_TEXT_LEN = 32768;

    private static SkywalkerActivity sActivity = null;

    public static final String INTENT_ACTION_SHOW_NOTIFICATIONS = "com.gmail.mfnboer.skywalker.showNotifications";
    public static final String INTENT_ACTION_SHOW_DIRECT_MESSAGES = "com.gmail.mfnboer.skywalker.showDirectMessages";
    public static final String INTENT_EXTRA_DIRECT_MESSAGE = "com.gmail.mfnboer.skywalker.directMessage";

    public static native void emitSharedTextReceived(String text);
    public static native void emitSharedImageReceived(String uri, String text);
    public static native void emitSharedVideoReceived(String uri, String text);
    public static native void emitSharedDmTextReceived(String text);
    public static native void emitShowNotifications();
    public static native void emitShowDirectMessages();
    public static native void emitShowLink(String uri);

    private boolean mIsIntentPending = false;
    private boolean mIsReady = false;

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        sActivity = this;

        // HACK
        // Google Play dashboard often shows ANR issues with accessibility in the stacktrace.
        // Disable till we properly add accessibility.
        // Disable the Qt accessibility delegate after Qt sets it up
        View rootView = getWindow().getDecorView().getRootView();
        rootView.setImportantForAccessibility(
            View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS
        );

        // Enable EdgeToEdge mode, i.e. full screen.
        // Manual way, not needed anymore: WindowCompat.setDecorFitsSystemWindows(getWindow(), false);
        // Since Qt6.11.1 EdgeToEdge should only be enabled on Android15 and higher, otherwise
        // the screen get shifted down by some margin??
        // In Qt6.10 EdgeToEdge had to be enabled on all versions.
        if (ScreenUtils.mustEnableEdgeToEdge())
            WindowCompat.enableEdgeToEdge(getWindow());

        Log.d(LOGTAG, "onCreate");
        ScreenUtils.init(this);
        VirtualKeyboardListener.init(this);

        Intent intent = getIntent();
        if (intent == null)
            return;

        String action = intent.getAction();
        if (action == null)
            return;

        Log.d(LOGTAG, "Intent action: " + action + " type:" + intent.getType());

        // This should not be needed, but it looks like on some phones, the
        // intent is not kept.
        setIntent(intent);

        // App is starting up and not ready to receive intents.
        mIsIntentPending = true;
    }

    @Override
    public void onStart() {
        Log.d(LOGTAG, "onStart");
        super.onStart();

        // WORK AROUND:
        // In Qt6.11.1 the system bars disappear after starting the content chooser.
        // This will show them again.
        ScreenUtils.showSystemBars();

        NewMessageChecker.stopChecker();
        NewMessageNotifier.clearNotifications();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);

        // WORK AROUND:
        // In Qt6.11.1 the system bars disappear after starting the content chooser.
        // This will show them again.
        if (hasFocus)
            ScreenUtils.showSystemBars();
    }

    @Override
    public boolean dispatchPopulateAccessibilityEvent(AccessibilityEvent event) {
        // HACK
        return false; // suppress all accessibility events
    }

    @Override
    public void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        Log.d(LOGTAG, "onNewIntent");

        if (intent == null)
            return;

        Log.d(LOGTAG, "Intent action: " + intent.getAction() + ", type: " + intent.getType() + ", ready: " + mIsReady);
        setIntent(intent);

        if (mIsReady)
            handleIntent();
        else
            mIsIntentPending = true;
    }

    public void handlePendingIntent() {
        Log.d(LOGTAG, "handlePendingIntent");
        mIsReady = true;

        if (mIsIntentPending) {
            mIsIntentPending = false;
            handleIntent();
        }
    }

    private void handleIntent() {
        Log.d(LOGTAG, "handleIntent");
        Intent intent = getIntent();
        String action = intent.getAction();

        if (action == null) {
            Log.w(LOGTAG, "NULL action");
            return;
        }

        if (action.equals(Intent.ACTION_SEND))
            handleActionSend(intent);
        else if (action.equals(Intent.ACTION_SEND_MULTIPLE))
            handleActionSendMultiple(intent);
        else if (action.equals(INTENT_ACTION_SHOW_NOTIFICATIONS))
            handleActionShowNotifications(intent);
        else if (action.equals(INTENT_ACTION_SHOW_DIRECT_MESSAGES))
            handleActionShowDirectMessages(intent);
        else if (action.equals(Intent.ACTION_VIEW))
            handleActionShowLink(intent);
        else
            Log.d(LOGTAG, "Unsupported intent action: " + intent.getAction());
    }

    private void handleActionShowNotifications(Intent intent) {
        Log.d(LOGTAG, "Handle SHOW_NOTIFICATIONS");
        emitShowNotifications();
    }

    private void handleActionShowDirectMessages(Intent intent) {
        Log.d(LOGTAG, "Handle SHOW_DIRECT_MESSAGES");
        emitShowDirectMessages();
    }

    private void handleActionShowLink(Intent intent) {
        Log.d(LOGTAG, "Handle SHOW_LINK");

        Uri uri = intent.getData();
        if (uri == null) {
            Log.d(LOGTAG, "Empty uri received");
            return;
        }

        Log.d(LOGTAG, "Link: " + uri);
        emitShowLink(uri.toString());
    }

    private String getMimeType(Intent intent) {
        String type = intent.getType();
        Log.d(LOGTAG, "Intent type: " + type);

        if (type != null && !type.startsWith("*"))
            return type;

        String text = intent.getStringExtra(Intent.EXTRA_TEXT);

        if (text != null)
            return "text/plain";

        Uri uri = (Uri)intent.getParcelableExtra(Intent.EXTRA_STREAM);
        return getContentResolver().getType(uri);
    }

    private void handleActionSend(Intent intent) {
        Log.d(LOGTAG, "Handle ACTION_SEND, DM: " + intent.getBooleanExtra(INTENT_EXTRA_DIRECT_MESSAGE, false));

        String type = getMimeType(intent);
        Log.d(LOGTAG, "Mime type: " + type);

        if (intent.getType().equals("text/plain")) {
            handleSharedText(intent);
            return;
        }

        if (intent.getType().startsWith("image/")) {
            handleSharedImage(intent);
            return;
        }

        if (intent.getType().startsWith("video/")) {
            handleSharedVideo(intent);
            return;
        }

        Log.d(LOGTAG, "Unsupported intent type: " + intent.getType());
    }

    private void handleActionSendMultiple(Intent intent) {
        ArrayList<Uri> uris = intent.getParcelableArrayListExtra(Intent.EXTRA_STREAM);
        Log.d(LOGTAG, "Handle ACTION_SEND_MULTIPLE: " + uris.size());

        for (Uri uri : uris) {
            if (uri == null)
                continue;

            String mimeType = getContentResolver().getType(uri);
            Log.d(LOGTAG, "URI: " + uri + " mimetype: " + mimeType);

            if (mimeType.startsWith("image/"))
                emitSharedImageReceived(uri.toString(), "");
            else
                Log.w(LOGTAG, "Got non-image uri: " + uri + "mimetype: " + mimeType);
        }
    }

    private void handleSharedText(Intent intent) {
        String sharedText = intent.getStringExtra(Intent.EXTRA_TEXT);

        if (sharedText == null) {
            Log.d(LOGTAG, "Empty text received");
            return;
        }

        if (sharedText.length() > MAX_TEXT_LEN)
            sharedText = sharedText.substring(0, MAX_TEXT_LEN);

        Log.d(LOGTAG, "Shared text: " + sharedText);

        if (intent.getBooleanExtra(INTENT_EXTRA_DIRECT_MESSAGE, false))
            emitSharedDmTextReceived(sharedText);
        else
            emitSharedTextReceived(sharedText);
    }

    private void handleSharedImage(Intent intent) {
        Uri uri = (Uri)intent.getParcelableExtra(Intent.EXTRA_STREAM);

        if (uri == null) {
            Log.d(LOGTAG, "Empty image uri received");
            return;
        }

        String text = intent.getStringExtra(Intent.EXTRA_TEXT);

        if (text == null)
            text = "";

        if (text.length() > MAX_TEXT_LEN)
            text = text.substring(0, MAX_TEXT_LEN);

        String uriString = uri.toString();
        Log.d(LOGTAG, "Shared image: " + uriString);
        Log.d(LOGTAG, "Extra text  : " + text);
        emitSharedImageReceived(uriString, text);
    }

    private void handleSharedVideo(Intent intent) {
        Uri uri = (Uri)intent.getParcelableExtra(Intent.EXTRA_STREAM);

        if (uri == null) {
            Log.d(LOGTAG, "Empty video uri received");
            return;
        }

        String text = intent.getStringExtra(Intent.EXTRA_TEXT);

        if (text == null)
            text = "";

        if (text.length() > MAX_TEXT_LEN)
            text = text.substring(0, MAX_TEXT_LEN);

        String uriString = uri.toString();
        Log.d(LOGTAG, "Shared video: " + uriString);
        Log.d(LOGTAG, "Extra text  : " + text);
        emitSharedVideoReceived(uriString, text);
    }



    // Avoid the app to close when the user presses the back button.
    public void goToBack() {
        Log.d(LOGTAG, "Moving task to back");
        moveTaskToBack(true);
    }

    public boolean transcodeVideo(String inputFilePath, String outputFilePath, int height, int startMs, int endMs, boolean removeAudio) {
        // On older versions the media3 library throws java.lang.NoClassDefFoundError: Failed resolution of: Landroid/media/metrics/LogSessionId;
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.S)
            return false;

        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                VideoTranscoder.transcodeVideo(inputFilePath, outputFilePath, height, startMs, endMs, removeAudio);
            }
        });

        return true;
    }

    public static SkywalkerActivity getInstance() {
        return sActivity;
    }

    public void startContentChooser(Intent intent, String title) {
        startActivity(Intent.createChooser(intent, title));
    }

    public boolean openLinkInApp(String uriString, boolean forceBrowser) {
        Log.d(LOGTAG, "Open in-app: " + uriString + " forceBrowser: " + forceBrowser);
        Uri uri = Uri.parse(uriString);
        CustomTabsIntent.Builder builder = new CustomTabsIntent.Builder();
        CustomTabsIntent customTabsIntent = builder.build();

        // Pick a browser that supports Custom Tabs (Chrome, Firefox, Samsung, ...)
        // This will force the browser to open the link and not trigger intent-filters
        // of Skywalker.
        if (forceBrowser) {
            String packageName = CustomTabsClient.getPackageName(this, null);

            if (packageName != null) {
                Log.d(LOGTAG, "Package name: " + packageName);
                customTabsIntent.intent.setPackage(packageName);
            } else {
                Log.d(LOGTAG, "No package name found");
            }
        }

        try {
            customTabsIntent.launchUrl(this, uri);
        } catch (ActivityNotFoundException e) {
            Log.w(LOGTAG, "No Custom Tabs browser available: " + e);
            return false;
        }

        return true;
    }

}
