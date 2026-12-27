package com.bloodedvr.launcher;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.content.Intent;
import android.media.MediaPlayer;

import java.io.File;
import java.io.IOException;
import android.os.Bundle;
import android.webkit.JavascriptInterface;
import android.webkit.WebResourceRequest;
import android.webkit.WebView;
import android.webkit.WebViewClient;

public final class MainActivity extends Activity {
    private static final String PAGE = "file:///android_asset/index.html";

    private WebView page;
    private Launcher launcher;
    private MediaPlayer sound;
    private MediaPlayer previewPlayer;
    private String previewId = "";

    @SuppressLint("SetJavaScriptEnabled")
    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        page = new WebView(this);
        page.setBackgroundColor(getColor(R.color.background));
        page.getSettings().setJavaScriptEnabled(true);
        page.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                return true;
            }
        });
        launcher = new Launcher(getApplicationContext(), state -> runOnUiThread(() -> {
            if (page != null) page.evaluateJavascript("show(" + state + ")", null);
        }));
        page.addJavascriptInterface(new Buttons(), "Native");
        setContentView(page);
        page.loadUrl(PAGE);
    }

    @Override
    protected void onDestroy() {
        stopSound();
        stopCatalogPreview();
        page.destroy();
        page = null;
        super.onDestroy();
    }

    private void playSound() {
        stopSound();
        sound = MediaPlayer.create(this, R.raw.loading);
        if (sound == null) return;
        sound.setOnCompletionListener(player -> stopSound());
        sound.start();
    }

    private void stopSound() {
        if (sound != null) sound.release();
        sound = null;
    }

    private void playCatalogPreview(File file, String id) {
        stopCatalogPreviewPlayer();
        MediaPlayer player = new MediaPlayer();
        previewPlayer = player;
        previewId = id;
        player.setOnPreparedListener(prepared -> {
            if (previewPlayer == prepared) prepared.start();
            else prepared.release();
        });
        player.setOnCompletionListener(completed -> finishCatalogPreview(completed));
        player.setOnErrorListener((failed, what, extra) -> {
            launcher.note("Could not play this audio preview");
            finishCatalogPreview(failed);
            return true;
        });
        try {
            player.setDataSource(file.getAbsolutePath());
            player.prepareAsync();
        } catch (IOException | IllegalStateException failure) {
            launcher.note("Could not open audio preview: " + failure.getMessage());
            finishCatalogPreview(player);
        }
    }

    private void finishCatalogPreview(MediaPlayer player) {
        if (previewPlayer != player) return;
        String finished = previewId;
        previewPlayer = null;
        previewId = "";
        player.setOnPreparedListener(null);
        player.setOnCompletionListener(null);
        player.setOnErrorListener(null);
        player.release();
        if (finished != null && !finished.isEmpty()) launcher.previewFinished(finished);
        File folder = new File(getCacheDir(), "bluestar-preview");
        Files.clear(folder);
    }

    private void stopCatalogPreviewPlayer() {
        MediaPlayer player = previewPlayer;
        if (player == null) return;
        previewPlayer = null;
        String stopped = previewId;
        previewId = "";
        player.setOnPreparedListener(null);
        player.setOnCompletionListener(null);
        player.setOnErrorListener(null);
        try { if (player.isPlaying()) player.stop(); } catch (IllegalStateException ignored) { }
        player.release();
        if (launcher != null && stopped != null && !stopped.isEmpty()) launcher.previewFinished(stopped);
    }

    private void stopCatalogPreview() {
        stopCatalogPreviewPlayer();
        Files.clear(new File(getCacheDir(), "bluestar-preview"));
    }

    private void play() {
        Intent intent = getPackageManager().getLaunchIntentForPackage(Script.GAME);
        if (intent == null) launcher.note("Animal Company is not installed");
        else startActivity(intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
    }

    private final class Buttons {
        @JavascriptInterface
        public void ready() {
            runOnUiThread(MainActivity.this::playSound);
            launcher.refresh();
        }

        @JavascriptInterface
        public void refresh() {
            launcher.refresh();
        }

        @JavascriptInterface
        public void patch() {
            launcher.patch();
        }

        @JavascriptInterface
        public void unpatch() {
            launcher.unpatch();
        }

        @JavascriptInterface
        public void sounds() {
            launcher.importSounds();
        }

        @JavascriptInterface
        public void inventions() {
            launcher.refreshInventions();
        }

        @JavascriptInterface
        public void moreInventions() {
            launcher.moreInventions();
        }

        @JavascriptInterface
        public void downloadInvention(String id) {
            launcher.downloadInvention(id);
        }

        @JavascriptInterface
        public void catalogSounds() {
            launcher.refreshCatalogSounds();
        }

        @JavascriptInterface
        public void downloadSound(String id) {
            launcher.downloadCatalogSound(id);
        }

        @JavascriptInterface
        public void previewSound(String id) {
            runOnUiThread(() -> {
                stopCatalogPreview();
                launcher.previewCatalogSound(id, file -> runOnUiThread(() -> playCatalogPreview(file, id)));
            });
        }

        @JavascriptInterface
        public void stopPreview() {
            runOnUiThread(MainActivity.this::stopCatalogPreview);
        }

        @JavascriptInterface
        public void play() {
            runOnUiThread(MainActivity.this::play);
        }
    }
}
