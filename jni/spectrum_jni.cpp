#include <jni.h>
#include <cstdlib>

#include "jni/jni_log.h"

extern "C" {
#include "jni/spectrum_data.h"
}

// ============================================================================
// Shared helpers for int[] and float[] input variants
// ============================================================================

/// Convert int[] audio to float[], compute FFT with denoising, write to fftData
static void fft_from_int(JNIEnv* env, jintArray data, jintArray fft_data, void (*fft_func)(float*, int, int*))
{
    int arr_len = env->GetArrayLength(data);
    int fft_len = env->GetArrayLength(fft_data);
    int half = arr_len / 2;
    if (fft_len < half)
    {
        JNI_LOGW("fft_from_int: fft_data too small (%d < %d)\n", fft_len, half);
        return;
    }

    jint* c_array = (jint*)malloc(arr_len * sizeof(jint));
    if (c_array == nullptr)
        return;
    env->GetIntArrayRegion(data, 0, arr_len, c_array);

    float* raw_data = (float*)malloc(arr_len * sizeof(float));
    if (raw_data == nullptr)
    {
        free(c_array);
        return;
    }
    for (int i = 0; i < arr_len; i++)
    {
        raw_data[i] = c_array[i] / 32768.0f;
    }

    jint* temp = (jint*)malloc(half * sizeof(jint));
    if (temp == nullptr)
    {
        free(raw_data);
        free(c_array);
        return;
    }
    fft_func(raw_data, arr_len, temp);
    env->SetIntArrayRegion(fft_data, 0, half, temp);

    free(temp);
    free(raw_data);
    free(c_array);
}

/// Process float[] audio, compute FFT, write to fftData
static void fft_from_float(JNIEnv* env, jfloatArray data, jintArray fft_data, void (*fft_func)(float*, int, int*))
{
    int arr_len = env->GetArrayLength(data);
    int fft_len = env->GetArrayLength(fft_data);
    int half = arr_len / 2;
    if (fft_len < half)
    {
        JNI_LOGW("fft_from_float: fft_data too small (%d < %d)\n", fft_len, half);
        return;
    }

    jfloat* c_array = (jfloat*)malloc(arr_len * sizeof(jfloat));
    if (c_array == nullptr)
        return;
    env->GetFloatArrayRegion(data, 0, arr_len, c_array);

    jint* temp = (jint*)malloc(half * sizeof(jint));
    if (temp == nullptr)
    {
        free(c_array);
        return;
    }
    fft_func(c_array, arr_len, temp);
    env->SetIntArrayRegion(fft_data, 0, half, temp);

    free(temp);
    free(c_array);
}

// ============================================================================
// SpectrumFragment — 4 methods
// ============================================================================

extern "C"
JNIEXPORT void JNICALL
Java_com_bg7yoz_ft8cn_ui_SpectrumFragment_getFFTData(JNIEnv* env, jobject, jintArray data, jintArray fft_data)
{
    fft_from_int(env, data, fft_data, do_fftr);
}

extern "C"
JNIEXPORT void JNICALL
Java_com_bg7yoz_ft8cn_ui_SpectrumFragment_getFFTDataRaw(JNIEnv* env, jobject, jintArray data, jintArray fft_data)
{
    fft_from_int(env, data, fft_data, do_fftr_raw);
}

extern "C"
JNIEXPORT void JNICALL
Java_com_bg7yoz_ft8cn_ui_SpectrumFragment_getFFTDataFloat(JNIEnv* env, jobject, jfloatArray data, jintArray fft_data)
{
    fft_from_float(env, data, fft_data, do_fftr);
}

extern "C"
JNIEXPORT void JNICALL
Java_com_bg7yoz_ft8cn_ui_SpectrumFragment_getFFTDataRawFloat(JNIEnv* env, jobject, jfloatArray data, jintArray fft_data)
{
    fft_from_float(env, data, fft_data, do_fftr_raw);
}

// ============================================================================
// SpectrumView — 4 methods (identical implementations, different JNI names)
// ============================================================================

extern "C"
JNIEXPORT void JNICALL
Java_com_bg7yoz_ft8cn_ui_SpectrumView_getFFTData(JNIEnv* env, jobject, jintArray data, jintArray fft_data)
{
    fft_from_int(env, data, fft_data, do_fftr);
}

extern "C"
JNIEXPORT void JNICALL
Java_com_bg7yoz_ft8cn_ui_SpectrumView_getFFTDataRaw(JNIEnv* env, jobject, jintArray data, jintArray fft_data)
{
    fft_from_int(env, data, fft_data, do_fftr_raw);
}

extern "C"
JNIEXPORT void JNICALL
Java_com_bg7yoz_ft8cn_ui_SpectrumView_getFFTDataFloat(JNIEnv* env, jobject, jfloatArray data, jintArray fft_data)
{
    fft_from_float(env, data, fft_data, do_fftr);
}

extern "C"
JNIEXPORT void JNICALL
Java_com_bg7yoz_ft8cn_ui_SpectrumView_getFFTDataRawFloat(JNIEnv* env, jobject, jfloatArray data, jintArray fft_data)
{
    fft_from_float(env, data, fft_data, do_fftr_raw);
}
