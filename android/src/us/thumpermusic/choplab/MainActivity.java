package us.thumpermusic.choplab;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.os.Build;
import android.util.Base64;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.webkit.JavascriptInterface;
import android.webkit.PermissionRequest;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebResourceResponse;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.Toast;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.io.OutputStream;

public class MainActivity extends Activity {
    static final String HOST = "choplab.app.local";
    static final int REQ_FILE = 1, REQ_SAVE = 2, REQ_MIC = 3;
    WebView web;
    ValueCallback<Uri[]> fileCb;
    PermissionRequest pendingPerm;
    ByteArrayOutputStream saveBuf;
    // Handheld mode (2.3): while the web app's handheld layout is on, controller keys go to it as Android keycodes
    volatile boolean handheld = false;
    boolean sawTriggerKeys = false, sawDpadKeys = false, l2Down = false, r2Down = false;
    int hatX = 0, hatY = 0;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().setStatusBarColor(Color.parseColor("#0A0B0D"));
        getWindow().setNavigationBarColor(Color.parseColor("#0A0B0D"));
        web = new WebView(this);
        web.setBackgroundColor(Color.parseColor("#0E0F12"));
        WebSettings s = web.getSettings();
        s.setJavaScriptEnabled(true);
        s.setDomStorageEnabled(true);
        s.setMediaPlaybackRequiresUserGesture(false);
        s.setAllowFileAccess(false);
        s.setLoadWithOverviewMode(true);
        s.setUseWideViewPort(true);
        web.addJavascriptInterface(new Bridge(), "ChopLabAndroid");
        web.setWebViewClient(new WebViewClient() {
            @Override public WebResourceResponse shouldInterceptRequest(WebView v, WebResourceRequest r) {
                Uri u = r.getUrl();
                if (!HOST.equals(u.getHost())) return null;
                String path = u.getPath();
                if (path == null || path.equals("/")) path = "/index.html";
                try {
                    InputStream in = getAssets().open(path.substring(1));
                    String mime = path.endsWith(".html") ? "text/html" : path.endsWith(".js") ? "text/javascript" : path.endsWith(".png") ? "image/png" : "application/octet-stream";
                    return new WebResourceResponse(mime, "utf-8", in);
                } catch (Exception e) { return null; }
            }
            @Override public boolean shouldOverrideUrlLoading(WebView v, String url) {
                Uri u = Uri.parse(url);
                if (HOST.equals(u.getHost())) return false;
                try { startActivity(new Intent(Intent.ACTION_VIEW, u)); } catch (Exception e) {}
                return true;
            }
        });
        web.setWebChromeClient(new WebChromeClient() {
            @Override public boolean onShowFileChooser(WebView v, ValueCallback<Uri[]> cb, FileChooserParams p) {
                if (fileCb != null) fileCb.onReceiveValue(null);
                fileCb = cb;
                Intent i = new Intent(Intent.ACTION_GET_CONTENT);
                i.addCategory(Intent.CATEGORY_OPENABLE);
                i.setType("*/*");
                i.putExtra(Intent.EXTRA_MIME_TYPES, new String[]{"audio/*", "video/*", "image/*"});
                i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, p.getMode() == FileChooserParams.MODE_OPEN_MULTIPLE);
                try { startActivityForResult(Intent.createChooser(i, "Choose audio"), REQ_FILE); }
                catch (Exception e) { fileCb = null; return false; }
                return true;
            }
            @Override public void onPermissionRequest(final PermissionRequest req) {
                runOnUiThread(new Runnable() { public void run() {
                    if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED) {
                        req.grant(new String[]{PermissionRequest.RESOURCE_AUDIO_CAPTURE});
                    } else {
                        pendingPerm = req;
                        requestPermissions(new String[]{Manifest.permission.RECORD_AUDIO}, REQ_MIC);
                    }
                }});
            }
        });
        setContentView(web);
        if (b != null) web.restoreState(b); else web.loadUrl("https://" + HOST + "/index.html#find");
    }

    static boolean fromController(KeyEvent e) {
        int s = e.getSource();
        return (s & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD || (s & InputDevice.SOURCE_DPAD) == InputDevice.SOURCE_DPAD
            || (s & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
    }
    static boolean isControllerKey(int c) {
        return (c >= KeyEvent.KEYCODE_DPAD_UP && c <= KeyEvent.KEYCODE_DPAD_RIGHT) || KeyEvent.isGamepadButton(c);
    }
    void sendKey(int code, boolean down, boolean repeat) {
        web.evaluateJavascript("window.__hhKey&&__hhKey(" + code + "," + down + "," + repeat + ")", null);
    }
    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        int c = e.getKeyCode();
        boolean ctl = isControllerKey(c) || (c == KeyEvent.KEYCODE_BACK && fromController(e));
        if (handheld && ctl) {
            if (c == KeyEvent.KEYCODE_BUTTON_L2 || c == KeyEvent.KEYCODE_BUTTON_R2) sawTriggerKeys = true;
            if (c >= KeyEvent.KEYCODE_DPAD_UP && c <= KeyEvent.KEYCODE_DPAD_RIGHT) sawDpadKeys = true;
            if (e.getAction() == KeyEvent.ACTION_DOWN) sendKey(c, true, e.getRepeatCount() > 0);
            else if (e.getAction() == KeyEvent.ACTION_UP) sendKey(c, false, false);
            return true;
        }
        return super.dispatchKeyEvent(e);
    }
    // Some controllers report L2/R2 as analog triggers and the D-pad as a hat: turn those into the same keys
    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (handheld && (e.getSource() & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK && e.getAction() == MotionEvent.ACTION_MOVE) {
            if (!sawTriggerKeys) {
                float l = Math.max(e.getAxisValue(MotionEvent.AXIS_LTRIGGER), e.getAxisValue(MotionEvent.AXIS_BRAKE));
                float r = Math.max(e.getAxisValue(MotionEvent.AXIS_RTRIGGER), e.getAxisValue(MotionEvent.AXIS_GAS));
                if (!l2Down && l > 0.5f) { l2Down = true; sendKey(KeyEvent.KEYCODE_BUTTON_L2, true, false); }
                else if (l2Down && l < 0.3f) { l2Down = false; sendKey(KeyEvent.KEYCODE_BUTTON_L2, false, false); }
                if (!r2Down && r > 0.5f) { r2Down = true; sendKey(KeyEvent.KEYCODE_BUTTON_R2, true, false); }
                else if (r2Down && r < 0.3f) { r2Down = false; sendKey(KeyEvent.KEYCODE_BUTTON_R2, false, false); }
            }
            if (!sawDpadKeys) {
                int x = Math.round(e.getAxisValue(MotionEvent.AXIS_HAT_X)), y = Math.round(e.getAxisValue(MotionEvent.AXIS_HAT_Y));
                if (x != hatX) {
                    if (hatX != 0) sendKey(hatX < 0 ? KeyEvent.KEYCODE_DPAD_LEFT : KeyEvent.KEYCODE_DPAD_RIGHT, false, false);
                    if (x != 0) sendKey(x < 0 ? KeyEvent.KEYCODE_DPAD_LEFT : KeyEvent.KEYCODE_DPAD_RIGHT, true, false);
                    hatX = x;
                }
                if (y != hatY) {
                    if (hatY != 0) sendKey(hatY < 0 ? KeyEvent.KEYCODE_DPAD_UP : KeyEvent.KEYCODE_DPAD_DOWN, false, false);
                    if (y != 0) sendKey(y < 0 ? KeyEvent.KEYCODE_DPAD_UP : KeyEvent.KEYCODE_DPAD_DOWN, true, false);
                    hatY = y;
                }
            }
            return true;
        }
        return super.dispatchGenericMotionEvent(e);
    }
    // A built-in controller (handhelds like the ANBERNIC RG Rotate), not a Bluetooth pad that comes and goes
    boolean builtInController() {
        String m = (Build.MANUFACTURER + " " + Build.MODEL + " " + Build.DEVICE).toLowerCase();
        if (m.contains("anbernic") || m.contains("rotate") || m.contains("retroid")) return true;
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (d == null || d.isVirtual()) continue;
            if ((d.getSources() & InputDevice.SOURCE_GAMEPAD) != InputDevice.SOURCE_GAMEPAD) continue;
            if (Build.VERSION.SDK_INT < 29 || !d.isExternal()) return true;
        }
        return false;
    }
    @Override protected void onSaveInstanceState(Bundle o) { super.onSaveInstanceState(o); web.saveState(o); }

    @Override public void onBackPressed() { if (web.canGoBack()) web.goBack(); else super.onBackPressed(); }

    @Override public void onRequestPermissionsResult(int code, String[] perms, int[] res) {
        if (code == REQ_MIC && pendingPerm != null) {
            if (res.length > 0 && res[0] == PackageManager.PERMISSION_GRANTED) pendingPerm.grant(new String[]{PermissionRequest.RESOURCE_AUDIO_CAPTURE});
            else pendingPerm.deny();
            pendingPerm = null;
        }
    }

    @Override protected void onActivityResult(int code, int result, Intent data) {
        if (code == REQ_FILE) {
            Uri[] out = null;
            if (result == RESULT_OK && data != null) {
                if (data.getClipData() != null) {
                    int n = data.getClipData().getItemCount();
                    out = new Uri[n];
                    for (int i = 0; i < n; i++) out[i] = data.getClipData().getItemAt(i).getUri();
                } else if (data.getData() != null) out = new Uri[]{data.getData()};
            }
            if (fileCb != null) fileCb.onReceiveValue(out);
            fileCb = null;
        } else if (code == REQ_SAVE) {
            if (result == RESULT_OK && data != null && data.getData() != null && saveBuf != null) {
                try {
                    OutputStream os = getContentResolver().openOutputStream(data.getData());
                    saveBuf.writeTo(os);
                    os.close();
                    Toast.makeText(this, "Saved", Toast.LENGTH_SHORT).show();
                } catch (Exception e) {
                    Toast.makeText(this, "Save failed: " + e.getMessage(), Toast.LENGTH_LONG).show();
                }
            }
            saveBuf = null;
        }
    }

    class Bridge {
        String name, mime;
        @JavascriptInterface public boolean hasGamepad() { return builtInController(); }
        @JavascriptInterface public void setHandheld(boolean on) { handheld = on; }
        @JavascriptInterface public boolean begin(String n, String m) { name = n; mime = m; saveBuf = new ByteArrayOutputStream(); return true; }
        @JavascriptInterface public void chunk(String b64) { if (saveBuf != null) { byte[] d = Base64.decode(b64, Base64.DEFAULT); saveBuf.write(d, 0, d.length); } }
        @JavascriptInterface public void end() {
            runOnUiThread(new Runnable() { public void run() {
                Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
                i.addCategory(Intent.CATEGORY_OPENABLE);
                i.setType(mime);
                i.putExtra(Intent.EXTRA_TITLE, name);
                try { startActivityForResult(i, REQ_SAVE); }
                catch (Exception e) { Toast.makeText(MainActivity.this, "No file picker available", Toast.LENGTH_LONG).show(); }
            }});
        }
    }
}
