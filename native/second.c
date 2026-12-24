/*
 * second.c — Android's secondary display and its touch input.
 *
 * On Android (the AYN Thor and other dual-screen devices) the Java side
 * (HarvestMoonActivity, SecondScreen) puts a Presentation on the other
 * display and tells us when it shows (nativeSecondShown). Every other frame
 * the live inventory or a paused menu is handed over (secondFrame, an int[]
 * of 0xAARRGGBB, Android's own pixel order); the touches on it come back
 * (nativeSecondTouch, on the Java UI thread) through a small queue, and are
 * applied here, on the game's thread, between two frames.
 *
 * Elsewhere there is no second screen: nothing happens.
 */
#include <SDL3/SDL.h>

#include "second.h"
#include "config.h"
#include "pause.h"
#include "ui.h"

void second_render(uint32_t *dst) { pause_live_render(dst); }

#ifdef SDL_PLATFORM_ANDROID
#include <jni.h>

enum { QMAX = 64 };
static SDL_Mutex *s_mx;
static SecondTouch s_q[QMAX];
static int s_qfirst, s_qn, s_live_finger = -1;
static SDL_AtomicInt s_shown, s_available, s_width;
static jclass s_cls;
static jmethodID s_m_frame, s_m_enable;
static jintArray s_arr;
static uint32_t s_px[SECOND_LIVE_WIDTH * SECOND_HEIGHT];
static uint32_t s_scaled[SECOND_MAX_WIDTH * SECOND_HEIGHT * 4];

JNIEXPORT void JNICALL Java_io_github_voidpassenger_hmnative_HarvestMoonActivity_nativeSecondTouch(JNIEnv *env, jclass cls, jint a, jint id, jint x, jint y)
{
  (void)env; (void)cls;
  if (!s_mx || a < SECOND_DOWN || a > SECOND_CANCEL) return;
  SDL_LockMutex(s_mx);
  int last = (s_qfirst + s_qn + QMAX - 1) % QMAX;
  SecondTouch touch = {(SecondPhase)a, id, x, y};
  if (a == SECOND_MOVE && s_qn && s_q[last].phase == SECOND_MOVE && s_q[last].id == id) {
    s_q[last] = touch;
  } else {
    if (s_qn == QMAX && (a == SECOND_UP || a == SECOND_CANCEL)) {
      s_qfirst = (s_qfirst + 1) % QMAX;
      s_qn--;
    }
    if (s_qn < QMAX) {
      s_q[(s_qfirst + s_qn) % QMAX] = touch;
      s_qn++;
    }
  }
  SDL_UnlockMutex(s_mx);
}

bool second_take_touch(SecondTouch *touch)
{
  if (!s_mx) return false;
  SDL_LockMutex(s_mx);
  bool found = s_qn != 0;
  if (found) {
    *touch = s_q[s_qfirst];
    s_qfirst = (s_qfirst + 1) % QMAX;
    s_qn--;
  }
  SDL_UnlockMutex(s_mx);
  return found;
}

void second_clear_touches(void)
{
  if (!s_mx) return;
  SDL_LockMutex(s_mx);
  s_qfirst = s_qn = 0;
  SDL_UnlockMutex(s_mx);
  if (s_live_finger >= 0) pause_live_touch(SECOND_CANCEL, 0, 0);
  s_live_finger = -1;
}

JNIEXPORT void JNICALL Java_io_github_voidpassenger_hmnative_HarvestMoonActivity_nativeSecondSize(JNIEnv *env, jclass cls, jint w, jint h)
{
  (void)env; (void)cls;
  SDL_SetAtomicInt(&s_width, h > 0 ? (int)((int64_t)w * SECOND_HEIGHT / h) : 0);
}

int second_menu_width(void)
{
  return SDL_clamp(SDL_GetAtomicInt(&s_width), SECOND_LIVE_WIDTH, SECOND_MAX_WIDTH);
}
JNIEXPORT void JNICALL Java_io_github_voidpassenger_hmnative_HarvestMoonActivity_nativeSecondShown(JNIEnv *env, jclass cls, jboolean on)
{
  (void)env; (void)cls;
  SDL_SetAtomicInt(&s_shown, on ? 1 : 0);
}

JNIEXPORT void JNICALL Java_io_github_voidpassenger_hmnative_HarvestMoonActivity_nativeSecondAvailable(JNIEnv *env, jclass cls, jboolean on)
{
  (void)env; (void)cls;
  SDL_SetAtomicInt(&s_available, on ? 1 : 0);
}
bool second_available(void) { return SDL_GetAtomicInt(&s_available) != 0; }

static JNIEnv *jni(void)
{
  JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
  if (!env) return NULL;
  if (s_cls) return env;
  jobject act = (jobject)SDL_GetAndroidActivity();
  if (!act) return NULL;
  jclass c = (*env)->GetObjectClass(env, act);
  s_cls = (jclass)(*env)->NewGlobalRef(env, c);
  (*env)->DeleteLocalRef(env, c);
  (*env)->DeleteLocalRef(env, act);
  s_m_frame = (*env)->GetStaticMethodID(env, s_cls, "secondFrame", "([III)V");
  s_m_enable = (*env)->GetStaticMethodID(env, s_cls, "secondEnable", "(Z)V");
  if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); s_m_frame = s_m_enable = NULL; }
  jintArray a = (*env)->NewIntArray(env, SDL_arraysize(s_scaled));
  if (a) { s_arr = (jintArray)(*env)->NewGlobalRef(env, a); (*env)->DeleteLocalRef(env, a); }
  return env;
}

int android_tv_capabilities(void)
{
  JNIEnv *env=jni();
  if (!env || !s_cls) return 0;
  jobject activity=SDL_GetAndroidActivity();
  if (!activity) return 0;
  jmethodID method=(*env)->GetMethodID(env,s_cls,"tvCapabilities","()I");
  jint flags=method ? (*env)->CallIntMethod(env,activity,method) : 0;
  if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); flags=0; }
  (*env)->DeleteLocalRef(env,activity);
  return flags;
}

bool android_tv_remote_named(const char *name)
{
  JNIEnv *env=jni();
  if (!env || !s_cls || !name) return false;
  jobject activity=SDL_GetAndroidActivity();
  if (!activity) return false;
  jmethodID method=(*env)->GetMethodID(env,s_cls,"tvRemoteNamed","(Ljava/lang/String;)Z");
  jstring key=method ? (*env)->NewStringUTF(env,name) : NULL;
  bool remote=key && (*env)->CallBooleanMethod(env,activity,method,key);
  if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); remote=false; }
  if (key) (*env)->DeleteLocalRef(env,key);
  (*env)->DeleteLocalRef(env,activity);
  return remote;
}

void second_init(void)
{
  if (!s_mx) s_mx = SDL_CreateMutex();
  second_apply();
}
void second_apply(void)
{
  JNIEnv *env = jni();
  if (!env || !s_m_enable) return;
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, g_cfg.second_screen ? "1" : "0");
  (*env)->CallStaticVoidMethod(env, s_cls, s_m_enable, (jboolean)(g_cfg.second_screen ? JNI_TRUE : JNI_FALSE));
  if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
}
bool second_shown(void) { return g_cfg.second_screen && SDL_GetAtomicInt(&s_shown); }

void second_present(const uint32_t *pixels, int width)
{
  if (!second_shown()) return;
  JNIEnv *env = jni();
  if (!env || !s_m_frame || !s_arr) return;
  int height = SECOND_HEIGHT;
  if (g_cfg.smooth) {
    ui_scale2x_menu(pixels,width,height,s_scaled);
    pixels = s_scaled;
    width *= 2;
    height *= 2;
  }
  (*env)->SetIntArrayRegion(env, s_arr, 0, width * height, (const jint *)pixels);
  (*env)->CallStaticVoidMethod(env, s_cls, s_m_frame, s_arr, (jint)width, (jint)height);
  if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
}

void second_frame(bool accept_touch)
{
  static unsigned n;
  if (!second_shown() || !s_mx) return;
  SecondTouch touch;
  bool touched = false;
  if (!accept_touch && s_live_finger >= 0) {
    pause_live_touch(SECOND_CANCEL, 0, 0);
    s_live_finger = -1;
  }
  while (second_take_touch(&touch)) {
    if (!accept_touch) continue;
    if (touch.phase == SECOND_DOWN && s_live_finger < 0) s_live_finger = touch.id;
    if (touch.id != s_live_finger) continue;
    pause_live_touch(touch.phase, touch.x, touch.y);
    if (touch.phase == SECOND_UP || touch.phase == SECOND_CANCEL) s_live_finger = -1;
    touched = true;
  }
  /* the picture, 30 times a second (or at once after a touch) */
  if ((++n & 1) && !touched) return;
  second_render(s_px);
  second_present(s_px, SECOND_LIVE_WIDTH);
}

#else  /* no second screen here */

void second_init(void) {}
void second_apply(void) {}
void second_frame(bool accept_touch) { (void)accept_touch; }
void second_present(const uint32_t *pixels, int width) { (void)pixels; (void)width; }
int second_menu_width(void) { return SECOND_LIVE_WIDTH; }
bool second_take_touch(SecondTouch *touch) { (void)touch; return false; }
void second_clear_touches(void) {}
bool second_shown(void) { return false; }
bool second_available(void) { return false; }

#endif
