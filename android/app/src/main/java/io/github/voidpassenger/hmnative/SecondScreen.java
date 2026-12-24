/*
 * The game's secondary menu, scaled with the selected picture mode. Touches are sent
 * back in the coordinates of the menu drawn on this display.
 */
package io.github.voidpassenger.hmnative;

import android.app.Activity;
import android.app.Presentation;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.os.Build;
import android.os.Bundle;
import android.view.Display;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLControllerManager;

class SecondScreen extends Presentation {
    private final Activity mOwner;
    private MenuView mView;

    SecondScreen(Activity owner, Display display) {
        super(owner, display);
        mOwner = owner;
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Window w = getWindow();
        if (w != null) {
            w.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
                     | WindowManager.LayoutParams.FLAG_FULLSCREEN);
        }
        mView = new MenuView(getContext());
        setContentView(mView);
    }

    @Override
    protected void onStart() {
        super.onStart();
        Window w = getWindow();
        if (w == null) return;
        if (Build.VERSION.SDK_INT >= 30) {
            w.setDecorFitsSystemWindows(false);
            WindowInsetsController controller = w.getInsetsController();
            if (controller != null) {
                controller.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                controller.hide(WindowInsets.Type.systemBars());
            }
        } else {
            w.getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        }
    }

    void frame(int[] pixels, int width, int height) {
        MenuView v = mView;
        if (v != null) v.frame(pixels, width, height);
    }

    /* Android can give this display focus after a touch. Feed its controls
     * directly to SDL, even when the activity on the main display lacks focus. */
    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        switch (event.getKeyCode()) {
            case KeyEvent.KEYCODE_VOLUME_UP:
            case KeyEvent.KEYCODE_VOLUME_DOWN:
            case KeyEvent.KEYCODE_VOLUME_MUTE:
            case KeyEvent.KEYCODE_CAMERA:
                return super.dispatchKeyEvent(event);
            default:
                return SDLActivity.handleKeyEvent(mView, event.getKeyCode(), event, null);
        }
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        if (event.isFromSource(InputDevice.SOURCE_JOYSTICK)) {
            return SDLControllerManager.handleJoystickMotionEvent(event);
        }
        return mOwner.dispatchGenericMotionEvent(event);
    }

    static class MenuView extends View {
        static final int H = 224;
        private final Object mFrameLock = new Object();
        private int[] mPixels;
        private int mFrameWidth, mFrameHeight;
        private Bitmap mBitmap;
        private final Paint mPaint = new Paint();
        private final Rect mDst = new Rect();

        MenuView(Context c) {
            super(c);
            mPaint.setAntiAlias(false);
            mPaint.setDither(false);
            setKeepScreenOn(true);
        }

        void frame(int[] pixels, int width, int height) {
            synchronized (mFrameLock) {
                if (mFrameWidth != width || mFrameHeight != height) {
                    mFrameWidth = width;
                    mFrameHeight = height;
                    mPixels = new int[width * height];
                }
                System.arraycopy(pixels, 0, mPixels, 0, width * height);
            }
            postInvalidate();
        }

        @Override
        protected void onSizeChanged(int w, int h, int oldw, int oldh) {
            super.onSizeChanged(w, h, oldw, oldh);
            HarvestMoonActivity.nativeSecondSize(w, h);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            canvas.drawColor(0xFF3A1E0C);            /* the frames' dark wood */
            int width, height;
            synchronized (mFrameLock) {
                width = mFrameWidth;
                height = mFrameHeight;
                if (width == 0) return;
                if (mBitmap == null || mBitmap.getWidth() != width || mBitmap.getHeight() != height) {
                    mBitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
                }
                mBitmap.setPixels(mPixels, 0, width, 0, 0, width, height);
            }
            int vw = getWidth(), vh = getHeight();
            float scale = Math.min(vw / (float) width, vh / (float) height);
            int dw = Math.round(width * scale), dh = Math.round(height * scale);
            mDst.set((vw - dw) / 2, (vh - dh) / 2, (vw - dw) / 2 + dw, (vh - dh) / 2 + dh);
            mPaint.setFilterBitmap(height > H);
            canvas.drawBitmap(mBitmap, null, mDst, mPaint);
        }

        private void sendTouch(MotionEvent e, int action, int index) {
            int width = mBitmap.getWidth() * H / mBitmap.getHeight();
            int x = (int) Math.floor((e.getX(index) - mDst.left) * width / mDst.width());
            int y = (int) Math.floor((e.getY(index) - mDst.top) * H / mDst.height());
            HarvestMoonActivity.nativeSecondTouch(action, e.getPointerId(index), x, y);
        }

        @Override
        public boolean onTouchEvent(MotionEvent e) {
            if (mBitmap == null || mDst.isEmpty()) return true;
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                case MotionEvent.ACTION_POINTER_DOWN:
                    sendTouch(e, 0, e.getActionIndex());
                    break;
                case MotionEvent.ACTION_MOVE:
                    for (int i = 0; i < e.getPointerCount(); i++) sendTouch(e, 1, i);
                    break;
                case MotionEvent.ACTION_POINTER_UP:
                    sendTouch(e, 2, e.getActionIndex());
                    break;
                case MotionEvent.ACTION_UP:
                    sendTouch(e, 2, e.getActionIndex());
                    performClick();
                    break;
                case MotionEvent.ACTION_CANCEL:
                    for (int i = 0; i < e.getPointerCount(); i++) sendTouch(e, 3, i);
                    break;
            }
            return true;
        }

        @Override
        public boolean performClick() {
            return super.performClick();
        }
    }
}
