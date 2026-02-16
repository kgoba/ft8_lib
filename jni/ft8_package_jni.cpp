#include <jni.h>
#include <cstdlib>
#include <cstring>

#include "jni/jni_log.h"

extern "C" {
#include "ft8/message.h"
#include "ft8/version.h"
}

/// JNI API version. Increment when native method signatures or Java class
/// field layouts change. Java side should check this at library load time.
#define FT8CN_JNI_VERSION 2

static char* jstring_to_cstr(JNIEnv* env, jstring jstr)
{
    if (jstr == nullptr)
        return nullptr;
    const char* utf = env->GetStringUTFChars(jstr, nullptr);
    if (utf == nullptr)
        return nullptr;
    char* result = strdup(utf);
    env->ReleaseStringUTFChars(jstr, utf);
    return result;
}

extern "C"
JNIEXPORT jint JNICALL
Java_com_bg7yoz_ft8cn_ft8signal_FT8Package_getHash10(JNIEnv* env, jclass, jstring callsign)
{
    char* str = jstring_to_cstr(env, callsign);
    if (str == nullptr)
        return 0;
    uint16_t hash = ftx_callsign_hash10(str);
    free(str);
    return (jint)hash;
}

extern "C"
JNIEXPORT jint JNICALL
Java_com_bg7yoz_ft8cn_ft8signal_FT8Package_getHash12(JNIEnv* env, jclass, jstring callsign)
{
    char* str = jstring_to_cstr(env, callsign);
    if (str == nullptr)
        return 0;
    uint16_t hash = ftx_callsign_hash12(str);
    free(str);
    return (jint)hash;
}

extern "C"
JNIEXPORT jint JNICALL
Java_com_bg7yoz_ft8cn_ft8signal_FT8Package_getHash22(JNIEnv* env, jclass, jstring callsign)
{
    char* str = jstring_to_cstr(env, callsign);
    if (str == nullptr)
        return 0;
    uint32_t hash = ftx_callsign_hash22(str);
    free(str);
    return (jint)(hash & 0x3FFFFFu); // 22-bit hash always fits in signed jint
}

extern "C"
JNIEXPORT jint JNICALL
Java_com_bg7yoz_ft8cn_ft8signal_FT8Package_getNativeVersion(JNIEnv* env, jclass)
{
    return FT8CN_JNI_VERSION;
}

extern "C"
JNIEXPORT jstring JNICALL
Java_com_bg7yoz_ft8cn_ft8signal_FT8Package_getLibVersion(JNIEnv* env, jclass)
{
    return env->NewStringUTF(FT8_LIB_VERSION_STR);
}
