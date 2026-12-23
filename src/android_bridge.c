/* BigRunRecomp: puente Android (selector SAF, log, error visible).
 *
 * Por qué existe: la primera versión del APK moría en negro sin decir
 * nada. El launcher pedía un contexto OpenGL de escritorio (3.3 core)
 * en un teléfono que solo tiene GLES, recomp-ui devolvía UNAVAILABLE y
 * el host caía a un resolver de ROM de consola que en Android no puede
 * funcionar: return 1 y cierre silencioso. Eso se corrige en
 * patches/recomp-ui-android-sdl3-gles2.patch; este puente cubre el
 * resto del arranque en teléfono:
 *
 *  - Selector de ROM real: recomp-ui espera que el host registre un
 *    callback Android (launcher_set_android_open_file_picker). Sin él,
 *    "Browse For ROM" no puede abrir el selector del sistema. Aquí se
 *    registra uno que llama por JNI a MainActivity.pickRomFileBlocking()
 *    (SAF ACTION_OPEN_DOCUMENT, sin permisos de almacenamiento; la
 *    copia elegida se importa a filesDir/rom/ y el launcher la
 *    verifica por hash).
 *  - Log con tag claro: logcat -s BigRunRecomp y archivo bigrun.log en
 *    el almacenamiento interno, para depurar sin adb si hace falta.
 *  - Error visible: si el host termina con error, diálogo con el
 *    motivo en vez de pantalla negra.
 */
#ifdef __ANDROID__

#include "android_bridge.h"

#include <android/log.h>
#include <jni.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "desktop/sdl_compat.h"   /* SDL3 + SDL_GetAndroidJNIEnv etc. */
#include "launcher_files.h" /* launcher_set_android_open_file_picker */

#define TAG "BigRunRecomp"

static void blog(const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    __android_log_print(ANDROID_LOG_INFO, TAG, "%s", buf);
    const char *internal = SDL_GetAndroidInternalStoragePath();
    if (internal && internal[0]) {
        char path[1024];
        snprintf(path, sizeof(path), "%s/bigrun.log", internal);
        FILE *f = fopen(path, "a");
        if (f) {
            fprintf(f, "[%ld] %s\n", (long)time(NULL), buf);
            fclose(f);
        }
    }
}

/* Llama a un método static de MainActivity. Devuelve la clase o NULL. */
static jclass main_activity_class(JNIEnv *env) {
    /* SDL_GetAndroidActivity() da la actividad como jobject global. */
    jobject activity = SDL_GetAndroidActivity();
    if (!activity) return NULL;
    jclass cls = (*env)->GetObjectClass(env, activity);
    (*env)->DeleteLocalRef(env, activity);
    return cls;
}

static void persist_and_restart(JNIEnv *env, jclass cls,
                                const char *rom_path);

static int android_pick_file(const char *title, const char *const *patterns,
                             int num_patterns, char *out_path,
                             size_t out_cap) {
    (void)title; (void)patterns; (void)num_patterns;
    if (!out_path || out_cap == 0) return -1;
    out_path[0] = '\0';
    JNIEnv *env = SDL_GetAndroidJNIEnv();
    if (!env) { blog("selector ROM: sin JNIEnv"); return -1; }
    jclass cls = main_activity_class(env);
    if (!cls) { blog("selector ROM: sin actividad"); return -1; }
    jmethodID mid = (*env)->GetStaticMethodID(
        env, cls, "pickRomFileBlocking", "()Ljava/lang/String;");
    if (!mid) {
        blog("selector ROM: método pickRomFileBlocking no encontrado");
        (*env)->ExceptionClear(env);
        (*env)->DeleteLocalRef(env, cls);
        return -1;
    }
    jstring result = (jstring)(*env)->CallStaticObjectMethod(env, cls, mid);
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        blog("selector ROM: excepción Java");
        persist_and_restart(env, cls, NULL);
        (*env)->DeleteLocalRef(env, cls);
        return -1;
    }
    if (!result) { /* cancelado: la superficie GL también se destruyó */
        persist_and_restart(env, cls, NULL);
        (*env)->DeleteLocalRef(env, cls);
        return 0;
    }
    const char *utf = (*env)->GetStringUTFChars(env, result, NULL);
    if (!utf || !utf[0]) {
        if (utf) (*env)->ReleaseStringUTFChars(env, result, utf);
        (*env)->DeleteLocalRef(env, result);
        persist_and_restart(env, cls, NULL);
        (*env)->DeleteLocalRef(env, cls);
        return 0;
    }
    snprintf(out_path, out_cap, "%s", utf);
    blog("selector ROM: %s", out_path);
    (*env)->ReleaseStringUTFChars(env, result, utf);
    (*env)->DeleteLocalRef(env, result);
    persist_and_restart(env, cls, out_path);
    (*env)->DeleteLocalRef(env, cls);
    return 1;
}

/* Persiste la copia importada donde el launcher la busca al reabrir
 * (rom.cfg en el almacenamiento interno, que es el cwd del host en
 * Android) y pide el reinicio automático: tras el selector SAF la
 * superficie GL del launcher queda destruida y volver sin reiniciar
 * dejaba la pantalla en negro. */
static void persist_and_restart(JNIEnv *env, jclass cls,
                                const char *rom_path) {
    if (rom_path && rom_path[0]) {
        const char *internal = SDL_GetAndroidInternalStoragePath();
        if (internal && internal[0]) {
            const char *names[] = {"rom.cfg", "disc.cfg"};
            for (int i = 0; i < 2; i++) {
                char path[1024];
                snprintf(path, sizeof(path), "%s/%s", internal, names[i]);
                FILE *f = fopen(path, "w");
                if (f) { fprintf(f, "%s\n", rom_path); fclose(f); }
            }
            blog("copia persistida en rom.cfg: %s", rom_path);
        }
    }
    jmethodID mid = (*env)->GetStaticMethodID(
        env, cls, "restartAfterPicker", "(Z)V");
    if (!mid) {
        (*env)->ExceptionClear(env);
        blog("restartAfterPicker no encontrado; sin reinicio automático");
        return;
    }
    (*env)->CallStaticVoidMethod(env, cls, mid,
                                 rom_path && rom_path[0] ? JNI_TRUE : JNI_FALSE);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
}

void BigRunAndroidInit(void) {
    /* Horizontal desde el primer SDL_Init (launcher y juego): sin hint,
     * SDL pide FULL_USER para la ventana resizable del juego y arranca
     * en vertical. MainActivity también lo impone en Java. */
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    blog("arranque nativo: registrando selector SAF de ROM");
    launcher_set_android_open_file_picker(android_pick_file);
    const char *internal = SDL_GetAndroidInternalStoragePath();
    blog("almacenamiento interno: %s", internal ? internal : "(null)");
}

void BigRunAndroidReportFatal(int rc) {
    char msg[512];
    snprintf(msg, sizeof(msg),
             "El motor terminó con código %d antes de poder jugar. "
             "Si es el primer arranque, selecciona tu copia legal de "
             "Big Run (Super Famicom, Japón) en el launcher; el archivo "
             "debe coincidir con la revisión verificada por hash.", rc);
    blog("error fatal: %s", msg);
    JNIEnv *env = SDL_GetAndroidJNIEnv();
    if (!env) return;
    jclass cls = main_activity_class(env);
    if (!cls) return;
    jmethodID mid = (*env)->GetStaticMethodID(
        env, cls, "showFatalErrorBlocking", "(Ljava/lang/String;)V");
    if (!mid) {
        (*env)->ExceptionClear(env);
        (*env)->DeleteLocalRef(env, cls);
        return;
    }
    jstring jmsg = (*env)->NewStringUTF(env, msg);
    (*env)->CallStaticVoidMethod(env, cls, mid, jmsg);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->DeleteLocalRef(env, jmsg);
    (*env)->DeleteLocalRef(env, cls);
}


void BigRunAndroidSetImmersive(int on) {
    JNIEnv *env = SDL_GetAndroidJNIEnv();
    if (!env) return;
    jclass cls = main_activity_class(env);
    if (!cls) return;
    jmethodID mid = (*env)->GetStaticMethodID(env, cls, "setBigRunImmersive", "(Z)V");
    if (!mid) { (*env)->ExceptionClear(env); (*env)->DeleteLocalRef(env, cls); return; }
    (*env)->CallStaticVoidMethod(env, cls, mid, on ? JNI_TRUE : JNI_FALSE);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    blog("immersive: %s", on ? "SI" : "NO");
    (*env)->DeleteLocalRef(env, cls);
}

int BigRunAndroidGetImmersive(void) {
    JNIEnv *env = SDL_GetAndroidJNIEnv();
    if (!env) return -1;
    jclass cls = main_activity_class(env);
    if (!cls) return -1;
    jmethodID mid = (*env)->GetStaticMethodID(env, cls, "getBigRunImmersive", "()Z");
    if (!mid) { (*env)->ExceptionClear(env); (*env)->DeleteLocalRef(env, cls); return -1; }
    jboolean v = (*env)->CallStaticBooleanMethod(env, cls, mid);
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); v = JNI_TRUE; }
    (*env)->DeleteLocalRef(env, cls);
    return v == JNI_TRUE ? 1 : 0;
}

int BigRunAndroidExportPerfLog(const char *src_path) {
    JNIEnv *env = SDL_GetAndroidJNIEnv();
    if (!env || !src_path) return 0;
    jclass cls = main_activity_class(env);
    if (!cls) return 0;
    jmethodID mid = (*env)->GetStaticMethodID(
        env, cls, "exportPerfLog", "(Ljava/lang/String;)Z");
    if (!mid) { (*env)->ExceptionClear(env); (*env)->DeleteLocalRef(env, cls); return 0; }
    jstring jsrc = (*env)->NewStringUTF(env, src_path);
    jboolean v = (*env)->CallStaticBooleanMethod(env, cls, mid, jsrc);
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); v = JNI_FALSE; }
    blog("exportar log perf: %s", v == JNI_TRUE ? "OK Descargas" : "FALLO");
    (*env)->DeleteLocalRef(env, jsrc);
    (*env)->DeleteLocalRef(env, cls);
    return v == JNI_TRUE ? 1 : 0;
}

#endif /* __ANDROID__ */
