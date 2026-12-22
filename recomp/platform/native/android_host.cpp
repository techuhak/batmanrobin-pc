/* android_host.cpp - what only Android needs (android_host.h). Its other half is Java:
 * android/app/src/main/java/io/github/batmanrobinpc/GameActivity.java.
 *
 * An Android app has no main(): the system starts a Java "activity". SDL's starts a thread, loads this
 * library (libmain.so) and calls SDL_main below, which then runs the port's own main (renamed br_main
 * for Android by native.cmake).
 *
 * C++ reaches the Java half through JNI: find the method by its name and signature, then call it.
 */
#include "android_host.h"

#include <SDL.h>
#include <jni.h>
#include <stdlib.h>
#include <unistd.h>
#include <mutex>

int br_main(int argc, char **argv);   /* runner.cpp's main */

namespace {

std::mutex s_mu;   /* the picker answers on Android's own thread, the game reads it on SDL's */
bool s_answered;
std::string s_path, s_error;

std::string to_string(JNIEnv *env, jstring s)
{
    if (!s) return "";
    const char *c = env->GetStringUTFChars(s, nullptr);
    std::string o = c ? c : "";
    if (c) env->ReleaseStringUTFChars(s, c);
    return o;
}

/* a Java exception left unhandled would stop the app at the next JNI call */
bool java_failed(JNIEnv *env)
{
    if (!env->ExceptionCheck()) return false;
    env->ExceptionDescribe();
    env->ExceptionClear();
    return true;
}

std::string ask_data_dir(void)
{
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    std::string dir;
    if (env && activity) {
        jclass cls = env->GetObjectClass(activity);
        jmethodID m = env->GetMethodID(cls, "dataDir", "()Ljava/lang/String;");
        if (!java_failed(env) && m) {
            jstring s = (jstring)env->CallObjectMethod(activity, m);
            if (!java_failed(env)) dir = to_string(env, s);
            if (s) env->DeleteLocalRef(s);
        }
        env->DeleteLocalRef(cls);
        env->DeleteLocalRef(activity);
    }
    if (dir.empty())
        if (const char *p = SDL_AndroidGetInternalStoragePath()) dir = p;
    return dir;
}

}   // namespace

std::string android_data_dir(void)
{
    static const std::string dir = ask_data_dir();
    return dir;
}

void android_pick_rom_start(void)
{
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    if (!env || !activity) return;
    jclass cls = env->GetObjectClass(activity);
    jmethodID m = env->GetMethodID(cls, "pickRom", "()V");
    if (!java_failed(env) && m) {
        env->CallVoidMethod(activity, m);
        java_failed(env);
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
}

bool android_pick_rom_poll(std::string *path, std::string *error)
{
    std::lock_guard<std::mutex> g(s_mu);
    if (!s_answered) return false;
    s_answered = false;
    *path = s_path;
    *error = s_error;
    return true;
}

/* called by GameActivity once the chosen file is copied into the app's folder (or couldn't be) */
extern "C" JNIEXPORT void JNICALL
Java_io_github_batmanrobinpc_GameActivity_nativeRomPicked(JNIEnv *env, jclass, jstring path, jstring error)
{
    std::lock_guard<std::mutex> g(s_mu);
    s_path = to_string(env, path);
    s_error = to_string(env, error);
    s_answered = true;
}

extern "C" JNIEXPORT int SDL_main(int argc, char **argv)
{
    /* the port writes beside the program; here that is the app's folder. A few places use the current
       folder, so make them the same one. */
    if (chdir(android_data_dir().c_str()) != 0) SDL_Log("cannot open the app's folder %s", android_data_dir().c_str());
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");       /* Back comes to us as a key (host_sdl.cpp) */
    SDL_SetHint(SDL_HINT_ACCELEROMETER_AS_JOYSTICK, "0");      /* else the tilt sensor is "controller 1" */
    int rc = br_main(argc, argv);
    /* Android keeps the process after the window closes, and would call SDL_main again in it with every
       variable as this run left it: end the process, so the next start is a fresh one */
    exit(rc);
}
