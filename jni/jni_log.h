#ifndef _INCLUDE_JNI_LOG_H_
#define _INCLUDE_JNI_LOG_H_

/// Lightweight debug logging for the JNI layer.
/// Logs are only emitted in debug builds (NDEBUG not defined).
/// On Android, uses __android_log_print; elsewhere, uses fprintf(stderr).

#ifdef __ANDROID__
#include <android/log.h>
#define JNI_LOG_TAG "ft8cn-jni"
#endif

#ifndef NDEBUG
#ifdef __ANDROID__
#define JNI_LOGW(...) __android_log_print(ANDROID_LOG_WARN, JNI_LOG_TAG, __VA_ARGS__)
#define JNI_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, JNI_LOG_TAG, __VA_ARGS__)
#else
#include <stdio.h>
#define JNI_LOGW(...) fprintf(stderr, __VA_ARGS__)
#define JNI_LOGE(...) fprintf(stderr, __VA_ARGS__)
#endif
#else
#define JNI_LOGW(...) ((void)0)
#define JNI_LOGE(...) ((void)0)
#endif

#endif // _INCLUDE_JNI_LOG_H_
