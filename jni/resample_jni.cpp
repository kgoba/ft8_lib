#include <jni.h>
#include <cstdlib>
#include <cmath>
#include <cstring>

#include "jni/jni_log.h"

// ============================================================================
// Core resampling: linear interpolation
// ============================================================================

/// Resample audio with anti-aliasing.
/// When downsampling, applies a box-average low-pass filter to prevent aliasing.
/// When upsampling (or same rate), uses linear interpolation.
/// @param[in] input  Input samples
/// @param[in] input_len Number of input samples (after channel extraction)
/// @param[in] input_rate Input sample rate
/// @param[in] output_rate Output sample rate
/// @param[out] output_len Number of output samples (written by this function)
/// @return Allocated float array of resampled data (caller frees)
static float* resample_linear(const float* input, int input_len, int input_rate, int output_rate, int* output_len)
{
    if (input_len <= 0 || input_rate <= 0 || output_rate <= 0)
    {
        *output_len = 0;
        return nullptr;
    }

    double ratio = (double)output_rate / (double)input_rate;
    double out_len_d = input_len * ratio;
    if (out_len_d > 10000000.0 || out_len_d <= 0.0)
    {
        JNI_LOGW("resample_linear: output too large (%.0f samples)\n", out_len_d);
        *output_len = 0;
        return nullptr;
    }
    *output_len = (int)out_len_d;
    if (*output_len <= 0)
    {
        *output_len = 0;
        return nullptr;
    }

    float* output = (float*)malloc(*output_len * sizeof(float));
    if (output == nullptr)
    {
        *output_len = 0;
        return nullptr;
    }

    if (output_rate < input_rate)
    {
        // Downsampling — average over a window to anti-alias before decimation.
        // Window width in input samples corresponds to one output sample period.
        double window = 1.0 / ratio;
        double half_w = window / 2.0;
        for (int i = 0; i < *output_len; ++i)
        {
            double center = i / ratio;
            int lo = (int)(center - half_w);
            int hi = (int)(center + half_w);
            if (lo < 0)
                lo = 0;
            if (hi >= input_len)
                hi = input_len - 1;
            float sum = 0;
            for (int j = lo; j <= hi; ++j)
            {
                sum += input[j];
            }
            output[i] = sum / (hi - lo + 1);
        }
    }
    else
    {
        // Upsampling or same rate — linear interpolation
        for (int i = 0; i < *output_len; ++i)
        {
            double src_pos = i / ratio;
            int idx = (int)src_pos;
            float frac = (float)(src_pos - idx);

            if (idx + 1 < input_len)
            {
                output[i] = input[idx] * (1.0f - frac) + input[idx + 1] * frac;
            }
            else if (idx < input_len)
            {
                output[i] = input[idx];
            }
            else
            {
                output[i] = 0.0f;
            }
        }
    }

    return output;
}

/// Extract mono from multi-channel data (take first channel = every Nth sample)
static float* extract_mono_short(const jshort* data, int total_samples, int channels, int* mono_len)
{
    if (channels <= 0)
    {
        JNI_LOGW("extract_mono_short: invalid channels=%d\n", channels);
        *mono_len = 0;
        return nullptr;
    }
    *mono_len = total_samples / channels;
    float* mono = (float*)malloc(*mono_len * sizeof(float));
    if (mono == nullptr)
    {
        *mono_len = 0;
        return nullptr;
    }
    for (int i = 0; i < *mono_len; ++i)
    {
        mono[i] = data[i * channels] / 32768.0f;
    }
    return mono;
}

static float* extract_mono_float(const jfloat* data, int total_samples, int channels, int* mono_len)
{
    if (channels <= 0)
    {
        JNI_LOGW("extract_mono_float: invalid channels=%d\n", channels);
        *mono_len = 0;
        return nullptr;
    }
    *mono_len = total_samples / channels;
    float* mono = (float*)malloc(*mono_len * sizeof(float));
    if (mono == nullptr)
    {
        *mono_len = 0;
        return nullptr;
    }
    for (int i = 0; i < *mono_len; ++i)
    {
        mono[i] = data[i * channels];
    }
    return mono;
}

// ============================================================================
// JNI methods: 6 resample variants
// ============================================================================

extern "C"
JNIEXPORT jshortArray JNICALL
Java_com_bg7yoz_ft8cn_wave_FT8Resample_get16Resample16(JNIEnv* env, jclass,
    jshortArray inputData, jint inputRate, jint outputRate, jint channels)
{
    int arr_len = env->GetArrayLength(inputData);
    jshort* in_buf = env->GetShortArrayElements(inputData, nullptr);
    if (in_buf == nullptr)
        return nullptr;

    int mono_len;
    float* mono = extract_mono_short(in_buf, arr_len, channels, &mono_len);
    env->ReleaseShortArrayElements(inputData, in_buf, JNI_ABORT);
    if (mono == nullptr)
        return nullptr;

    int out_len;
    float* resampled = resample_linear(mono, mono_len, inputRate, outputRate, &out_len);
    free(mono);
    if (resampled == nullptr)
        return nullptr;

    jshortArray result = env->NewShortArray(out_len);
    if (result != nullptr)
    {
        jshort* out_buf = env->GetShortArrayElements(result, nullptr);
        if (out_buf != nullptr)
        {
            for (int i = 0; i < out_len; ++i)
            {
                float v = resampled[i];
                if (v > 1.0f) v = 1.0f;
                else if (v < -1.0f) v = -1.0f;
                out_buf[i] = (jshort)(v * 32767.0f);
            }
            env->ReleaseShortArrayElements(result, out_buf, JNI_COMMIT);
        }
        else
        {
            result = nullptr;
        }
    }
    free(resampled);
    return result;
}

extern "C"
JNIEXPORT jfloatArray JNICALL
Java_com_bg7yoz_ft8cn_wave_FT8Resample_get32Resample16(JNIEnv* env, jclass,
    jshortArray inputData, jint inputRate, jint outputRate, jint channels)
{
    int arr_len = env->GetArrayLength(inputData);
    jshort* in_buf = env->GetShortArrayElements(inputData, nullptr);
    if (in_buf == nullptr)
        return nullptr;

    int mono_len;
    float* mono = extract_mono_short(in_buf, arr_len, channels, &mono_len);
    env->ReleaseShortArrayElements(inputData, in_buf, JNI_ABORT);
    if (mono == nullptr)
        return nullptr;

    int out_len;
    float* resampled = resample_linear(mono, mono_len, inputRate, outputRate, &out_len);
    free(mono);
    if (resampled == nullptr)
        return nullptr;

    jfloatArray result = env->NewFloatArray(out_len);
    if (result != nullptr)
    {
        env->SetFloatArrayRegion(result, 0, out_len, resampled);
    }
    free(resampled);
    return result;
}

extern "C"
JNIEXPORT jshortArray JNICALL
Java_com_bg7yoz_ft8cn_wave_FT8Resample_get16Resample32(JNIEnv* env, jclass,
    jfloatArray inputData, jint inputRate, jint outputRate, jint channels)
{
    int arr_len = env->GetArrayLength(inputData);
    jfloat* in_buf = env->GetFloatArrayElements(inputData, nullptr);
    if (in_buf == nullptr)
        return nullptr;

    int mono_len;
    float* mono = extract_mono_float(in_buf, arr_len, channels, &mono_len);
    env->ReleaseFloatArrayElements(inputData, in_buf, JNI_ABORT);
    if (mono == nullptr)
        return nullptr;

    int out_len;
    float* resampled = resample_linear(mono, mono_len, inputRate, outputRate, &out_len);
    free(mono);
    if (resampled == nullptr)
        return nullptr;

    jshortArray result = env->NewShortArray(out_len);
    if (result != nullptr)
    {
        jshort* out_buf = env->GetShortArrayElements(result, nullptr);
        if (out_buf != nullptr)
        {
            for (int i = 0; i < out_len; ++i)
            {
                float v = resampled[i];
                if (v > 1.0f) v = 1.0f;
                else if (v < -1.0f) v = -1.0f;
                out_buf[i] = (jshort)(v * 32767.0f);
            }
            env->ReleaseShortArrayElements(result, out_buf, JNI_COMMIT);
        }
        else
        {
            result = nullptr;
        }
    }
    free(resampled);
    return result;
}

extern "C"
JNIEXPORT jfloatArray JNICALL
Java_com_bg7yoz_ft8cn_wave_FT8Resample_get32Resample32(JNIEnv* env, jclass,
    jfloatArray inputData, jint inputRate, jint outputRate, jint channels)
{
    int arr_len = env->GetArrayLength(inputData);
    jfloat* in_buf = env->GetFloatArrayElements(inputData, nullptr);
    if (in_buf == nullptr)
        return nullptr;

    int mono_len;
    float* mono = extract_mono_float(in_buf, arr_len, channels, &mono_len);
    env->ReleaseFloatArrayElements(inputData, in_buf, JNI_ABORT);
    if (mono == nullptr)
        return nullptr;

    int out_len;
    float* resampled = resample_linear(mono, mono_len, inputRate, outputRate, &out_len);
    free(mono);
    if (resampled == nullptr)
        return nullptr;

    jfloatArray result = env->NewFloatArray(out_len);
    if (result != nullptr)
    {
        env->SetFloatArrayRegion(result, 0, out_len, resampled);
    }
    free(resampled);
    return result;
}

extern "C"
JNIEXPORT jbyteArray JNICALL
Java_com_bg7yoz_ft8cn_wave_FT8Resample_get8Resample16(JNIEnv* env, jclass,
    jshortArray inputData, jint inputRate, jint outputRate, jint channels)
{
    int arr_len = env->GetArrayLength(inputData);
    jshort* in_buf = env->GetShortArrayElements(inputData, nullptr);
    if (in_buf == nullptr)
        return nullptr;

    int mono_len;
    float* mono = extract_mono_short(in_buf, arr_len, channels, &mono_len);
    env->ReleaseShortArrayElements(inputData, in_buf, JNI_ABORT);
    if (mono == nullptr)
        return nullptr;

    int out_len;
    float* resampled = resample_linear(mono, mono_len, inputRate, outputRate, &out_len);
    free(mono);
    if (resampled == nullptr)
        return nullptr;

    jbyteArray result = env->NewByteArray(out_len);
    if (result != nullptr)
    {
        jbyte* out_buf = env->GetByteArrayElements(result, nullptr);
        if (out_buf != nullptr)
        {
            for (int i = 0; i < out_len; ++i)
            {
                float v = resampled[i];
                if (v > 1.0f) v = 1.0f;
                else if (v < -1.0f) v = -1.0f;
                // Convert to unsigned 8-bit PCM (0-255, centered at 128).
                // Java caller must use (b & 0xFF) to recover the unsigned value.
                out_buf[i] = (jbyte)((int)(v * 127.0f + 128.0f) & 0xFF);
            }
            env->ReleaseByteArrayElements(result, out_buf, JNI_COMMIT);
        }
        else
        {
            result = nullptr;
        }
    }
    free(resampled);
    return result;
}

extern "C"
JNIEXPORT jbyteArray JNICALL
Java_com_bg7yoz_ft8cn_wave_FT8Resample_get8Resample32(JNIEnv* env, jclass,
    jfloatArray inputData, jint inputRate, jint outputRate, jint channels)
{
    int arr_len = env->GetArrayLength(inputData);
    jfloat* in_buf = env->GetFloatArrayElements(inputData, nullptr);
    if (in_buf == nullptr)
        return nullptr;

    int mono_len;
    float* mono = extract_mono_float(in_buf, arr_len, channels, &mono_len);
    env->ReleaseFloatArrayElements(inputData, in_buf, JNI_ABORT);
    if (mono == nullptr)
        return nullptr;

    int out_len;
    float* resampled = resample_linear(mono, mono_len, inputRate, outputRate, &out_len);
    free(mono);
    if (resampled == nullptr)
        return nullptr;

    jbyteArray result = env->NewByteArray(out_len);
    if (result != nullptr)
    {
        jbyte* out_buf = env->GetByteArrayElements(result, nullptr);
        if (out_buf != nullptr)
        {
            for (int i = 0; i < out_len; ++i)
            {
                float v = resampled[i];
                if (v > 1.0f) v = 1.0f;
                else if (v < -1.0f) v = -1.0f;
                out_buf[i] = (jbyte)((int)(v * 127.0f + 128.0f) & 0xFF);
            }
            env->ReleaseByteArrayElements(result, out_buf, JNI_COMMIT);
        }
        else
        {
            result = nullptr;
        }
    }
    free(resampled);
    return result;
}
