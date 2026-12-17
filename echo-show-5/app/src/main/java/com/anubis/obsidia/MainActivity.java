package com.anubis.obsidia;

import android.Manifest;
import android.annotation.SuppressLint;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanRecord;
import android.bluetooth.le.ScanResult;
import android.bluetooth.le.ScanSettings;
import android.content.Context;
import android.content.pm.PackageManager;
import android.net.wifi.WifiManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelUuid;
import android.util.SparseArray;
import android.view.View;
import android.view.WindowManager;
import android.webkit.JavascriptInterface;
import android.webkit.PermissionRequest;
import android.webkit.WebChromeClient;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;

import androidx.appcompat.app.AppCompatActivity;
import androidx.core.app.ActivityCompat;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;

public class MainActivity extends AppCompatActivity {

    private WebView webView;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Map<String, BleEntry> bleMap = new ConcurrentHashMap<>();
    private BluetoothLeScanner bleScanner;
    private WifiManager wifiManager;

    private static class BleEntry {
        String label, tag, mac, col;
        int rssi;
        long lastMs;
    }

    @SuppressLint({"SetJavaScriptEnabled", "JavascriptInterface"})
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        enterImmersive();

        webView = new WebView(this);
        webView.setBackgroundColor(0xFF000000);
        WebSettings ws = webView.getSettings();
        ws.setJavaScriptEnabled(true);
        ws.setDomStorageEnabled(true);
        ws.setMediaPlaybackRequiresUserGesture(false);
        ws.setAllowFileAccessFromFileURLs(true);
        ws.setAllowUniversalAccessFromFileURLs(true);

        webView.addJavascriptInterface(new JsBridge(), "ObsidiaBridge");
        webView.setWebViewClient(new WebViewClient());
        webView.setWebChromeClient(new WebChromeClient() {
            @Override
            public void onPermissionRequest(final PermissionRequest request) {
                runOnUiThread(() -> request.grant(request.getResources()));
            }
        });

        setContentView(webView);
        webView.loadUrl("file:///android_asset/www/index.html");

        requestRuntimePerms();
        wifiManager = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
        startBleScan();
        schedulePushLoop();
    }

    private void enterImmersive() {
        getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                        | View.SYSTEM_UI_FLAG_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
        );
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) enterImmersive();
    }

    private void requestRuntimePerms() {
        String[] perms = new String[]{
                Manifest.permission.ACCESS_FINE_LOCATION,
                Manifest.permission.RECORD_AUDIO
        };
        ActivityCompat.requestPermissions(this, perms, 101);
    }

    @SuppressLint("MissingPermission")
    private void startBleScan() {
        try {
            BluetoothAdapter adapter = BluetoothAdapter.getDefaultAdapter();
            if (adapter == null || !adapter.isEnabled()) return;
            bleScanner = adapter.getBluetoothLeScanner();
            if (bleScanner == null) return;
            ScanSettings settings = new ScanSettings.Builder()
                    .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY)
                    .build();
            bleScanner.startScan(null, settings, bleCallback);
        } catch (Exception ignored) {}
    }

    private final ScanCallback bleCallback = new ScanCallback() {
        @Override
        public void onScanResult(int callbackType, ScanResult result) {
            if (result == null || result.getDevice() == null) return;
            String mac = result.getDevice().getAddress();
            int rssi = result.getRssi();
            ScanRecord rec = result.getScanRecord();
            String name = rec != null && rec.getDeviceName() != null ? rec.getDeviceName() : "";
            String lower = name.toLowerCase(Locale.US);

            String label = name.isEmpty() ? "BLE Device" : name;
            String tag = "BLE";
            String col = "#00f8ff";

            if (rec != null) {
                SparseArray<byte[]> mfg = rec.getManufacturerSpecificData();
                if (mfg != null) {
                    if (mfg.get(0x004C) != null) {
                        byte[] d = mfg.get(0x004C);
                        if (d.length >= 2 && d[0] == 0x12) {
                            label = "Apple AirTag"; tag = "AIRTAG"; col = "#ff143c";
                        }
                    } else if (mfg.get(0x09C8) != null) {
                        label = "Flock Safety Cam"; tag = "FLOCK LPR"; col = "#ffa800";
                    } else if (mfg.get(0x0757) != null) {
                        label = "Axon Bodycam"; tag = "AXON CAM"; col = "#00f8ff";
                    } else if (mfg.get(0x01AB) != null || mfg.get(0x0D53) != null) {
                        label = "Meta Ray-Ban"; tag = "META RB"; col = "#d444ff";
                    }
                }
                List<ParcelUuid> uuids = rec.getServiceUuids();
                if (uuids != null) {
                    for (ParcelUuid u : uuids) {
                        String s = u.toString().toUpperCase(Locale.US);
                        if (s.contains("FFFA")) { label = "Drone Remote ID"; tag = "DRONE RID"; col = "#00ff76"; }
                        else if (s.contains("FEED")) { label = "Tile Tracker"; tag = "TILE"; col = "#ffa800"; }
                        else if (s.contains("FD5A")) { label = "Samsung SmartTag"; tag = "SMARTTAG"; col = "#ffa800"; }
                        else if (s.contains("3081") || s.contains("3082") || s.contains("3083")) {
                            label = "Flipper Zero"; tag = "FLIPPER"; col = "#d444ff";
                        }
                    }
                }
            }
            if (lower.contains("flock") || lower.contains("fs ext")) {
                label = "Flock Safety Cam"; tag = "FLOCK LPR"; col = "#ffa800";
            } else if (lower.contains("axon") || lower.contains("taser")) {
                label = "Axon Bodycam"; tag = "AXON CAM"; col = "#00f8ff";
            } else if (lower.contains("ray-ban") || lower.contains("rb meta")) {
                label = "Meta Ray-Ban"; tag = "META RB"; col = "#d444ff";
            } else if (lower.contains("flipper")) {
                label = "Flipper Zero"; tag = "FLIPPER"; col = "#d444ff";
            }

            if (tag.equals("BLE") && rssi < -78) return;

            BleEntry e = new BleEntry();
            e.label = label; e.tag = tag; e.mac = mac; e.col = col;
            e.rssi = rssi; e.lastMs = System.currentTimeMillis();
            bleMap.put(mac, e);
        }
    };

    private void schedulePushLoop() {
        handler.postDelayed(new Runnable() {
            int tick = 0;
            @Override
            public void run() {
                pushBleToWeb();
                if ((tick++ % 3) == 0) pushWifiToWeb();
                handler.postDelayed(this, 2000);
            }
        }, 2000);
    }

    private void pushBleToWeb() {
        try {
            long now = System.currentTimeMillis();
            List<BleEntry> list = new ArrayList<>();
            for (BleEntry e : bleMap.values()) {
                if (now - e.lastMs < 25000) list.add(e);
            }
            Collections.sort(list, (a, b) -> Integer.compare(b.rssi, a.rssi));
            JSONArray arr = new JSONArray();
            for (int i = 0; i < Math.min(12, list.size()); i++) {
                BleEntry e = list.get(i);
                JSONObject o = new JSONObject();
                o.put("label", e.label);
                o.put("tag", e.tag);
                o.put("mac", e.mac);
                o.put("rssi", e.rssi);
                o.put("col", e.col);
                arr.put(o);
            }
            String js = "window.onNativeBle && window.onNativeBle(" + JSONObject.quote(arr.toString()) + ");";
            webView.evaluateJavascript(js, null);
        } catch (Exception ignored) {}
    }

    @SuppressLint("MissingPermission")
    private void pushWifiToWeb() {
        try {
            if (wifiManager == null) return;
            if (ActivityCompat.checkSelfPermission(this, Manifest.permission.ACCESS_FINE_LOCATION)
                    != PackageManager.PERMISSION_GRANTED) return;
            wifiManager.startScan();
            List<android.net.wifi.ScanResult> results = wifiManager.getScanResults();
            if (results == null) return;
            Collections.sort(results, (a, b) -> Integer.compare(b.level, a.level));
            JSONArray arr = new JSONArray();
            for (int i = 0; i < Math.min(12, results.size()); i++) {
                android.net.wifi.ScanResult r = results.get(i);
                if (r.SSID == null || r.SSID.isEmpty()) continue;
                String cap = r.capabilities != null ? r.capabilities.toUpperCase(Locale.US) : "";
                String auth = cap.contains("SAE") || cap.contains("WPA3") ? "WPA3"
                        : cap.contains("WPA") ? "WPA2"
                        : cap.contains("WEP") ? "WEP" : "OPEN";
                int ch = r.frequency >= 5000 ? (r.frequency - 5000) / 5 : (r.frequency - 2407) / 5;
                JSONObject o = new JSONObject();
                o.put("ssid", r.SSID);
                o.put("bssid", r.BSSID != null ? r.BSSID.toUpperCase(Locale.US) : "");
                o.put("ch", ch);
                o.put("rssi", r.level);
                o.put("auth", auth);
                arr.put(o);
            }
            String js = "window.onNativeWifi && window.onNativeWifi(" + JSONObject.quote(arr.toString()) + ");";
            webView.evaluateJavascript(js, null);
        } catch (Exception ignored) {}
    }

    public static class JsBridge {
        @JavascriptInterface
        public String platform() {
            return "echo-show-5-cronos";
        }
    }
}
