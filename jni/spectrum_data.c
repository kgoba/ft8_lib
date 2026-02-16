#include "spectrum_data.h"

#include <stdlib.h>
#include <math.h>

#include "ft8/constants.h"
#include "fft/kiss_fftr.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static float spectrum_hann_i(int i, int N)
{
    float x = sinf((float)M_PI * i / N);
    return x * x;
}

void do_fftr(float* voiceData, int dataSize, int* fftData)
{
    int fftSize = (int)(FT8_SYMBOL_PERIOD * 12000); // =1920

    float* window = (float*)malloc(fftSize * sizeof(float));
    if (window == NULL)
        return;
    for (int i = 0; i < fftSize; ++i)
    {
        window[i] = spectrum_hann_i(i, fftSize);
    }

    size_t fft_work_size = 0;
    kiss_fftr_alloc(fftSize, 0, 0, &fft_work_size);
    void* fft_work = malloc(fft_work_size);
    if (fft_work == NULL)
    {
        free(window);
        return;
    }
    kiss_fftr_cfg fft_cfg = kiss_fftr_alloc(fftSize, 0, fft_work, &fft_work_size);

    int numBlocks = dataSize / fftSize;
    int fftBins = fftSize / 2; // bins per block (excluding DC)
    int totalBins = numBlocks * fftBins;
    if (totalBins <= 0)
    {
        free(fft_work);
        free(window);
        return;
    }
    float* mags = (float*)calloc(totalBins, sizeof(float));
    if (mags == NULL)
    {
        free(fft_work);
        free(window);
        return;
    }

    int fftOffset = 0;
    int offset = 0;
    float maxMag = 0;
    float minMag = 65535.0f;

    for (int pos = 0; pos < numBlocks; pos++)
    {
        kiss_fft_scalar timedata[fftSize];
        kiss_fft_cpx freqdata[fftSize / 2 + 1];
        for (int i = 0; i < fftSize; i++)
        {
            timedata[i] = window[i] * voiceData[offset];
            offset++;
        }
        kiss_fftr(fft_cfg, timedata, freqdata);

        for (int i = 1; i < fftSize / 2 + 1; i++)
        {
            float mag2 = sqrtf(freqdata[i].i * freqdata[i].i + freqdata[i].r * freqdata[i].r);
            mags[fftOffset] = mag2;
            if (maxMag < mag2)
                maxMag = mag2;
            if (minMag > mag2)
                minMag = mag2;
            fftOffset++;
        }
    }

    float normal = (maxMag - minMag) / 256;
    if (normal < 1e-12f)
        normal = 1e-12f;
    for (int i = 0; i < fftOffset; ++i)
    {
        fftData[i] = (int)roundf((mags[i] - minMag) / normal);
    }

    free(mags);
    free(fft_work);
    free(window);
}

void do_fftr_raw(float* voiceData, int dataSize, int* fftData)
{
    int fftSize = (int)(FT8_SYMBOL_PERIOD * 12000); // =1920

    float* window = (float*)malloc(fftSize * sizeof(float));
    if (window == NULL)
        return;
    for (int i = 0; i < fftSize; ++i)
    {
        window[i] = spectrum_hann_i(i, fftSize);
    }

    size_t fft_work_size = 0;
    kiss_fftr_alloc(fftSize, 0, 0, &fft_work_size);
    void* fft_work = malloc(fft_work_size);
    if (fft_work == NULL)
    {
        free(window);
        return;
    }
    kiss_fftr_cfg fft_cfg = kiss_fftr_alloc(fftSize, 0, fft_work, &fft_work_size);

    int fftOffset = 0;
    int offset = 0;

    for (int pos = 0; pos < dataSize / fftSize; pos++)
    {
        kiss_fft_scalar timedata[fftSize];
        kiss_fft_cpx freqdata[fftSize / 2 + 1];
        for (int i = 0; i < fftSize; i++)
        {
            timedata[i] = window[i] * voiceData[offset];
            offset++;
        }
        kiss_fftr(fft_cfg, timedata, freqdata);

        for (int i = 1; i < fftSize / 2 + 1; i++)
        {
            float mag2 = (freqdata[i].i * freqdata[i].i + freqdata[i].r * freqdata[i].r);
            mag2 = 10.0f * log10f(1E-12f + mag2);
            int scaled = (int)((mag2 + 20) * 4);
            fftData[fftOffset] = (scaled < 0) ? 0 : ((scaled > 255) ? 255 : scaled);
            fftOffset++;
        }
    }

    free(fft_work);
    free(window);
}
