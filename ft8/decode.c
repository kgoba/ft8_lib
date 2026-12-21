#include "decode.h"
#include "constants.h"
#include "crc.h"
#include "ldpc.h"

#include <stdbool.h>
#include <math.h>

// #define LOG_LEVEL LOG_DEBUG
// #include "debug.h"

// Lookup table for y = 10*log10(1 + 10^(x/10)), where
//   y - increase in signal level dB when adding a weaker independent signal
//   x - specific relative strength of the weaker signal in dB
// Table index corresponds to x in dB (index 0: 0 dB, index 1: -1 dB etc)
static const float db_power_sum[40] = {
    3.01029995663981f, 2.53901891043867f, 2.1244260279434f, 1.76434862436485f, 1.45540463109294f,
    1.19331048066095f, 0.973227937086954f, 0.790097496525665f, 0.638920341433796f, 0.514969420252302f,
    0.413926851582251f, 0.331956199884278f, 0.265723755961025f, 0.212384019142551f, 0.16954289279533f,
    0.135209221080382f, 0.10774225511957f, 0.085799992300358f, 0.06829128312453f, 0.054333142200458f,
    0.043213737826426f, 0.034360947517284f, 0.027316043349389f, 0.021711921641451f, 0.017255250287928f,
    0.013711928326833f, 0.010895305999614f, 0.008656680827934f, 0.006877654943187f, 0.005464004928574f,
    0.004340774793186f, 0.003448354310253f, 0.002739348814965f, 0.002176083232619f, 0.001728613409904f,
    0.001373142636584f, 0.001090761428665f, 0.000866444976964f, 0.000688255828734f, 0.000546709946839f
};

/// Compute log likelihood log(p(1) / p(0)) of 174 message bits for later use in soft-decision LDPC decoding
/// @param[in] wf Waterfall data collected during message slot
/// @param[in] cand Candidate to extract the message from
/// @param[in] code_map Symbol encoding map
/// @param[out] log174 Output of decoded log likelihoods for each of the 174 message bits
static void ft4_extract_likelihood(const ftx_waterfall_t* wf, const ftx_candidate_t* cand, float* log174);
static void ft8_extract_likelihood(const ftx_waterfall_t* wf, const ftx_candidate_t* cand, float* log174);

/// Packs a string of bits each represented as a zero/non-zero byte in bit_array[],
/// as a string of packed bits starting from the MSB of the first byte of packed[]
/// @param[in] plain Array of bits (0 and nonzero values) with num_bits entires
/// @param[in] num_bits Number of bits (entries) passed in bit_array
/// @param[out] packed Byte-packed bits representing the data in bit_array
static void pack_bits(const uint8_t bit_array[], int num_bits, uint8_t packed[]);

static float max2(float a, float b);
#ifdef WATERFALL_USE_PHASE
static float max4(float a, float b, float c, float d);
#endif
static void heapify_down(ftx_candidate_t heap[], int heap_size);
static void heapify_up(ftx_candidate_t heap[], int heap_size);

static void ftx_normalize_logl(float* log174);
static void ft4_extract_symbol(const WF_ELEM_T* wf, float* logl);
static void ft8_extract_symbol(const WF_ELEM_T* wf, float* logl);
static void ft8_decode_multi_symbols(const WF_ELEM_T* wf, int num_bins, int n_syms, int bit_idx, float* log174);

static const WF_ELEM_T* get_cand_mag(const ftx_waterfall_t* wf, const ftx_candidate_t* candidate)
{
    int offset = candidate->time_offset;
    offset = (offset * wf->time_osr) + candidate->time_sub;
    offset = (offset * wf->freq_osr) + candidate->freq_sub;
    offset = (offset * wf->num_bins) + candidate->freq_offset;
    return wf->mag + offset;
}

#ifndef WATERFALL_USE_PHASE
static inline int16_t div_mul21_i32(int32_t s, int32_t mul_rec)
{
    if (s < 0)
    {
        return (int16_t)(-(((-s) * mul_rec) >> 21));
    }
    return (int16_t)((s * mul_rec) >> 21);
}

static inline uint8_t max2_u8(uint8_t a, uint8_t b)
{
    return (a >= b) ? a : b;
}
#endif

static inline int ftx_heap_insert(ftx_candidate_t heap[], int num_candidates, int heap_size, ftx_candidate_t candidate, int min_score, int* thresh)
{
    // If the heap is full AND the current candidate is better than
    // the worst in the heap, we remove the worst and make space
    if ((heap_size == num_candidates) && (candidate.score > heap[0].score))
    {
        --heap_size;
        heap[0] = heap[heap_size];
        heapify_down(heap, heap_size);
    }

    // If there's free space in the heap, we add the current candidate
    if (heap_size < num_candidates)
    {
        heap[heap_size] = candidate;
        ++heap_size;
        heapify_up(heap, heap_size);
        if (heap_size == num_candidates)
        {
            int next_min = (int)heap[0].score + 1;
            *thresh = (next_min > min_score) ? next_min : min_score;
        }
    }

    return heap_size;
}

static int ftx_build_sync_taps(
    const ftx_waterfall_t* wf,
    int time_sub,
    int freq_sub,
    int time_offset,
    const WF_ELEM_T* tap_c[],
    const WF_ELEM_T* tap_l[],
    const WF_ELEM_T* tap_r[],
    const WF_ELEM_T* tap_p[],
    const WF_ELEM_T* tap_n[],
    int* out_num_average)
{
    const int sub_off = (time_sub * wf->freq_osr + freq_sub) * wf->num_bins;
    const WF_ELEM_T* mag = wf->mag;
    int nt = 0;
    int num_average = 0;

    if (wf->protocol == FTX_PROTOCOL_FT4)
    {
        // Compute sync tap offsets over FT4 Costas blocks (1-4, 34-37, 67-70, 100-103)
        for (int m = 0; m < FT4_NUM_SYNC; ++m)
        {
            for (int k = 0; k < FT4_LENGTH_SYNC; ++k)
            {
                int block_abs = time_offset + 1 + (FT4_SYNC_OFFSET * m) + k;
                if (block_abs < 0)
                    continue;
                if (block_abs >= wf->num_blocks)
                    break;

                int sm = kFT4_Costas_pattern[m][k];
                const WF_ELEM_T* base = mag + (block_abs * wf->block_stride) + sub_off + sm;
                bool has_l = (sm > 0);
                bool has_r = (sm < 3);
                bool has_p = (k > 0) && (block_abs > 0);
                bool has_n = ((k + 1) < FT4_LENGTH_SYNC) && ((block_abs + 1) < wf->num_blocks);

                tap_c[nt] = base;
                tap_l[nt] = has_l ? (base - 1) : base;
                tap_r[nt] = has_r ? (base + 1) : base;
                tap_p[nt] = has_p ? (base - wf->block_stride) : base;
                tap_n[nt] = has_n ? (base + wf->block_stride) : base;
                num_average += (int)has_l + (int)has_r + (int)has_p + (int)has_n;
                ++nt;
            }
        }
    }
    else
    {
        // Compute sync tap offsets over FT8 Costas blocks (0-6, 36-42, 72-78)
        for (int m = 0; m < FT8_NUM_SYNC; ++m)
        {
            for (int k = 0; k < FT8_LENGTH_SYNC; ++k)
            {
                int block_abs = time_offset + (FT8_SYNC_OFFSET * m) + k;
                if (block_abs < 0)
                    continue;
                if (block_abs >= wf->num_blocks)
                    break;

                int sm = kFT8_Costas_pattern[k];
                const WF_ELEM_T* base = mag + (block_abs * wf->block_stride) + sub_off + sm;
                bool has_l = (sm > 0);
                bool has_r = (sm < 7);
                bool has_p = (k > 0) && (block_abs > 0);
                bool has_n = ((k + 1) < FT8_LENGTH_SYNC) && ((block_abs + 1) < wf->num_blocks);

                tap_c[nt] = base;
                tap_l[nt] = has_l ? (base - 1) : base;
                tap_r[nt] = has_r ? (base + 1) : base;
                tap_p[nt] = has_p ? (base - wf->block_stride) : base;
                tap_n[nt] = has_n ? (base + wf->block_stride) : base;
                num_average += (int)has_l + (int)has_r + (int)has_p + (int)has_n;
                ++nt;
            }
        }
    }

    *out_num_average = num_average;
    return nt;
}

int ftx_find_candidates(const ftx_waterfall_t* wf, int num_candidates, ftx_candidate_t heap[], int min_score)
{
    if (num_candidates <= 0)
    {
        return 0;
    }

    int num_tones = (wf->protocol == FTX_PROTOCOL_FT4) ? 4 : 8;
    int num_f = wf->num_bins - (num_tones - 1);
    if (num_f <= 0)
    {
        return 0;
    }

    int heap_size = 0;
    int thresh = min_score;
    ftx_candidate_t candidate;

    // Here we allow time offsets that exceed signal boundaries, as long as we still have all data bits.
    // I.e. we can afford to skip the first 7 or the last 7 Costas symbols, as long as we track how many
    // sync symbols we included in the score, so the score is averaged.
    for (candidate.time_sub = 0; candidate.time_sub < wf->time_osr; ++candidate.time_sub)
    {
        for (candidate.freq_sub = 0; candidate.freq_sub < wf->freq_osr; ++candidate.freq_sub)
        {
            for (candidate.time_offset = -10; candidate.time_offset < 20; ++candidate.time_offset)
            {
                const WF_ELEM_T* tap_c[FT8_NUM_SYNC * FT8_LENGTH_SYNC];
                const WF_ELEM_T* tap_l[FT8_NUM_SYNC * FT8_LENGTH_SYNC];
                const WF_ELEM_T* tap_r[FT8_NUM_SYNC * FT8_LENGTH_SYNC];
                const WF_ELEM_T* tap_p[FT8_NUM_SYNC * FT8_LENGTH_SYNC];
                const WF_ELEM_T* tap_n[FT8_NUM_SYNC * FT8_LENGTH_SYNC];
                int num_average = 0;
                int nt = ftx_build_sync_taps(wf, candidate.time_sub, candidate.freq_sub, candidate.time_offset,
                    tap_c, tap_l, tap_r, tap_p, tap_n, &num_average);

                if (num_average <= 0)
                {
                    if (0 >= thresh)
                    {
                        candidate.score = 0;
                        for (int f = 0; f < num_f; ++f)
                        {
                            if (0 < thresh)
                            {
                                break;
                            }
                            candidate.freq_offset = (int16_t)f;
                            heap_size = ftx_heap_insert(heap, num_candidates, heap_size, candidate, min_score, &thresh);
                        }
                    }
                    continue;
                }

#ifndef WATERFALL_USE_PHASE
                // Exact signed reciprocal for num_average in [1, 84] and |acc| <= 255 * num_average
                const int32_t mul_rec = (2097152 + num_average - 1) / num_average;
                int f = 0;
                for (; f + 16 <= num_f; f += 16)
                {
                    int16_t acc[16] = { 0 };
                    for (int t = 0; t < nt; ++t)
                    {
                        const uint8_t* sc = tap_c[t] + f;
                        const uint8_t* sl = tap_l[t] + f;
                        const uint8_t* sr = tap_r[t] + f;
                        const uint8_t* sp = tap_p[t] + f;
                        const uint8_t* sn = tap_n[t] + f;
                        for (int l = 0; l < 16; ++l)
                        {
                            int16_t c = (int16_t)sc[l];
                            acc[l] = (int16_t)(acc[l] + (((c << 2) - (int16_t)sl[l] - (int16_t)sr[l]) - ((int16_t)sp[l] + (int16_t)sn[l])));
                        }
                    }

                    int16_t row_scores[16];
                    for (int l = 0; l < 16; ++l)
                    {
                        row_scores[l] = div_mul21_i32((int32_t)acc[l], mul_rec);
                    }

                    for (int l = 0; l < 16; ++l)
                    {
                        if (row_scores[l] >= thresh)
                        {
                            candidate.freq_offset = (int16_t)(f + l);
                            candidate.score = row_scores[l];
                            heap_size = ftx_heap_insert(heap, num_candidates, heap_size, candidate, min_score, &thresh);
                        }
                    }
                }
                for (; f < num_f; ++f)
                {
                    int32_t s = 0;
                    for (int t = 0; t < nt; ++t)
                    {
                        int32_t c = (int32_t)tap_c[t][f];
                        s += (c << 2) - (int32_t)tap_l[t][f] - (int32_t)tap_r[t][f] - (int32_t)tap_p[t][f] - (int32_t)tap_n[t][f];
                    }
                    int16_t score = div_mul21_i32(s, mul_rec);
                    if (score >= thresh)
                    {
                        candidate.freq_offset = (int16_t)f;
                        candidate.score = score;
                        heap_size = ftx_heap_insert(heap, num_candidates, heap_size, candidate, min_score, &thresh);
                    }
                }
#else
                for (int f = 0; f < num_f; ++f)
                {
                    int s = 0;
                    for (int t = 0; t < nt; ++t)
                    {
                        int c = WF_ELEM_MAG_INT(tap_c[t][f]);
                        s += (c << 2) - WF_ELEM_MAG_INT(tap_l[t][f]) - WF_ELEM_MAG_INT(tap_r[t][f])
                            - WF_ELEM_MAG_INT(tap_p[t][f]) - WF_ELEM_MAG_INT(tap_n[t][f]);
                    }
                    int16_t score = (int16_t)(s / num_average);
                    if (score >= thresh)
                    {
                        candidate.freq_offset = (int16_t)f;
                        candidate.score = score;
                        heap_size = ftx_heap_insert(heap, num_candidates, heap_size, candidate, min_score, &thresh);
                    }
                }
#endif
            }
        }
    }

    // Sort the candidates by sync strength - here we benefit from the heap structure
    int len_unsorted = heap_size;
    while (len_unsorted > 1)
    {
        // Take the top (index 0) element which is guaranteed to have the smallest score,
        // exchange it with the last element in the heap, and decrease the heap size.
        // Then restore the heap property in the new, smaller heap.
        // At the end the elements will be sorted in descending order.
        ftx_candidate_t tmp = heap[len_unsorted - 1];
        heap[len_unsorted - 1] = heap[0];
        heap[0] = tmp;
        len_unsorted--;
        heapify_down(heap, len_unsorted);
    }

    return heap_size;
}

static void ft4_extract_likelihood(const ftx_waterfall_t* wf, const ftx_candidate_t* cand, float* log174)
{
    const WF_ELEM_T* mag = get_cand_mag(wf, cand); // Pointer to 4 magnitude bins of the first symbol

    // Go over FSK tones and skip Costas sync symbols
    for (int k = 0; k < FT4_ND; ++k)
    {
        // Skip either 5, 9 or 13 sync symbols
        // TODO: replace magic numbers with constants
        int sym_idx = k + ((k < 29) ? 5 : ((k < 58) ? 9 : 13));
        int bit_idx = 2 * k;

        // Check for time boundaries
        int block = cand->time_offset + sym_idx;
        if ((block < 0) || (block >= wf->num_blocks))
        {
            log174[bit_idx + 0] = 0;
            log174[bit_idx + 1] = 0;
        }
        else
        {
            ft4_extract_symbol(mag + (sym_idx * wf->block_stride), log174 + bit_idx);
        }
    }
}

static void ft8_extract_likelihood(const ftx_waterfall_t* wf, const ftx_candidate_t* cand, float* log174)
{
    const WF_ELEM_T* mag = get_cand_mag(wf, cand); // Pointer to 8 magnitude bins of the first symbol

    // Go over FSK tones and skip Costas sync symbols
    for (int k = 0; k < FT8_ND; ++k)
    {
        // Skip either 7 or 14 sync symbols
        // TODO: replace magic numbers with constants
        int sym_idx = k + ((k < 29) ? 7 : 14);
        int bit_idx = 3 * k;

        // Check for time boundaries
        int block = cand->time_offset + sym_idx;
        if ((block < 0) || (block >= wf->num_blocks))
        {
            log174[bit_idx + 0] = 0;
            log174[bit_idx + 1] = 0;
            log174[bit_idx + 2] = 0;
        }
        else
        {
            ft8_extract_symbol(mag + (sym_idx * wf->block_stride), log174 + bit_idx);
        }
    }
}

static void ftx_normalize_logl(float* log174)
{
    // Compute the variance of log174
    float sum = 0;
    float sum2 = 0;
    for (int i = 0; i < FTX_LDPC_N; ++i)
    {
        sum += log174[i];
        sum2 += log174[i] * log174[i];
    }
    float inv_n = 1.0f / FTX_LDPC_N;
    float variance = (sum2 - (sum * sum * inv_n)) * inv_n;

    // Normalize log174 distribution and scale it with experimentally found coefficient
    float norm_factor = sqrtf(24.0f / variance);
    for (int i = 0; i < FTX_LDPC_N; ++i)
    {
        log174[i] *= norm_factor;
    }
}

bool ftx_decode_candidate(const ftx_waterfall_t* wf, const ftx_candidate_t* cand, int max_iterations, ftx_message_t* message, ftx_decode_status_t* status)
{
    float log174[FTX_LDPC_N]; // message bits encoded as likelihood
    if (wf->protocol == FTX_PROTOCOL_FT4)
    {
        ft4_extract_likelihood(wf, cand, log174);
    }
    else
    {
        ft8_extract_likelihood(wf, cand, log174);
    }

    ftx_normalize_logl(log174);

    uint8_t plain174[FTX_LDPC_N]; // message bits (0/1)
    bp_decode(log174, max_iterations, plain174, &status->ldpc_errors);
    // ldpc_decode(log174, max_iterations, plain174, &status->ldpc_errors);

    if (status->ldpc_errors > 0)
    {
        return false;
    }

    // Extract payload + CRC (first FTX_LDPC_K bits) packed into a byte array
    uint8_t a91[FTX_LDPC_K_BYTES];
    pack_bits(plain174, FTX_LDPC_K, a91);

    // Extract CRC and check it
    status->crc_extracted = ftx_extract_crc(a91);
    // [1]: 'The CRC is calculated on the source-encoded message, zero-extended from 77 to 82 bits.'
    a91[9] &= 0xF8;
    a91[10] &= 0x00;
    status->crc_calculated = ftx_compute_crc(a91, 96 - 14);

    if (status->crc_extracted != status->crc_calculated)
    {
        return false;
    }

    // Reuse CRC value as a hash for the message (TODO: 14 bits only, should perhaps use full 16 or 32 bits?)
    message->hash = status->crc_calculated;

    if (wf->protocol == FTX_PROTOCOL_FT4)
    {
        // '[..] for FT4 only, in order to avoid transmitting a long string of zeros when sending CQ messages,
        // the assembled 77-bit message is bitwise exclusive-OR’ed with [a] pseudorandom sequence before computing the CRC and FEC parity bits'
        for (int i = 0; i < 10; ++i)
        {
            message->payload[i] = a91[i] ^ kFT4_XOR_sequence[i];
        }
    }
    else
    {
        for (int i = 0; i < 10; ++i)
        {
            message->payload[i] = a91[i];
        }
    }

    // LOG(LOG_DEBUG, "Decoded message (CRC %04x), trying to unpack...\n", status->crc_extracted);
    return true;
}

static float max2(float a, float b)
{
    return (a >= b) ? a : b;
}

#ifdef WATERFALL_USE_PHASE
static float max4(float a, float b, float c, float d)
{
    return max2(max2(a, b), max2(c, d));
}
#endif

static void heapify_down(ftx_candidate_t heap[], int heap_size)
{
    // heapify from the root down
    int current = 0; // root node
    while (true)
    {
        int left = 2 * current + 1;
        int right = left + 1;

        // Find the smallest value of (parent, left child, right child)
        int smallest = current;
        if ((left < heap_size) && (heap[left].score < heap[smallest].score))
        {
            smallest = left;
        }
        if ((right < heap_size) && (heap[right].score < heap[smallest].score))
        {
            smallest = right;
        }

        if (smallest == current)
        {
            break;
        }

        // Exchange the current node with the smallest child and move down to it
        ftx_candidate_t tmp = heap[smallest];
        heap[smallest] = heap[current];
        heap[current] = tmp;
        current = smallest;
    }
}

static void heapify_up(ftx_candidate_t heap[], int heap_size)
{
    // heapify from the last node up
    int current = heap_size - 1;
    while (current > 0)
    {
        int parent = (current - 1) / 2;
        if (!(heap[current].score < heap[parent].score))
        {
            break;
        }

        // Exchange the current node with its parent and move up
        ftx_candidate_t tmp = heap[parent];
        heap[parent] = heap[current];
        heap[current] = tmp;
        current = parent;
    }
}

// Compute unnormalized log likelihood log(p(1) / p(0)) of 2 message bits (1 FSK symbol)
static void ft4_extract_symbol(const WF_ELEM_T* wf, float* logl)
{
    // Cleaned up code for the simple case of n_syms==1
#ifndef WATERFALL_USE_PHASE
    uint8_t s0 = wf[kFT4_Gray_map[0]];
    uint8_t s1 = wf[kFT4_Gray_map[1]];
    uint8_t s2 = wf[kFT4_Gray_map[2]];
    uint8_t s3 = wf[kFT4_Gray_map[3]];

    logl[0] = ((int)max2_u8(s2, s3) - (int)max2_u8(s0, s1)) * 0.5f;
    logl[1] = ((int)max2_u8(s1, s3) - (int)max2_u8(s0, s2)) * 0.5f;
#else
    float s2[4];

    for (int j = 0; j < 4; ++j)
    {
        s2[j] = WF_ELEM_MAG(wf[kFT4_Gray_map[j]]);
    }

    logl[0] = max2(s2[2], s2[3]) - max2(s2[0], s2[1]);
    logl[1] = max2(s2[1], s2[3]) - max2(s2[0], s2[2]);
#endif
}

// Compute unnormalized log likelihood log(p(1) / p(0)) of 3 message bits (1 FSK symbol)
static void ft8_extract_symbol(const WF_ELEM_T* wf, float* logl)
{
    // Cleaned up code for the simple case of n_syms==1
#if 1
#ifndef WATERFALL_USE_PHASE
    uint8_t s0 = wf[kFT8_Gray_map[0]];
    uint8_t s1 = wf[kFT8_Gray_map[1]];
    uint8_t s2 = wf[kFT8_Gray_map[2]];
    uint8_t s3 = wf[kFT8_Gray_map[3]];
    uint8_t s4 = wf[kFT8_Gray_map[4]];
    uint8_t s5 = wf[kFT8_Gray_map[5]];
    uint8_t s6 = wf[kFT8_Gray_map[6]];
    uint8_t s7 = wf[kFT8_Gray_map[7]];

    uint8_t m01 = max2_u8(s0, s1);
    uint8_t m23 = max2_u8(s2, s3);
    uint8_t m45 = max2_u8(s4, s5);
    uint8_t m67 = max2_u8(s6, s7);

    logl[0] = ((int)max2_u8(m45, m67) - (int)max2_u8(m01, m23)) * 0.5f;
    logl[1] = ((int)max2_u8(m23, m67) - (int)max2_u8(m01, m45)) * 0.5f;
    logl[2] = ((int)max2_u8(max2_u8(s1, s3), max2_u8(s5, s7)) - (int)max2_u8(max2_u8(s0, s2), max2_u8(s4, s6))) * 0.5f;
#else
    float s2[8];

    for (int j = 0; j < 8; ++j)
    {
        s2[j] = WF_ELEM_MAG(wf[kFT8_Gray_map[j]]);
    }

    float m01 = max2(s2[0], s2[1]);
    float m23 = max2(s2[2], s2[3]);
    float m45 = max2(s2[4], s2[5]);
    float m67 = max2(s2[6], s2[7]);

    logl[0] = max2(m45, m67) - max2(m01, m23);
    logl[1] = max2(m23, m67) - max2(m01, m45);
    logl[2] = max4(s2[1], s2[3], s2[5], s2[7]) - max4(s2[0], s2[2], s2[4], s2[6]);
#endif
#else
    float a[7] = {
        // (float)wf[7] - (float)wf[0], // 0: p(111) / p(000)
        (float)wf[5] - (float)wf[2], // 0: p(100) / p(011)
        (float)wf[3] - (float)wf[0], // 1: p(010) / p(000)
        (float)wf[6] - (float)wf[3], // 2: p(101) / p(010)
        (float)wf[6] - (float)wf[2], // 3: p(101) / p(011)
        (float)wf[7] - (float)wf[4], // 4: p(111) / p(110)
        (float)wf[4] - (float)wf[1], // 5: p(110) / p(001)
        (float)wf[5] - (float)wf[1]  // 6: p(100) / p(001)
    };
    float k = 1.0f;

    // logl[0] = k * (a[0] + a[2] + a[3] + a[5] + a[6]) / 5;
    // logl[1] = k * (a[0] / 4 + (a[1] - a[3]) * 5 / 24 + (a[5] - a[2]) / 6 + (a[4] - a[6]) / 24);
    // logl[2] = k * (a[0] / 4 + (a[1] - a[3]) / 24 + (a[2] - a[5]) / 6 + (a[4] - a[6]) * 5 / 24);
    logl[0] = k * (a[1] / 6 + a[2] / 3 + a[3] / 6 + a[4] / 6 + a[5] / 3 + a[6] / 6);
    logl[1] = k * (-a[0] / 4 + a[1] * 7 / 24 + (a[4] - a[3]) / 8 + a[5] / 3 + a[6] / 24);
    logl[2] = k * (-a[0] / 4 + (a[1] - a[6]) / 8 + a[2] / 3 + a[3] / 24 + a[4] * 7 / 24 - a[5] * 5 / 18);
#endif
    // for (int i = 0; i < 8; ++i)
    //     printf("%d ", WF_ELEM_MAG_INT(wf[i]));
    // for (int i = 0; i < 3; ++i)
    //     printf("%.1f ", logl[i]);
    // printf("\n");
}

// Compute unnormalized log likelihood log(p(1) / p(0)) of bits corresponding to several FSK symbols at once
static void ft8_decode_multi_symbols(const WF_ELEM_T* wf, int num_bins, int n_syms, int bit_idx, float* log174)
{
    const int n_bits = 3 * n_syms;
    const int n_tones = (1 << n_bits);

    float s2[n_tones];

    for (int j = 0; j < n_tones; ++j)
    {
        int j1 = j & 0x07;
        if (n_syms == 1)
        {
            s2[j] = WF_ELEM_MAG(wf[kFT8_Gray_map[j1]]);
            continue;
        }
        int j2 = (j >> 3) & 0x07;
        if (n_syms == 2)
        {
            s2[j] = WF_ELEM_MAG(wf[kFT8_Gray_map[j2]]);
            s2[j] += WF_ELEM_MAG(wf[kFT8_Gray_map[j1] + 4 * num_bins]);
            continue;
        }
        int j3 = (j >> 6) & 0x07;
        s2[j] = WF_ELEM_MAG(wf[kFT8_Gray_map[j3]]);
        s2[j] += WF_ELEM_MAG(wf[kFT8_Gray_map[j2] + 4 * num_bins]);
        s2[j] += WF_ELEM_MAG(wf[kFT8_Gray_map[j1] + 8 * num_bins]);
    }

    // Extract bit significance (and convert them to float)
    // 8 FSK tones = 3 bits
    for (int i = 0; i < n_bits; ++i)
    {
        if (bit_idx + i >= FTX_LDPC_N)
        {
            // Respect array size
            break;
        }

        uint16_t mask = (n_tones >> (i + 1));
        float max_zero = -1000, max_one = -1000;
        for (int n = 0; n < n_tones; ++n)
        {
            if (n & mask)
            {
                max_one = max2(max_one, s2[n]);
            }
            else
            {
                max_zero = max2(max_zero, s2[n]);
            }
        }

        log174[bit_idx + i] = max_one - max_zero;
    }
}

// Packs a string of bits each represented as a zero/non-zero byte in plain[],
// as a string of packed bits starting from the MSB of the first byte of packed[]
static void pack_bits(const uint8_t bit_array[], int num_bits, uint8_t packed[])
{
    int num_bytes = (num_bits + 7) / 8;
    for (int i = 0; i < num_bytes; ++i)
    {
        packed[i] = 0;
    }

    uint8_t mask = 0x80;
    int byte_idx = 0;
    for (int i = 0; i < num_bits; ++i)
    {
        if (bit_array[i])
        {
            packed[byte_idx] |= mask;
        }
        mask >>= 1;
        if (!mask)
        {
            mask = 0x80;
            ++byte_idx;
        }
    }
}