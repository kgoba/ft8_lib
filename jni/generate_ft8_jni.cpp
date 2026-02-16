#include <jni.h>
#include <cstring>
#include <cstdlib>

#include "jni/jni_log.h"

extern "C" {
#include "ft8/message.h"
#include "ft8/encode.h"
#include "ft8/synth.h"
}

/// Convert a Java string to a C string (UTF-8).
/// Caller must free the returned pointer.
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
Java_com_bg7yoz_ft8cn_ft8transmit_GenerateFT8_pack77(JNIEnv* env, jclass, jstring msg, jbyteArray c77)
{
    char* str = jstring_to_cstr(env, msg);
    if (str == nullptr)
        return -1;

    jbyte* buffer = env->GetByteArrayElements(c77, nullptr);
    if (buffer == nullptr)
    {
        free(str);
        return -1;
    }

    ftx_message_t message;
    ftx_message_init(&message);
    ftx_message_rc_t rc = ftx_message_encode(&message, nullptr, str);

    if (rc == FTX_MESSAGE_RC_OK)
    {
        memcpy(buffer, message.payload, FTX_PAYLOAD_LENGTH_BYTES);
    }

    env->ReleaseByteArrayElements(c77, buffer, JNI_COMMIT);
    free(str);
    return (jint)rc;
}

extern "C"
JNIEXPORT jint JNICALL
Java_com_bg7yoz_ft8cn_ft8transmit_GenerateFT8_packFreeTextTo77(JNIEnv* env, jclass, jstring msg, jbyteArray c77)
{
    char* str = jstring_to_cstr(env, msg);
    if (str == nullptr)
        return -1;

    jbyte* buffer = env->GetByteArrayElements(c77, nullptr);
    if (buffer == nullptr)
    {
        free(str);
        return -1;
    }

    ftx_message_t message;
    ftx_message_init(&message);
    ftx_message_rc_t rc = ftx_message_encode_free(&message, str);

    if (rc == FTX_MESSAGE_RC_OK)
    {
        memcpy(buffer, message.payload, FTX_PAYLOAD_LENGTH_BYTES);
    }

    env->ReleaseByteArrayElements(c77, buffer, JNI_COMMIT);
    free(str);
    return (jint)rc;
}

extern "C"
JNIEXPORT void JNICALL
Java_com_bg7yoz_ft8cn_ft8transmit_GenerateFT8_ft8_1encode(JNIEnv* env, jclass, jbyteArray payload, jbyteArray tones)
{
    jbyte* payload_buf = env->GetByteArrayElements(payload, nullptr);
    jbyte* tones_buf = env->GetByteArrayElements(tones, nullptr);
    if (payload_buf == nullptr || tones_buf == nullptr)
    {
        if (payload_buf) env->ReleaseByteArrayElements(payload, payload_buf, JNI_ABORT);
        if (tones_buf) env->ReleaseByteArrayElements(tones, tones_buf, JNI_ABORT);
        return;
    }

    ft8_encode((const uint8_t*)payload_buf, (uint8_t*)tones_buf);

    env->ReleaseByteArrayElements(payload, payload_buf, JNI_ABORT);
    env->ReleaseByteArrayElements(tones, tones_buf, JNI_COMMIT);
}

extern "C"
JNIEXPORT void JNICALL
Java_com_bg7yoz_ft8cn_ft8transmit_GenerateFT8_synth_1gfsk(JNIEnv* env, jclass,
    jbyteArray symbols, jint n_sym, jfloat f0, jfloat symbol_bt, jfloat symbol_period,
    jint signal_rate, jfloatArray signal, jint offset)
{
    if (signal_rate <= 0 || symbol_period <= 0 || n_sym <= 0)
    {
        JNI_LOGW("synth_1gfsk: invalid params (signal_rate=%d, n_sym=%d)\n", (int)signal_rate, (int)n_sym);
        return;
    }

    int n_spsym = (int)(0.5f + signal_rate * symbol_period);
    int n_wave = n_sym * n_spsym;
    int sig_len = env->GetArrayLength(signal);
    if (offset < 0 || offset + n_wave > sig_len)
    {
        JNI_LOGW("synth_1gfsk: offset out of bounds (offset=%d, n_wave=%d, sig_len=%d)\n", (int)offset, n_wave, sig_len);
        return;
    }

    jbyte* sym_buf = env->GetByteArrayElements(symbols, nullptr);
    jfloat* sig_buf = env->GetFloatArrayElements(signal, nullptr);
    if (sym_buf == nullptr || sig_buf == nullptr)
    {
        if (sym_buf) env->ReleaseByteArrayElements(symbols, sym_buf, JNI_ABORT);
        if (sig_buf) env->ReleaseFloatArrayElements(signal, sig_buf, JNI_ABORT);
        return;
    }

    synth_gfsk((const uint8_t*)sym_buf, n_sym, f0, symbol_bt, symbol_period, signal_rate, sig_buf + offset);

    env->ReleaseByteArrayElements(symbols, sym_buf, JNI_ABORT);
    env->ReleaseFloatArrayElements(signal, sig_buf, JNI_COMMIT);
}
