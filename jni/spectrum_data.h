#ifndef _INCLUDE_SPECTRUM_DATA_H_
#define _INCLUDE_SPECTRUM_DATA_H_

#ifdef __cplusplus
extern "C"
{
#endif

/// Compute FFT of audio data with denoising (temporal normalization to 0-255 range).
/// @param[in] voiceData  Float audio samples
/// @param[in] dataSize   Number of samples
/// @param[out] fftData   Output magnitude array (dataSize/2 elements)
void do_fftr(float* voiceData, int dataSize, int* fftData);

/// Compute FFT of audio data with raw dB scaling (no denoising).
/// @param[in] voiceData  Float audio samples
/// @param[in] dataSize   Number of samples
/// @param[out] fftData   Output magnitude array (dataSize/2 elements)
void do_fftr_raw(float* voiceData, int dataSize, int* fftData);

#ifdef __cplusplus
}
#endif

#endif // _INCLUDE_SPECTRUM_DATA_H_
