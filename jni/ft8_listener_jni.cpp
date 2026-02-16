#include <jni.h>
#include <cstring>
#include <cstdlib>
#include <cstdint>
#include <cmath>

extern "C" {
#include "jni/decoder_state.h"
#include "ft8/decode.h"
#include "ft8/encode.h"
#include "ft8/message.h"
#include "ft8/constants.h"
#include "ft8/synth.h"
#include "common/monitor.h"
}

// ============================================================================
// Ft8Message field ID cache
// ============================================================================

static bool g_fields_cached = false;

static jfieldID fid_utcTime;
static jfieldID fid_isValid;
static jfieldID fid_time_sec;
static jfieldID fid_freq_hz;
static jfieldID fid_score;
static jfieldID fid_snr;
static jfieldID fid_messageHash;
static jfieldID fid_i3;
static jfieldID fid_n3;
static jfieldID fid_callsignFrom;
static jfieldID fid_callsignTo;
static jfieldID fid_extraInfo;
static jfieldID fid_maidenGrid;
static jfieldID fid_report;
static jfieldID fid_r_flag;
static jfieldID fid_rtty_tu;
static jfieldID fid_eu_serial;
static jfieldID fid_modifier;
static jfieldID fid_rtty_state;
static jfieldID fid_arrl_rac;
static jfieldID fid_arrl_class;
static jfieldID fid_dx_call_to2;
static jfieldID fid_callFromHash10;
static jfieldID fid_callFromHash12;
static jfieldID fid_callFromHash22;
static jfieldID fid_callToHash10;
static jfieldID fid_callToHash12;
static jfieldID fid_callToHash22;

static bool cache_ft8message_fields(JNIEnv* env, jobject ft8msg)
{
    if (g_fields_cached)
        return true;

    jclass cls = env->GetObjectClass(ft8msg);
    if (cls == nullptr)
        return false;

#define CACHE_FIELD(name, sig) \
    fid_##name = env->GetFieldID(cls, #name, sig); \
    if (fid_##name == nullptr) return false;

    CACHE_FIELD(utcTime, "J")
    CACHE_FIELD(isValid, "Z")
    CACHE_FIELD(time_sec, "F")
    CACHE_FIELD(freq_hz, "F")
    CACHE_FIELD(score, "I")
    CACHE_FIELD(snr, "I")
    CACHE_FIELD(messageHash, "I")
    CACHE_FIELD(i3, "I")
    CACHE_FIELD(n3, "I")
    CACHE_FIELD(callsignFrom, "Ljava/lang/String;")
    CACHE_FIELD(callsignTo, "Ljava/lang/String;")
    CACHE_FIELD(extraInfo, "Ljava/lang/String;")
    CACHE_FIELD(maidenGrid, "Ljava/lang/String;")
    CACHE_FIELD(report, "I")
    CACHE_FIELD(r_flag, "I")
    CACHE_FIELD(rtty_tu, "I")
    CACHE_FIELD(eu_serial, "I")
    CACHE_FIELD(modifier, "Ljava/lang/String;")
    CACHE_FIELD(rtty_state, "Ljava/lang/String;")
    CACHE_FIELD(arrl_rac, "Ljava/lang/String;")
    CACHE_FIELD(arrl_class, "Ljava/lang/String;")
    CACHE_FIELD(dx_call_to2, "Ljava/lang/String;")
    CACHE_FIELD(callFromHash10, "J")
    CACHE_FIELD(callFromHash12, "J")
    CACHE_FIELD(callFromHash22, "J")
    CACHE_FIELD(callToHash10, "J")
    CACHE_FIELD(callToHash12, "J")
    CACHE_FIELD(callToHash22, "J")

#undef CACHE_FIELD

    g_fields_cached = true;
    return true;
}

// ============================================================================
// Helper: set a Java String field, handling null
// ============================================================================
static void set_string_field(JNIEnv* env, jobject obj, jfieldID fid, const char* value)
{
    if (value != nullptr && value[0] != '\0')
    {
        jstring jstr = env->NewStringUTF(value);
        env->SetObjectField(obj, fid, jstr);
        env->DeleteLocalRef(jstr);
    }
    else
    {
        env->SetObjectField(obj, fid, nullptr);
    }
}

// ============================================================================
// Helper: parse signal report from extra string (e.g. "+05", "-12", "R+05")
// Returns 0 if not a report
// ============================================================================
static int parse_report(const char* extra, int* r_flag)
{
    *r_flag = 0;
    if (extra == nullptr || extra[0] == '\0')
        return 0;

    const char* p = extra;
    if (*p == 'R')
    {
        *r_flag = 1;
        p++;
    }
    if (*p == '+' || *p == '-')
    {
        return atoi(p);
    }
    return 0;
}

// ============================================================================
// Helper: extract modifier (/R, /P) from callsign, strip it in place
// ============================================================================
static const char* extract_modifier(char* call)
{
    int len = strlen(call);
    if (len >= 2)
    {
        if (call[len - 2] == '/' && call[len - 1] == 'R')
        {
            call[len - 2] = '\0';
            return "/R";
        }
        if (call[len - 2] == '/' && call[len - 1] == 'P')
        {
            call[len - 2] = '\0';
            return "/P";
        }
    }
    return "";
}

// ============================================================================
// Helper: compute SNR estimate from candidate score
// Rough approximation: SNR ≈ score/2 - 24 (empirical from WSJT-X behavior)
// ============================================================================
static int estimate_snr(int score)
{
    // The sync score correlates with SNR; this is a rough approximation
    int snr = (score / 2) - 24;
    if (snr < -24) snr = -24;
    if (snr > 50) snr = 50;
    return snr;
}

// ============================================================================
// FT8SignalListener JNI methods
// ============================================================================

extern "C"
JNIEXPORT jlong JNICALL
Java_com_bg7yoz_ft8cn_ft8listener_FT8SignalListener_InitDecoder(JNIEnv* env, jobject,
    jlong utcTime, jint sampleRate, jint num_samples, jboolean isFt8)
{
    decoder_t* dec = decoder_init((long)utcTime, (int)sampleRate, (int)num_samples, (bool)isFt8);
    return (jlong)(intptr_t)dec;
}

extern "C"
JNIEXPORT void JNICALL
Java_com_bg7yoz_ft8cn_ft8listener_FT8SignalListener_DecoderMonitorPress(JNIEnv* env, jobject,
    jintArray buffer, jlong decoder)
{
    decoder_t* dec = (decoder_t*)(intptr_t)decoder;
    if (dec == nullptr)
        return;

    int arr_len = env->GetArrayLength(buffer);
    jint* c_array = env->GetIntArrayElements(buffer, nullptr);
    if (c_array == nullptr)
        return;

    // Convert int16 samples to float and feed to monitor one block at a time
    int block_size = dec->monitor.block_size;
    float* float_buf = (float*)malloc(block_size * sizeof(float));
    if (float_buf == nullptr)
    {
        env->ReleaseIntArrayElements(buffer, c_array, JNI_ABORT);
        return;
    }

    int offset = 0;
    while (offset + block_size <= arr_len)
    {
        for (int i = 0; i < block_size; ++i)
        {
            float_buf[i] = c_array[offset + i] / 32768.0f;
        }
        monitor_process(&dec->monitor, float_buf);
        offset += block_size;
    }

    free(float_buf);
    env->ReleaseIntArrayElements(buffer, c_array, JNI_ABORT);
}

extern "C"
JNIEXPORT void JNICALL
Java_com_bg7yoz_ft8cn_ft8listener_FT8SignalListener_DecoderMonitorPressFloat(JNIEnv* env, jobject,
    jfloatArray buffer, jlong decoder)
{
    decoder_t* dec = (decoder_t*)(intptr_t)decoder;
    if (dec == nullptr)
        return;

    int arr_len = env->GetArrayLength(buffer);
    jfloat* c_array = env->GetFloatArrayElements(buffer, nullptr);
    if (c_array == nullptr)
        return;

    int block_size = dec->monitor.block_size;
    int offset = 0;
    while (offset + block_size <= arr_len)
    {
        monitor_process(&dec->monitor, c_array + offset);
        offset += block_size;
    }

    env->ReleaseFloatArrayElements(buffer, c_array, JNI_ABORT);
}

extern "C"
JNIEXPORT jint JNICALL
Java_com_bg7yoz_ft8cn_ft8listener_FT8SignalListener_DecoderFt8FindSync(JNIEnv* env, jobject, jlong decoder)
{
    decoder_t* dec = (decoder_t*)(intptr_t)decoder;
    if (dec == nullptr)
        return 0;

    dec->num_candidates = ftx_find_candidates(&dec->monitor.wf, DECODER_MAX_CANDIDATES, dec->candidates, 0);
    return (jint)dec->num_candidates;
}

extern "C"
JNIEXPORT jboolean JNICALL
Java_com_bg7yoz_ft8cn_ft8listener_FT8SignalListener_DecoderFt8Analysis(JNIEnv* env, jobject,
    jint idx, jlong decoder, jobject ft8Message)
{
    decoder_t* dec = (decoder_t*)(intptr_t)decoder;
    if (dec == nullptr || idx < 0 || idx >= dec->num_candidates)
        return JNI_FALSE;

    // Cache Ft8Message field IDs on first call
    if (!cache_ft8message_fields(env, ft8Message))
        return JNI_FALSE;

    // Set thread-local decoder for hash callbacks
    decoder_set_current(dec);

    // Attempt to decode the candidate
    ftx_message_t message;
    ftx_message_init(&message);
    ftx_decode_status_t status;
    memset(&status, 0, sizeof(status));

    const ftx_candidate_t* cand = &dec->candidates[idx];

    // Compute frequency and time from candidate position
    float symbol_period = (dec->monitor_config.protocol == FTX_PROTOCOL_FT4)
                              ? FT4_SYMBOL_PERIOD
                              : FT8_SYMBOL_PERIOD;
    float freq_hz = (cand->freq_offset + (float)cand->freq_sub / dec->monitor.wf.freq_osr) / symbol_period;
    float time_sec = (cand->time_offset + (float)cand->time_sub / dec->monitor.wf.time_osr) * symbol_period;

    bool ok = ftx_decode_candidate(&dec->monitor.wf, cand, dec->max_ldpc_iterations, &message, &status);
    if (!ok)
        return JNI_FALSE;

    // Dedup check
    if (decoder_is_duplicate(dec, &message))
        return JNI_FALSE;

    // Add to decoded list
    decoder_add_decoded(dec, &message);

    // Save for DecoderGetA91
    dec->last_message = message;

    // ---- Populate the Ft8Message Java object ----

    uint8_t i3 = ftx_message_get_i3(&message);
    uint8_t n3 = ftx_message_get_n3(&message);

    env->SetLongField(ft8Message, fid_utcTime, (jlong)dec->utc_time);
    env->SetBooleanField(ft8Message, fid_isValid, JNI_TRUE);
    env->SetFloatField(ft8Message, fid_time_sec, time_sec);
    env->SetFloatField(ft8Message, fid_freq_hz, freq_hz);
    env->SetIntField(ft8Message, fid_score, cand->score);
    env->SetIntField(ft8Message, fid_snr, estimate_snr(cand->score));
    env->SetIntField(ft8Message, fid_messageHash, (jint)message.hash);
    env->SetIntField(ft8Message, fid_i3, (jint)i3);
    env->SetIntField(ft8Message, fid_n3, (jint)n3);

    char call_to[14] = {0};
    char call_de[14] = {0};
    char extra[20] = {0};
    ftx_field_t field_types[FTX_MAX_MESSAGE_FIELDS] = {FTX_FIELD_UNKNOWN, FTX_FIELD_UNKNOWN, FTX_FIELD_UNKNOWN};

    ftx_message_rc_t rc;
    ftx_message_type_t msg_type = ftx_message_get_type(&message);

    switch (msg_type)
    {
    case FTX_MESSAGE_TYPE_STANDARD:
        rc = ftx_message_decode_std(&message, &dec->hash_if, call_to, call_de, extra, field_types);
        if (rc == FTX_MESSAGE_RC_OK)
        {
            // Extract modifier from callsigns
            const char* mod_to = extract_modifier(call_to);
            const char* mod_de = extract_modifier(call_de);
            const char* modifier = (mod_de[0] != '\0') ? mod_de : mod_to;

            set_string_field(env, ft8Message, fid_callsignTo, call_to);
            set_string_field(env, ft8Message, fid_callsignFrom, call_de);
            set_string_field(env, ft8Message, fid_modifier, modifier);

            if (field_types[2] == FTX_FIELD_GRID)
            {
                set_string_field(env, ft8Message, fid_maidenGrid, extra);
                set_string_field(env, ft8Message, fid_extraInfo, extra);
                env->SetIntField(ft8Message, fid_report, 0);
                env->SetIntField(ft8Message, fid_r_flag, 0);
            }
            else if (field_types[2] == FTX_FIELD_RST)
            {
                int r_flag = 0;
                int report = parse_report(extra, &r_flag);
                env->SetIntField(ft8Message, fid_report, report);
                env->SetIntField(ft8Message, fid_r_flag, r_flag);
                set_string_field(env, ft8Message, fid_maidenGrid, nullptr);
                set_string_field(env, ft8Message, fid_extraInfo, extra);
            }
            else if (field_types[2] == FTX_FIELD_TOKEN)
            {
                set_string_field(env, ft8Message, fid_extraInfo, extra);
                set_string_field(env, ft8Message, fid_maidenGrid, nullptr);
                env->SetIntField(ft8Message, fid_report, 0);
                env->SetIntField(ft8Message, fid_r_flag, 0);
            }
            else
            {
                set_string_field(env, ft8Message, fid_extraInfo, extra);
                set_string_field(env, ft8Message, fid_maidenGrid, nullptr);
                env->SetIntField(ft8Message, fid_report, 0);
                env->SetIntField(ft8Message, fid_r_flag, 0);
            }
        }
        break;

    case FTX_MESSAGE_TYPE_NONSTD_CALL:
        rc = ftx_message_decode_nonstd(&message, &dec->hash_if, call_to, call_de, extra, field_types);
        if (rc == FTX_MESSAGE_RC_OK)
        {
            set_string_field(env, ft8Message, fid_callsignTo, call_to);
            set_string_field(env, ft8Message, fid_callsignFrom, call_de);
            set_string_field(env, ft8Message, fid_extraInfo, extra);
            set_string_field(env, ft8Message, fid_modifier, "");
            set_string_field(env, ft8Message, fid_maidenGrid, nullptr);
            env->SetIntField(ft8Message, fid_report, 0);
            env->SetIntField(ft8Message, fid_r_flag, 0);
        }
        break;

    case FTX_MESSAGE_TYPE_FREE_TEXT:
    {
        char text[14] = {0};
        ftx_message_decode_free(&message, text);
        // For free text, put the whole thing in extraInfo
        set_string_field(env, ft8Message, fid_callsignTo, nullptr);
        set_string_field(env, ft8Message, fid_callsignFrom, nullptr);
        set_string_field(env, ft8Message, fid_extraInfo, text);
        set_string_field(env, ft8Message, fid_modifier, "");
        set_string_field(env, ft8Message, fid_maidenGrid, nullptr);
        env->SetIntField(ft8Message, fid_report, 0);
        env->SetIntField(ft8Message, fid_r_flag, 0);
        break;
    }

    case FTX_MESSAGE_TYPE_TELEMETRY:
    {
        char hex[19] = {0};
        ftx_message_decode_telemetry_hex(&message, hex);
        set_string_field(env, ft8Message, fid_callsignTo, nullptr);
        set_string_field(env, ft8Message, fid_callsignFrom, nullptr);
        set_string_field(env, ft8Message, fid_extraInfo, hex);
        set_string_field(env, ft8Message, fid_modifier, "");
        set_string_field(env, ft8Message, fid_maidenGrid, nullptr);
        env->SetIntField(ft8Message, fid_report, 0);
        env->SetIntField(ft8Message, fid_r_flag, 0);
        break;
    }

    case FTX_MESSAGE_TYPE_ARRL_FD:
    {
        // Decode as standard, then extract field day specific fields
        char full_msg[FTX_MAX_MESSAGE_LENGTH + 1] = {0};
        ftx_message_offsets_t offsets;
        rc = ftx_message_decode(&message, &dec->hash_if, full_msg, &offsets);
        if (rc == FTX_MESSAGE_RC_OK)
        {
            // Parse field day format: "CALL1 CALL2 R CLASS SECTION"
            // The decode gives us the full message text; extract fields
            set_string_field(env, ft8Message, fid_callsignTo, nullptr);
            set_string_field(env, ft8Message, fid_callsignFrom, nullptr);
            set_string_field(env, ft8Message, fid_extraInfo, full_msg);
            set_string_field(env, ft8Message, fid_modifier, "");
            set_string_field(env, ft8Message, fid_maidenGrid, nullptr);
        }
        break;
    }

    case FTX_MESSAGE_TYPE_ARRL_RTTY:
    {
        char full_msg[FTX_MAX_MESSAGE_LENGTH + 1] = {0};
        ftx_message_offsets_t offsets;
        rc = ftx_message_decode(&message, &dec->hash_if, full_msg, &offsets);
        if (rc == FTX_MESSAGE_RC_OK)
        {
            set_string_field(env, ft8Message, fid_callsignTo, nullptr);
            set_string_field(env, ft8Message, fid_callsignFrom, nullptr);
            set_string_field(env, ft8Message, fid_extraInfo, full_msg);
            set_string_field(env, ft8Message, fid_modifier, "");
            set_string_field(env, ft8Message, fid_maidenGrid, nullptr);
        }
        break;
    }

    default:
    {
        // Fallback: use generic decode
        char full_msg[FTX_MAX_MESSAGE_LENGTH + 1] = {0};
        ftx_message_offsets_t offsets;
        rc = ftx_message_decode(&message, &dec->hash_if, full_msg, &offsets);
        if (rc == FTX_MESSAGE_RC_OK)
        {
            set_string_field(env, ft8Message, fid_callsignTo, nullptr);
            set_string_field(env, ft8Message, fid_callsignFrom, nullptr);
            set_string_field(env, ft8Message, fid_extraInfo, full_msg);
            set_string_field(env, ft8Message, fid_modifier, "");
            set_string_field(env, ft8Message, fid_maidenGrid, nullptr);
        }
        break;
    }
    }

    // Compute callsign hashes
    if (call_de[0] != '\0' && call_de[0] != '<')
    {
        // Strip angle brackets if present for hashing
        char* clean = call_de;
        env->SetLongField(ft8Message, fid_callFromHash10, (jlong)ftx_callsign_hash10(clean));
        env->SetLongField(ft8Message, fid_callFromHash12, (jlong)ftx_callsign_hash12(clean));
        env->SetLongField(ft8Message, fid_callFromHash22, (jlong)ftx_callsign_hash22(clean));
    }
    else
    {
        env->SetLongField(ft8Message, fid_callFromHash10, 0);
        env->SetLongField(ft8Message, fid_callFromHash12, 0);
        env->SetLongField(ft8Message, fid_callFromHash22, 0);
    }

    if (call_to[0] != '\0' && call_to[0] != '<')
    {
        char* clean = call_to;
        env->SetLongField(ft8Message, fid_callToHash10, (jlong)ftx_callsign_hash10(clean));
        env->SetLongField(ft8Message, fid_callToHash12, (jlong)ftx_callsign_hash12(clean));
        env->SetLongField(ft8Message, fid_callToHash22, (jlong)ftx_callsign_hash22(clean));
    }
    else
    {
        env->SetLongField(ft8Message, fid_callToHash10, 0);
        env->SetLongField(ft8Message, fid_callToHash12, 0);
        env->SetLongField(ft8Message, fid_callToHash22, 0);
    }

    return JNI_TRUE;
}

extern "C"
JNIEXPORT void JNICALL
Java_com_bg7yoz_ft8cn_ft8listener_FT8SignalListener_DeleteDecoder(JNIEnv* env, jobject, jlong decoder)
{
    decoder_t* dec = (decoder_t*)(intptr_t)decoder;
    decoder_free(dec);
}

extern "C"
JNIEXPORT void JNICALL
Java_com_bg7yoz_ft8cn_ft8listener_FT8SignalListener_DecoderFt8Reset(JNIEnv* env, jobject,
    jlong decoder, jlong utcTime, jint num_samples)
{
    decoder_t* dec = (decoder_t*)(intptr_t)decoder;
    if (dec != nullptr)
    {
        decoder_reset(dec, (long)utcTime, (int)num_samples);
    }
}

extern "C"
JNIEXPORT jbyteArray JNICALL
Java_com_bg7yoz_ft8cn_ft8listener_FT8SignalListener_DecoderGetA91(JNIEnv* env, jobject, jlong decoder)
{
    decoder_t* dec = (decoder_t*)(intptr_t)decoder;
    if (dec == nullptr)
        return nullptr;

    jbyteArray result = env->NewByteArray(FTX_PAYLOAD_LENGTH_BYTES);
    if (result == nullptr)
        return nullptr;

    env->SetByteArrayRegion(result, 0, FTX_PAYLOAD_LENGTH_BYTES, (const jbyte*)dec->last_message.payload);
    return result;
}

extern "C"
JNIEXPORT void JNICALL
Java_com_bg7yoz_ft8cn_ft8listener_FT8SignalListener_setDecodeMode(JNIEnv* env, jobject,
    jlong decoder, jboolean isDeep)
{
    decoder_t* dec = (decoder_t*)(intptr_t)decoder;
    if (dec != nullptr)
    {
        dec->max_ldpc_iterations = isDeep ? 25 : 12;
    }
}

// ============================================================================
// ReBuildSignal JNI methods
// ============================================================================

/// Helper: zero out waterfall bins at a signal's time/frequency position
static void set_mag_to_zero(WF_ELEM_T* mag, int index, int max_size)
{
    if (index >= 0 && index < max_size)
    {
#ifdef WATERFALL_USE_PHASE
        mag[index].mag = 0;
        mag[index].phase = 0;
#else
        mag[index] = 0;
#endif
    }
}

extern "C"
JNIEXPORT void JNICALL
Java_com_bg7yoz_ft8cn_ft8listener_ReBuildSignal_doSubtractSignal(JNIEnv* env, jclass,
    jlong decoder, jbyteArray payload, jint sample_rate, jfloat frequency, jfloat time_sec)
{
    decoder_t* dec = (decoder_t*)(intptr_t)decoder;
    if (dec == nullptr || payload == nullptr)
        return;

    jbyte* c_payload = env->GetByteArrayElements(payload, nullptr);
    if (c_payload == nullptr)
        return;

    ftx_waterfall_t* wf = &dec->monitor.wf;
    float symbol_period = (dec->monitor_config.protocol == FTX_PROTOCOL_FT4)
                              ? FT4_SYMBOL_PERIOD
                              : FT8_SYMBOL_PERIOD;
    int num_tones = (dec->monitor_config.protocol == FTX_PROTOCOL_FT4) ? FT4_NN : FT8_NN;

    // Re-encode the message to get the tone sequence
    uint8_t tones[FT8_NN]; // FT8_NN > FT4_NN, safe for both
    if (dec->monitor_config.protocol == FTX_PROTOCOL_FT4)
    {
        ft4_encode((const uint8_t*)c_payload, tones);
    }
    else
    {
        ft8_encode((const uint8_t*)c_payload, tones);
    }

    // Compute the starting frequency bin and time offset in the waterfall
    int freq_bin = (int)(frequency * symbol_period + 0.5f);
    int time_offset = (int)(time_sec / symbol_period + 0.5f);

    int max_block_size = wf->max_blocks * wf->block_stride;

    // Zero out waterfall bins around the decoded signal
    for (int i = 0; i < num_tones; ++i)
    {
        int block = time_offset + i;
        if (block < 0 || block >= wf->max_blocks)
            continue;

        int base = block * wf->block_stride;
        int tone_bin = freq_bin + tones[i];

        // Zero the tone bin and neighboring bins
        for (int dt = 0; dt < wf->time_osr; ++dt)
        {
            for (int df = 0; df < wf->freq_osr; ++df)
            {
                int idx_base = base + dt * wf->freq_osr * wf->num_bins + df * wf->num_bins;
                for (int b = -2; b <= 2; ++b)
                {
                    int bin = tone_bin + b;
                    if (bin >= 0 && bin < wf->num_bins)
                    {
                        set_mag_to_zero(wf->mag, idx_base + bin, max_block_size);
                    }
                }
            }
        }
    }

    env->ReleaseByteArrayElements(payload, c_payload, JNI_ABORT);
}
