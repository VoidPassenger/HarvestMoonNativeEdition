/* The launcher checks this fork's stable releases in the background.
 * Nothing is installed automatically. Only a validated release tag
 * can be appended to the fixed download destination. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "config.h"
#include "native.h"
#include "update.h"

#define PROJECT "VoidPassenger/HarvestMoonNativeEdition"
#define REPO_PATH "/repos/" PROJECT "/releases/latest"
#define REPO_API "https://api.github.com" REPO_PATH
#define USER_AGENT "HarvestMoonNative"

#if defined(_WIN32)
#include <windows.h>
#include <winhttp.h>
#endif

#if defined(_WIN32)
static bool http_get(const char *url, char *out, size_t n)
{
  bool ok = false;
  HINTERNET hs = WinHttpOpen(L"" USER_AGENT, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!hs) return false;
  WinHttpSetTimeouts(hs, 3000, 3000, 3000, 3000);
  HINTERNET hc = WinHttpConnect(hs, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
  if (hc) {
    HINTERNET hr = WinHttpOpenRequest(hc, L"GET", L"" REPO_PATH,
                                       NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (hr) {
      if (WinHttpSendRequest(hr, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
          && WinHttpReceiveResponse(hr, NULL)) {
        DWORD code=0, size=sizeof code;
        bool success=WinHttpQueryHeaders(hr,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
                                        NULL,&code,&size,NULL) && code==200;
        size_t got = 0;
        while (success) {
          DWORD avail = 0;
          if (!WinHttpQueryDataAvailable(hr, &avail) || !avail) break;
          if (got + avail >= n) avail = (DWORD)(n - 1 - got);
          DWORD read = 0;
          if (!avail || !WinHttpReadData(hr, out + got, avail, &read) || !read) break;
          got += read;
          if (got + 1 >= n) break;
        }
        out[got] = 0;
        ok = got > 0;
      }
      WinHttpCloseHandle(hr);
    }
    WinHttpCloseHandle(hc);
  }
  WinHttpCloseHandle(hs);
  (void)url;   /* the host/path above are fixed, not built from this */
  return ok;
}
#elif defined(SDL_PLATFORM_ANDROID)
#include <jni.h>
static bool http_get(const char *url, char *out, size_t n)
{
  JNIEnv *env=SDL_GetAndroidJNIEnv();
  if (!env || (*env)->PushLocalFrame(env,8)<0) return false;
  jobject act=SDL_GetAndroidActivity();
  jclass cls=act ? (*env)->GetObjectClass(env,act) : NULL;
  jmethodID get=cls ? (*env)->GetMethodID(env,cls,"releaseInfo","(Ljava/lang/String;)[B") : NULL;
  jstring address=get ? (*env)->NewStringUTF(env,url) : NULL;
  jbyteArray data=address ? (*env)->CallObjectMethod(env,act,get,address) : NULL;
  jsize len=data && !(*env)->ExceptionCheck(env) ? (*env)->GetArrayLength(env,data) : 0;
  bool ok=len>0 && (size_t)len<n;
  if (ok) {
    (*env)->GetByteArrayRegion(env,data,0,len,(jbyte *)out);
    out[len]=0;
  }
  if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); ok=false; }
  (*env)->PopLocalFrame(env,NULL);
  return ok;
}
#else
static bool http_get(const char *url, char *out, size_t n)
{
  char cmd[512];
  snprintf(cmd, sizeof cmd, "curl -fsSL -m 6 -A '%s' '%s' 2>/dev/null", USER_AGENT, url);
  FILE *p = popen(cmd, "r");
  if (!p) return false;
  size_t got = fread(out, 1, n - 1, p);
  out[got] = 0;
  int rc = pclose(p);
  return rc == 0 && got > 0;
}
#endif


static Release latest;
static SDL_AtomicInt ready;

/* Parse numeric release tags only. A suffix such as -rc1 used to
 * leave the version comparison loop stuck on the first letter. */
static bool version(const char *s, unsigned parts[3])
{
  if (*s=='v' || *s=='V') ++s;
  for (int i=0;i<3;i++) {
    if (*s<'0' || *s>'9') return false;
    unsigned v=0;
    do {
      if (v>99999) return false;
      v=v*10+(*s++-'0');
    } while (*s>='0' && *s<='9');
    parts[i]=v;
    if (i!=2 && *s++!='.') return false;
  }
  return !*s;
}

/* Read strings at the root, ignoring the names of attached files.
 * The API uses UTF-8. Preserve JSON escapes, including accented text. */
static const char *string_value(const char *p,char *out,size_t cap)
{
  size_t n=0;
  while (*p && *p!='"') {
    char c=*p++;
    if (c=='\\') {
      if (!*p) break;
      c=*p++;
      if (c=='n') c='\n';
      else if (c=='r') continue;
      else if (c=='t') c=' ';
      else if (c=='u') {
        unsigned cp=0;
        for (int i=0;i<4;i++) {
          int digit=SDL_tolower((unsigned char)*p++);
          if (digit>='a' && digit<='f') digit=digit-'a'+10;
          else if (digit>='0' && digit<='9') digit-='0';
          else return NULL;
          cp=16*cp+digit;
        }
        if (cp<32 || (cp>=0xd800 && cp<=0xdfff)) continue;
        if (n+4<cap) n=(size_t)(SDL_UCS4ToUTF8(cp,out+n)-out);
        continue;
      }
    }
    if (n+1<cap) out[n++]=c;
  }
  if (cap) out[n]=0;
  return *p=='"' ? p+1 : NULL;
}

static bool parse_release(const char *json,Release *r)
{
  char tag[32]={0};
  memset(r,0,sizeof *r);
  int depth=0;
  for (const char *p=json; *p;) {
    if (*p=='[' || *p=='{') depth++;
    if (*p==']' || *p=='}') depth--;
    if (*p!='"') { p++; continue; }
    char key[40];
    p=string_value(p+1,key,sizeof key);
    if (!p) return false;
    if (depth!=1) continue;
    while (SDL_isspace(*p)) ++p;
    if (*p!=':') continue;
    ++p;
    while (SDL_isspace(*p)) ++p;
    if ((!strcmp(key,"draft") || !strcmp(key,"prerelease")) && !strncmp(p,"true",4)) return false;
    if (*p!='"') continue;
    if (!strcmp(key,"tag_name")) p=string_value(p+1,tag,sizeof tag);
    else if (!strcmp(key,"name")) p=string_value(p+1,r->name,sizeof r->name);
    else if (!strcmp(key,"body")) p=string_value(p+1,r->notes,sizeof r->notes);
    else p=string_value(p+1,NULL,0);
    if (!p) return false;
  }
  unsigned a[3],b[3];
  if (depth || !version(tag,a) || !version(HM_NATIVE_VERSION,b)) return false;
  for (int i=0;i<3;i++) {
    if (a[i]<b[i]) return false;
    if (a[i]>b[i]) {
      SDL_strlcpy(r->version,tag+(*tag=='v' || *tag=='V'),sizeof r->version);
      snprintf(r->url,sizeof r->url,"https://github.com/" PROJECT "/releases/tag/%s",tag);
      return true;
    }
  }
  return false;
}

static int update_thread(void *arg)
{
  (void)arg;
  size_t size=256*1024;
  char *body=malloc(size);
  if (body && http_get(REPO_API,body,size) && parse_release(body,&latest))
    SDL_SetAtomicInt(&ready,1);
  free(body);
  return 0;
}

static void advance_reminder(void)
{
  if (g_cfg.update_delay>0) {
    --g_cfg.update_delay;
    config_save();
  }
}

void update_check_start(void)
{
  static bool started;
  if (started) return;
  started=true;
  advance_reminder();
  SDL_Thread *t=SDL_CreateThread(update_thread,"update-check",NULL);
  if (t) SDL_DetachThread(t);
}

const Release *update_latest(void)
{
  return SDL_GetAtomicInt(&ready) ? &latest : NULL;
}

bool update_prompt_due(void)
{
  const Release *r=update_latest();
  return r && (!g_cfg.update_delay || strcmp(g_cfg.update_skipped,r->version));
}

void update_dismiss(void)
{
  if (!update_latest()) return;
  SDL_strlcpy(g_cfg.update_skipped,latest.version,sizeof g_cfg.update_skipped);
  g_cfg.update_delay=3;
  config_save();
}

/* This fork publishes multilingual release notes followed by a download
 * table. Keep one section, falling back to English or unstructured notes. */
void update_notes(const Release *r,const char *lang,char *out,size_t capacity)
{
  if (!capacity) return;
  const char *section=!strcmp(lang,"pt-BR") ? "### Novidades em portugu" :
                      !strcmp(lang,"es") ? "### Novedades en espa" : "### What's new in English";
  const char *p=strstr(r->notes,section);
  if (!p) p=strstr(r->notes,"### What's new in English");
  bool localized=p && strchr(p,'\n');
  if (localized) p=strchr(p,'\n')+1;
  else p=r->notes;
  size_t n=0;
  while (*p && n+4<capacity) {
    if ((p==r->notes || p[-1]=='\n') && (!strncmp(p,"### Downloads",13) ||
        !strncmp(p,"### SHA",7) || (localized && !strncmp(p,"### ",4)))) break;
    if (!strncmp(p,"\xe2\x86\x92",3)) { out[n++]='>'; p+=3; continue; }
    if (*p!='#' && *p!='*' && *p!='`' && *p!='\r') out[n++]=*p;
    p++;
  }
  out[n]=0;
}
