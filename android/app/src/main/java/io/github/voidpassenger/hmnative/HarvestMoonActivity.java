/*
 * HarvestMoonActivity — the game on Android: SDL's activity (SDL3 and the
 * game, libmain.so: native/), plus a second screen when the device has one
 * (the AYN Thor's lower screen, or any other display) for the inventory
 * and pause menus drawn by the game (native/second.c).
 *
 * The second screen is a Presentation on the other display. Controls
 * received there are passed to SDL so the game responds on either display.
 */
package io.github.voidpassenger.hmnative;

import android.content.Context;
import android.content.Intent;
import android.hardware.display.DisplayManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.Display;
import android.app.UiModeManager;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.view.InputDevice;
import android.view.KeyEvent;

import org.libsdl.app.SDLActivity;

public class HarvestMoonActivity extends SDLActivity {
    // Called on the native update worker. Keep the response in UTF-8 bytes.
    public byte[] releaseInfo(String address) {
        javax.net.ssl.HttpsURLConnection connection = null;
        try {
            connection = (javax.net.ssl.HttpsURLConnection) new java.net.URL(address).openConnection();
            connection.setConnectTimeout(3000);
            connection.setReadTimeout(4000);
            connection.setRequestProperty("User-Agent", "HarvestMoonNative");
            if (connection.getResponseCode() != 200) return null;
            try (java.io.InputStream stream = connection.getInputStream();
                 java.io.ByteArrayOutputStream result = new java.io.ByteArrayOutputStream()) {
                byte[] chunk = new byte[8192];
                int count;
                while ((count = stream.read(chunk)) != -1) {
                    if (result.size() + count >= 256 * 1024) return null;
                    result.write(chunk, 0, count);
                }
                return result.toByteArray();
            }
        } catch (java.io.IOException | SecurityException ignored) {
            return null;
        } finally {
            if (connection != null) connection.disconnect();
        }
    }

    private static final String TAG = "HarvestMoon";
    private static volatile HarvestMoonActivity sSelf;

    public int tvCapabilities() {
        PackageManager pm = getPackageManager();
        UiModeManager mode = getSystemService(UiModeManager.class);
        boolean tv = (mode != null && mode.getCurrentModeType() == Configuration.UI_MODE_TYPE_TELEVISION)
                || pm.hasSystemFeature(PackageManager.FEATURE_LEANBACK)
                || pm.hasSystemFeature(PackageManager.FEATURE_TELEVISION);
        return tv ? (pm.hasSystemFeature(PackageManager.FEATURE_TOUCHSCREEN) ? 3 : 1) : 0;
    }

    // SDL also lists D-pad remotes with a centre key as gamepads. Use the
    // same test when enumerating controllers and forwarding remote keys.
    private static boolean remoteDevice(InputDevice device) {
        if (device == null) return true;
        if (device.supportsSource(InputDevice.SOURCE_JOYSTICK)) return false;
        if (!device.supportsSource(InputDevice.SOURCE_GAMEPAD)) return true;
        boolean[] buttons = device.hasKeys(KeyEvent.KEYCODE_BUTTON_A, KeyEvent.KEYCODE_BUTTON_X,
                KeyEvent.KEYCODE_BUTTON_Y, KeyEvent.KEYCODE_BUTTON_L1, KeyEvent.KEYCODE_BUTTON_R1);
        for (boolean key : buttons) if (key) return false;
        return true;
    }

    public boolean tvRemoteNamed(String name) {
        boolean remote = false;
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice device = InputDevice.getDevice(id);
            if (device == null || !device.getName().equals(name)) continue;
            if (!remoteDevice(device)) return false;
            remote = true;
        }
        return remote;
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        int key = event.getKeyCode();
        if ((key == KeyEvent.KEYCODE_DPAD_CENTER || key == KeyEvent.KEYCODE_ENTER || key == KeyEvent.KEYCODE_BACK ||
                key == KeyEvent.KEYCODE_CHANNEL_UP || key == KeyEvent.KEYCODE_CHANNEL_DOWN ||
                (key >= KeyEvent.KEYCODE_DPAD_UP && key <= KeyEvent.KEYCODE_DPAD_RIGHT))
                && sSelf != null && tvCapabilities() != 0) {
            InputDevice device = event.getDevice();
            if (remoteDevice(device)) {
                // Give SDL keyboard events even for remotes reported as a D-pad.
                if (key == KeyEvent.KEYCODE_DPAD_CENTER) key = KeyEvent.KEYCODE_ENTER;
                if (key == KeyEvent.KEYCODE_CHANNEL_UP) key = KeyEvent.KEYCODE_PAGE_DOWN;
                if (key == KeyEvent.KEYCODE_CHANNEL_DOWN) key = KeyEvent.KEYCODE_PAGE_UP;
                if (event.getAction() == KeyEvent.ACTION_DOWN) {
                    if (event.getRepeatCount() == 0) onNativeKeyDown(key);
                    return true;
                }
                if (event.getAction() == KeyEvent.ACTION_UP) {
                    onNativeKeyUp(key);
                    return true;
                }
            }
        }
        return super.dispatchKeyEvent(event);
    }
    private static volatile boolean sWanted = true;      /* the option: Controls > Touch > Second screen */

    private DisplayManager mDisplays;
    private volatile SecondScreen mSecond;
    private final DisplayManager.DisplayListener mListener = new DisplayManager.DisplayListener() {
        @Override public void onDisplayAdded(int id) { updateSecond(); }
        @Override public void onDisplayRemoved(int id) { updateSecond(); }
        @Override public void onDisplayChanged(int id) { updateSecond(); }
    };

    // SDL's Android save picker omits the suggested filename.
    @Override
    public void startActivityForResult(Intent intent, int requestCode) {
        if (Intent.ACTION_CREATE_DOCUMENT.equals(intent.getAction()) && !intent.hasExtra(Intent.EXTRA_TITLE)) {
            intent.putExtra(Intent.EXTRA_TITLE, "HarvestMoon-backup.srm");
        }
        super.startActivityForResult(intent, requestCode);
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL3", "main" };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        sSelf = this;
        mDisplays = (DisplayManager) getSystemService(Context.DISPLAY_SERVICE);
        if (mDisplays != null) mDisplays.registerDisplayListener(mListener, new Handler(Looper.getMainLooper()));
    }

    @Override
    protected void onResume() {
        super.onResume();
        updateSecond();
    }

    @Override
    protected void onDestroy() {
        if (mDisplays != null) mDisplays.unregisterDisplayListener(mListener);
        closeSecond();
        sSelf = null;
        super.onDestroy();
    }

    /* the display that is not ours: a presentation display first, else any
     * other real one (not a private or virtual one, such as a recording) */
    private Display otherDisplay() {
        if (mDisplays == null) return null;
        Display mine = getWindowManager().getDefaultDisplay();
        int me = mine != null ? mine.getDisplayId() : Display.DEFAULT_DISPLAY;
        for (Display d : mDisplays.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION))
            if (d.getDisplayId() != me && d.isValid()) return d;
        for (Display d : mDisplays.getDisplays())
            if (d.getDisplayId() != me && d.isValid() && (d.getFlags() & Display.FLAG_PRIVATE) == 0) return d;
        return null;
    }

    private void updateSecond() {
        if (isFinishing()) return;
        Display other = otherDisplay();
        try {
            nativeSecondAvailable(other != null);      /* the option shows only then */
        } catch (UnsatisfiedLinkError e) {
            /* the game's library is not loaded (yet) */
        }
        Display d = sWanted ? other : null;
        if (mSecond != null && (d == null || mSecond.getDisplay().getDisplayId() != d.getDisplayId())) closeSecond();
        if (d != null && mSecond == null) {
            try {
                SecondScreen s = new SecondScreen(this, d);
                s.show();
                mSecond = s;
            } catch (RuntimeException e) {          /* WindowManager.InvalidDisplayException among them */
                Log.w(TAG, "no second screen on display " + d.getDisplayId(), e);
                mSecond = null;
            }
        }
        try {
            nativeSecondShown(mSecond != null);
        } catch (UnsatisfiedLinkError e) {
            /* the game's library is not loaded (yet) */
        }
    }

    private void closeSecond() {
        if (mSecond == null) return;
        try { mSecond.dismiss(); } catch (RuntimeException e) { /* gone already */ }
        mSecond = null;
    }

    /* ── called by the game (native/second.c), on its own thread ── */
    public static void secondEnable(boolean on) {
        sWanted = on;
        final HarvestMoonActivity a = sSelf;
        if (a != null) a.runOnUiThread(new Runnable() { @Override public void run() { a.updateSecond(); } });
    }

    public static void secondFrame(int[] pixels, int width, int height) {
        HarvestMoonActivity a = sSelf;
        SecondScreen s = a != null ? a.mSecond : null;
        if (s != null) s.frame(pixels, width, height);
    }

    /* ── the game's side ── */
    static native void nativeSecondTouch(int action, int id, int x, int y);
    static native void nativeSecondSize(int width, int height);
    static native void nativeSecondShown(boolean on);
    static native void nativeSecondAvailable(boolean on);
}
