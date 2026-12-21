//
// LDPC decoder for FT8.
//
// given a 174-bit codeword as an array of log-likelihood of zero,
// return a 174-bit corrected codeword, or zero-length array.
// last 87 bits are the (systematic) plain-text.
// this is an implementation of the sum-product algorithm
// from Sarah Johnson's Iterative Error Correction book.
// codeword[i] = log ( P(x=0) / P(x=1) )
//

#include "ldpc.h"
#include "constants.h"

#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

static int ldpc_check(uint8_t codeword[]);
static inline float fast_tanh(float x);
static inline float fast_atanh(float x);

// Precomputed Tanner-graph index maps between SoA variable-node layout
// (3 planes x 176 padded bits = 528 entries, sentinel 528 = 1.0f) and
// 8-way grouped check-node layout (11 groups x 7 edges x 8 checks = 616 entries,
// sentinel 616 = 0.0f). Derived directly from kFTX_LDPC_Nm / kFTX_LDPC_Mn.
static const uint16_t kFTX_LDPC_toc_to_tov[616] = {
      3,   4,   5,   6,   7, 181, 180,   8,  30,  31,  23,  32,  24, 207,  33,  34,
     58,  59,  60,  61,  62,  63,  64,  65,  90,  92,  93,  94,  82,  96,  77,  98,
     91, 114, 121, 271, 268, 125,  97, 138,  95, 145, 150, 142, 447, 137, 106, 321,
    152, 528, 528, 528, 147, 528, 153, 528,   9,  10,  11,  12, 183,  13,  14,   0,
     35,  36,  37,  38,  39,  40,  41, 208,  66, 242,  67,  68,  69,  70, 234,  71,
     99,  86, 101, 102,  81,  87, 105, 281, 282, 100, 104, 148, 103, 277, 298, 458,
    301, 314, 154, 161, 113, 122, 158, 156, 528, 157, 528, 528, 144, 155, 528, 528,
     15,  16, 186,  44, 359,  17,  18,  19,  42, 212,  43,  54,  45, 211, 213,  46,
     72,  73,  74, 239, 246,  75,  76, 245, 107,  80, 109, 110, 111,  88, 279, 267,
    140, 108, 120, 129, 118, 112, 115, 313, 159, 130, 165, 160, 341, 289, 162, 164,
    528, 329, 528, 172, 528, 318, 528, 528,   1,  20,  21, 191,  22, 194, 195, 189,
     47, 220, 222, 214, 218, 210, 387, 206, 249, 253,  57, 237,  78, 410, 238, 254,
    288, 258, 117, 287, 119, 248, 269, 273, 127, 116, 126, 133, 306, 285, 135, 131,
    335, 296, 163, 333, 320, 124, 512, 339, 528, 326, 528, 528, 528, 336, 528, 528,
      2, 370, 182, 187, 188, 199, 200, 371, 219, 221,  48,  49,  50,  51,  52, 397,
     79, 256, 233, 236, 415, 251, 244, 240, 123, 292,  89, 293, 465, 128, 265, 255,
    302, 134, 275, 294, 469, 323, 276, 295, 168, 166, 280, 143, 332, 324, 305, 139,
    528, 528, 167, 528, 528, 528, 331, 169, 196, 386, 365, 179, 176,  25, 403, 358,
     53, 257,  29,  28, 355, 226,  83, 225, 252, 132, 434, 243, 227,  55, 461, 432,
    451, 141, 464, 471,  56, 266, 290, 274, 315, 346, 300, 309,  85, 297, 496, 307,
    170, 173, 345, 348, 311, 136, 519, 524, 528, 528, 528, 528, 151, 343, 528, 528,
    198, 201, 177, 202, 193, 357,  27, 184, 230, 216,  26, 215, 224, 384, 223, 229,
    418, 428, 392, 231, 406,  84, 421, 414, 270, 284, 412, 299, 475, 283, 260, 482,
    171, 316, 413, 476, 492, 291, 456, 146, 349, 499, 466, 477, 342, 507, 304, 330,
    528, 528, 308, 528, 528, 528, 509, 528, 197, 178, 382, 363, 356, 353, 190, 185,
    228, 364, 420, 394, 390, 405, 407, 395, 419, 399, 484, 241, 250, 261, 262, 433,
    460, 429, 149, 264, 453, 452, 459, 442, 472, 446, 506, 272, 487, 486, 470, 286,
    525, 474, 344, 310, 518, 515, 522, 319, 528, 528, 528, 334, 528, 528, 528, 500,
    374, 362, 204, 205, 361, 373, 203, 379, 209, 400, 385, 401, 404, 232, 383, 380,
    422, 263, 438, 235, 417, 436, 247, 435, 445, 443, 448, 437, 259, 444, 278, 439,
    478, 317, 322, 312, 463, 491, 483, 468, 328, 508, 337, 493, 303, 510, 517, 494,
    528, 528, 528, 513, 340, 528, 528, 325, 352, 192, 402, 372, 367, 354, 360, 366,
    377, 378, 408, 388, 398, 375, 391, 409, 396, 440, 449, 424, 427, 381, 441, 411,
    431, 454, 338, 489, 481, 423, 457, 425, 479, 467, 516, 327, 488, 455, 485, 462,
    498, 504, 347, 520, 505, 490, 502, 501, 528, 528, 528, 528, 528, 528, 528, 514,
    369, 376, 368, 528, 528, 528, 528, 528, 217, 389, 393, 528, 528, 528, 528, 528,
    430, 416, 426, 528, 528, 528, 528, 528, 495, 450, 480, 528, 528, 528, 528, 528,
    497, 473, 521, 528, 528, 528, 528, 528, 503, 511, 523, 528, 528, 528, 528, 528,
    528, 528, 528, 528, 528, 528, 528, 528
};

static const uint16_t kFTX_LDPC_edge_to_toc[528] = {
     63, 168, 224,   0,   1,   2,   3,   4,   7,  56,  57,  58,  59,  61,  62, 112,
    113, 117, 118, 119, 169, 170, 172,  10,  12, 285, 346, 342, 291, 290,   8,   9,
     11,  14,  15,  64,  65,  66,  67,  68,  69,  70, 120, 122, 115, 124, 127, 176,
    234, 235, 236, 237, 238, 288, 123, 301, 308, 186,  16,  17,  18,  19,  20,  21,
     22,  23,  72,  74,  75,  76,  77,  79, 128, 129, 130, 133, 134,  30, 188, 240,
    137,  84,  28, 294, 357, 316,  81,  85, 141, 250,  24,  32,  25,  26,  27,  40,
     29,  38,  31,  80,  89,  82,  83,  92,  90,  86,  46, 136, 145, 138, 139, 140,
    149, 100,  33, 150, 201, 194, 148, 196, 146,  34, 101, 248, 213,  37, 202, 200,
    253, 147, 153, 207, 297, 203, 257, 206, 325,  45,  39, 271, 144, 305,  43, 267,
    108,  41, 375,  52,  91, 418,  42, 332,  48,  54,  98, 109, 103, 105, 102, 152,
    155,  99, 158, 210, 159, 154, 265, 274, 264, 279, 320, 368, 163, 321, 616, 616,
    284, 338, 393, 283,   6,   5, 226,  60, 343, 399, 114, 227, 228, 175, 398, 171,
    505, 340, 173, 174, 280, 392, 336, 229, 230, 337, 339, 454, 450, 451, 183,  13,
     71, 456, 181, 125, 121, 126, 179, 347, 345, 568, 180, 232, 177, 233, 178, 350,
    348, 295, 293, 300, 400, 351, 344, 355, 461, 242,  78, 467, 243, 187, 190, 131,
    247, 411,  73, 299, 246, 135, 132, 470, 197, 184, 412, 245, 296, 185, 191, 255,
    241, 289, 193, 476, 366, 413, 414, 465, 419, 254, 309, 143,  36, 198, 360,  35,
    427, 199, 311, 258, 262,  93, 478, 142, 266,  87,  88, 365, 361, 205, 431, 195,
    192, 157, 310, 373, 249, 251, 259, 263, 209, 317,  94, 363, 314,  96, 256, 492,
    382, 270, 204, 319, 386, 315, 435, 324, 483, 151,  97, 312, 369, 481, 165, 439,
    212,  47, 482, 261, 269, 503, 217, 539, 488, 161, 383, 278, 268, 211, 443, 208,
    221, 490, 530, 215, 500, 156, 380, 333, 434, 322, 313, 546, 323, 376, 616, 616,
    504, 397, 509, 292, 396, 341, 287, 116, 510, 452, 449, 395, 401, 282, 511, 508,
    562, 560, 225, 231, 507, 453, 448, 517, 561, 512, 513, 455, 463, 525, 394, 462,
    349, 458, 281, 182, 515, 569, 404, 518, 354, 570, 403, 407, 520, 239, 516, 409,
    457, 459, 506, 286, 460, 405, 356, 406, 514, 519, 189, 527, 362, 370, 359, 244,
    577, 468, 352, 408, 402, 358, 464, 533, 523, 535, 578, 524, 353, 417, 576, 528,
    303, 415, 298, 471, 469, 475, 466, 479, 521, 526, 423, 473, 477, 472, 425,  44,
    474, 522, 585, 304, 421, 420, 529, 541, 374, 534,  95, 422, 416, 302, 543, 484,
    306, 252, 378, 537, 487, 260, 430, 307, 424, 593, 433, 364, 371, 379, 480, 536,
    586, 532, 367, 486, 410, 542, 429, 428, 540, 531, 549, 485, 372, 491, 495, 584,
    318, 592, 544, 377, 447, 551, 550, 600, 545, 548, 426, 381, 489, 390, 493, 601,
    214, 499, 559, 437, 538, 494, 436, 326, 547, 594, 438, 602, 327, 432, 616, 616
};

// codeword is 174 log-likelihoods.
// plain is a return value, 174 ints, to be 0 or 1.
// max_iters is how hard to try.
// ok == 87 means success.
void ldpc_decode(float codeword[], int max_iters, uint8_t plain[], int* ok)
{
    float m[FTX_LDPC_M][FTX_LDPC_N]; // ~60 kB
    float e[FTX_LDPC_M][FTX_LDPC_N]; // ~60 kB
    int min_errors = FTX_LDPC_M;

    for (int j = 0; j < FTX_LDPC_M; j++)
    {
        for (int i = 0; i < FTX_LDPC_N; i++)
        {
            m[j][i] = codeword[i];
            e[j][i] = 0.0f;
        }
    }

    for (int iter = 0; iter < max_iters; iter++)
    {
        for (int j = 0; j < FTX_LDPC_M; j++)
        {
            for (int ii1 = 0; ii1 < kFTX_LDPC_Num_rows[j]; ii1++)
            {
                int i1 = kFTX_LDPC_Nm[j][ii1] - 1;
                float a = 1.0f;
                for (int ii2 = 0; ii2 < kFTX_LDPC_Num_rows[j]; ii2++)
                {
                    int i2 = kFTX_LDPC_Nm[j][ii2] - 1;
                    if (i2 != i1)
                    {
                        a *= fast_tanh(-m[j][i2] / 2.0f);
                    }
                }
                e[j][i1] = -2.0f * fast_atanh(a);
            }
        }

        for (int i = 0; i < FTX_LDPC_N; i++)
        {
            float l = codeword[i];
            for (int j = 0; j < 3; j++)
                l += e[kFTX_LDPC_Mn[i][j] - 1][i];
            plain[i] = (l > 0) ? 1 : 0;
        }

        int errors = ldpc_check(plain);

        if (errors < min_errors)
        {
            // Update the current best result
            min_errors = errors;

            if (errors == 0)
            {
                break; // Found a perfect answer
            }
        }

        for (int i = 0; i < FTX_LDPC_N; i++)
        {
            for (int ji1 = 0; ji1 < 3; ji1++)
            {
                int j1 = kFTX_LDPC_Mn[i][ji1] - 1;
                float l = codeword[i];
                for (int ji2 = 0; ji2 < 3; ji2++)
                {
                    if (ji1 != ji2)
                    {
                        int j2 = kFTX_LDPC_Mn[i][ji2] - 1;
                        l += e[j2][i];
                    }
                }
                m[j1][i] = l;
            }
        }
    }

    *ok = min_errors;
}

//
// does a 174-bit codeword pass the FT8's LDPC parity checks?
// returns the number of parity errors.
// 0 means total success.
//
static int ldpc_check(uint8_t codeword[])
{
    int errors = 0;

    for (int m = 0; m < FTX_LDPC_M; ++m)
    {
        uint8_t x = 0;
        for (int i = 0; i < kFTX_LDPC_Num_rows[m]; ++i)
        {
            x ^= codeword[kFTX_LDPC_Nm[m][i] - 1];
        }
        if (x != 0)
        {
            ++errors;
        }
    }
    return errors;
}

static int ldpc_check_1based(const uint8_t plain_1based[FTX_LDPC_N + 1])
{
    int errors = 0;

    // kFTX_LDPC_Nm is 1-based and uses 0 in slot 6 for degree-6 rows;
    // plain_1based[0] == 0 acts as the XOR identity.
    for (int m = 0; m < FTX_LDPC_M; ++m)
    {
        uint8_t x = plain_1based[kFTX_LDPC_Nm[m][0]]
            ^ plain_1based[kFTX_LDPC_Nm[m][1]]
            ^ plain_1based[kFTX_LDPC_Nm[m][2]]
            ^ plain_1based[kFTX_LDPC_Nm[m][3]]
            ^ plain_1based[kFTX_LDPC_Nm[m][4]]
            ^ plain_1based[kFTX_LDPC_Nm[m][5]]
            ^ plain_1based[kFTX_LDPC_Nm[m][6]];
        errors += (x != 0);
    }
    return errors;
}

static void bp_step_c_plane(const float cw_pad[176], const float a[176], const float b[176], float out[176])
{
    float xs[176];

    // Separate the rational polynomial division from the saturation clamp so
    // compilers auto-vectorize the division loop under standard IEEE-754 rules.
    for (int i = 0; i < 176; ++i)
    {
        float x = ((cw_pad[i] + a[i]) + b[i]) * -0.5f;
        xs[i] = x;
        float x2 = x * x;
        float num = x * (945.0f + x2 * (105.0f + x2));
        float den = 945.0f + x2 * (420.0f + x2 * 15.0f);
        out[i] = num / den;
    }
    for (int i = 0; i < 176; ++i)
    {
        float x = xs[i];
        float r = out[i];
        float hi = (x > 4.97f) ? 1.0f : r;
        out[i] = (x < -4.97f) ? -1.0f : hi;
    }
}

static void bp_step_c(const float cw_pad[176], const float tov_soa[529], float tmp_c[617])
{
    const float* t0 = tov_soa;
    const float* t1 = tov_soa + 176;
    const float* t2 = tov_soa + 352;

    bp_step_c_plane(cw_pad, t1, t2, tmp_c);
    bp_step_c_plane(cw_pad, t0, t2, tmp_c + 176);
    bp_step_c_plane(cw_pad, t0, t1, tmp_c + 352);
    tmp_c[528] = 1.0f;
}

static void bp_step_d(const float toc_soa[617], float tmp_v[617])
{
    for (int cg = 0; cg < 11; ++cg)
    {
        const int base = cg * 56;
        const float* c0 = toc_soa + base;
        const float* c1 = toc_soa + base + 8;
        const float* c2 = toc_soa + base + 16;
        const float* c3 = toc_soa + base + 24;
        const float* c4 = toc_soa + base + 32;
        const float* c5 = toc_soa + base + 40;
        const float* c6 = toc_soa + base + 48;

        float tmn0[8], tmn1[8], tmn2[8], tmn3[8], tmn4[8], tmn5[8], tmn6[8];
        for (int l = 0; l < 8; ++l)
        {
            float x0 = c0[l];
            float x1 = c1[l];
            float x2 = c2[l];
            float x3 = c3[l];
            float x4 = c4[l];
            float x5 = c5[l];
            float x6 = c6[l];
            float p2 = x0 * x1;
            float p3 = p2 * x2;
            float p4 = p3 * x3;
            float p5 = p4 * x4;
            tmn6[l] = p5 * x5;
            tmn5[l] = p5 * x6;
            tmn4[l] = (p4 * x5) * x6;
            tmn3[l] = ((p3 * x4) * x5) * x6;
            tmn2[l] = (((p2 * x3) * x4) * x5) * x6;
            tmn1[l] = ((((x0 * x2) * x3) * x4) * x5) * x6;
            tmn0[l] = ((((x1 * x2) * x3) * x4) * x5) * x6;
        }

        float* dst = tmp_v + base;
        for (int l = 0; l < 8; ++l)
        {
            dst[l] = -2.0f * fast_atanh(tmn0[l]);
        }
        for (int l = 0; l < 8; ++l)
        {
            dst[8 + l] = -2.0f * fast_atanh(tmn1[l]);
        }
        for (int l = 0; l < 8; ++l)
        {
            dst[16 + l] = -2.0f * fast_atanh(tmn2[l]);
        }
        for (int l = 0; l < 8; ++l)
        {
            dst[24 + l] = -2.0f * fast_atanh(tmn3[l]);
        }
        for (int l = 0; l < 8; ++l)
        {
            dst[32 + l] = -2.0f * fast_atanh(tmn4[l]);
        }
        for (int l = 0; l < 8; ++l)
        {
            dst[40 + l] = -2.0f * fast_atanh(tmn5[l]);
        }
        for (int l = 0; l < 8; ++l)
        {
            dst[48 + l] = -2.0f * fast_atanh(tmn6[l]);
        }
    }
    tmp_v[616] = 0.0f;
}

void bp_decode(float codeword[], int max_iters, uint8_t plain[], int* ok)
{
    float cw_pad[176];
    float tov_soa[529];
    float toc_soa[617];
    float tmp[617];
    uint8_t plain_1based[FTX_LDPC_N + 1];

    memcpy(cw_pad, codeword, FTX_LDPC_N * sizeof(float));
    cw_pad[174] = 0.0f;
    cw_pad[175] = 0.0f;
    memset(tov_soa, 0, sizeof(tov_soa));
    toc_soa[616] = 1.0f;
    plain_1based[0] = 0;

    int min_errors = FTX_LDPC_M;

    for (int iter = 0; iter < max_iters; ++iter)
    {
        // Do a hard decision guess (tov=0 in iter 0)
        int plain_sum = 0;
        for (int n = 0; n < FTX_LDPC_N; ++n)
        {
            float v = ((cw_pad[n] + tov_soa[n]) + tov_soa[176 + n]) + tov_soa[352 + n];
            uint8_t bit = (v > 0.0f) ? 1u : 0u;
            plain[n] = bit;
            plain_1based[n + 1] = bit;
            plain_sum += bit;
        }

        if (plain_sum == 0)
        {
            // message converged to all-zeros, which is prohibited
            break;
        }

        // Check to see if we have a codeword (check before we do any iter)
        int errors = ldpc_check_1based(plain_1based);

        if (errors < min_errors)
        {
            // we have a better guess - update the result
            min_errors = errors;

            if (errors == 0)
            {
                break; // Found a perfect answer
            }
        }

        // Send messages from bits to check nodes
        bp_step_c(cw_pad, tov_soa, tmp);
        for (int i = 0; i < 616; ++i)
        {
            toc_soa[i] = tmp[kFTX_LDPC_toc_to_tov[i]];
        }

        // Send messages from check nodes to variable nodes
        bp_step_d(toc_soa, tmp);
        for (int i = 0; i < 528; ++i)
        {
            tov_soa[i] = tmp[kFTX_LDPC_edge_to_toc[i]];
        }
    }

    *ok = min_errors;
}

// Ideas for approximating tanh/atanh:
// * https://varietyofsound.wordpress.com/2011/02/14/efficient-tanh-computation-using-lamberts-continued-fraction/
// * http://functions.wolfram.com/ElementaryFunctions/ArcTanh/10/0001/
// * https://mathr.co.uk/blog/2017-09-06_approximating_hyperbolic_tangent.html
// * https://math.stackexchange.com/a/446411

static inline float fast_tanh(float x)
{
    float x2 = x * x;
    // float a = x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)));
    // float b = 135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f));
    // float a = x * (10395.0f + x2 * (1260.0f + x2 * 21.0f));
    // float b = 10395.0f + x2 * (4725.0f + x2 * (210.0f + x2));
    float a = x * (945.0f + x2 * (105.0f + x2));
    float b = 945.0f + x2 * (420.0f + x2 * 15.0f);
    float r = a / b;
    float hi = (x > 4.97f) ? 1.0f : r;
    return (x < -4.97f) ? -1.0f : hi;
}

static inline float fast_atanh(float x)
{
    float x2 = x * x;
    // float a = x * (-15015.0f + x2 * (19250.0f + x2 * (-5943.0f + x2 * 256.0f)));
    // float b = (-15015.0f + x2 * (24255.0f + x2 * (-11025.0f + x2 * 1225.0f)));
    // float a = x * (-1155.0f + x2 * (1190.0f + x2 * -231.0f));
    // float b = (-1155.0f + x2 * (1575.0f + x2 * (-525.0f + x2 * 25.0f)));
    float a = x * (945.0f + x2 * (-735.0f + x2 * 64.0f));
    float b = (945.0f + x2 * (-1050.0f + x2 * 225.0f));
    return a / b;
}
