# FT8CN JNI Wrapper — Progress Tracker

## Goal

Replace FT8CN's pre-built `libft8cn.so` with a JNI wrapper built from this ft8_lib, integrated as a git submodule inside FT8CN.

---

## JNI Signature Extraction — DONE

**39 native methods** across 7 Java classes. Full signatures below.

### Class: `com.bg7yoz.ft8cn.ft8listener.FT8SignalListener` (9 methods)

```java
public native long    InitDecoder(long utcTime, int sampleRat, int num_samples, boolean isFt8);
public native void    DecoderMonitorPress(int[] buffer, long decoder);
public native void    DecoderMonitorPressFloat(float[] buffer, long decoder);
public native int     DecoderFt8FindSync(long decoder);
public native boolean DecoderFt8Analysis(int idx, long decoder, Ft8Message ft8Message);
public native void    DeleteDecoder(long decoder);
public native void    DecoderFt8Reset(long decoder, long utcTime, int num_samples);
public native byte[]  DecoderGetA91(long decoder);
public native void    setDecodeMode(long decoder, boolean isDeep);
```

`DecoderFt8Analysis` populates an `Ft8Message` object via JNI field access. The `long decoder` parameter is a native pointer cast to jlong.

### Class: `com.bg7yoz.ft8cn.ft8transmit.GenerateFT8` (4 methods)

```java
private static native int  packFreeTextTo77(String msg, byte[] c77);
private static native int  pack77(String msg, byte[] c77);
private static native void ft8_encode(byte[] payload, byte[] tones);
private static native void synth_gfsk(byte[] symbols, int n_sym, float f0,
                                       float symbol_bt, float symbol_period,
                                       int signal_rate, float[] signal, int offset);
```

### Class: `com.bg7yoz.ft8cn.ft8signal.FT8Package` (3 methods)

```java
public static native int getHash10(String callsign);
public static native int getHash12(String callsign);
public static native int getHash22(String callsign);
```

### Class: `com.bg7yoz.ft8cn.ui.SpectrumView` (4 methods)

```java
public native void getFFTData(int[] data, int fftData[]);
public native void getFFTDataFloat(float[] data, int fftData[]);
public native void getFFTDataRaw(int[] data, int fftData[]);
public native void getFFTDataRawFloat(float[] data, int fftData[]);
```

### Class: `com.bg7yoz.ft8cn.ui.SpectrumFragment` (4 methods)

```java
public native void getFFTData(int[] data, int fftData[]);
public native void getFFTDataFloat(float[] data, int fftData[]);
public native void getFFTDataRaw(int[] data, int fftData[]);
public native void getFFTDataRawFloat(float[] data, int fftData[]);
```

Note: Same 4 signatures in both classes = 8 JNI C functions (different mangled names) but identical implementation. Can share a common helper.

### Class: `com.bg7yoz.ft8cn.wave.FT8Resample` (6 methods)

```java
public static native short[] get16Resample16(short[] inputData, int inputRate, int outputRate, int channels);
public static native float[] get32Resample16(short[] inputData, int inputRate, int outputRate, int channels);
public static native short[] get16Resample32(float[] inputData, int inputRate, int outputRate, int channels);
public static native float[] get32Resample32(float[] inputData, int inputRate, int outputRate, int channels);
public static native byte[]  get8Resample16(short[] inputData, int inputRate, int outputRate, int channels);
public static native byte[]  get8Resample32(float[] inputData, int inputRate, int outputRate, int channels);
```

### Class: `com.bg7yoz.ft8cn.ft8listener.ReBuildSignal` (1 method)

```java
private static native void doSubtractSignal(long decoder, byte[] payload,
                                             int sample_rate, float frequency, float time_sec);
```

### Ft8Message Fields Set by Native Code

`DecoderFt8Analysis` populates these fields on `com.bg7yoz.ft8cn.ft8signal.Ft8Message`:

| Type | Field | Purpose |
|---|---|---|
| `int` | `i3` | Message type (i3) |
| `int` | `n3` | Message subtype (n3) |
| `int` | `snr` | Signal-to-noise ratio |
| `int` | `score` | Sync score |
| `int` | `report` | Signal report |
| `int` | `r_flag` | R flag |
| `int` | `rtty_tu` | RTTY TU flag |
| `int` | `eu_serial` | EU VHF serial |
| `int` | `messageHash` | Hash for dedup |
| `long` | `utcTime` | UTC timestamp |
| `long` | `callFromHash10` | 10-bit hash of source call |
| `long` | `callFromHash12` | 12-bit hash of source call |
| `long` | `callFromHash22` | 22-bit hash of source call |
| `long` | `callToHash10` | 10-bit hash of dest call |
| `long` | `callToHash12` | 12-bit hash of dest call |
| `long` | `callToHash22` | 22-bit hash of dest call |
| `boolean` | `isValid` | Decode success |
| `float` | `time_sec` | Time offset (seconds) |
| `float` | `freq_hz` | Frequency (Hz) |
| `String` | `callsignFrom` | Source callsign |
| `String` | `callsignTo` | Destination callsign |
| `String` | `modifier` | Suffix (/R, /P) |
| `String` | `extraInfo` | Extra info field |
| `String` | `maidenGrid` | Grid locator |
| `String` | `rtty_state` | RTTY state |
| `String` | `arrl_rac` | ARRL/RAC section |
| `String` | `arrl_class` | ARRL field day class |
| `String` | `dx_call_to2` | DXpedition 2nd call |

---

## Phase 1: Project Setup

- [ ] Add ft8_lib as git submodule in FT8CN at `app/src/main/cpp/ft8_lib/`
- [ ] Create `app/src/main/cpp/CMakeLists.txt` for NDK build
- [ ] Update `app/build.gradle` to use CMake instead of pre-built libs
- [ ] Verify the NDK toolchain builds ft8_lib's C sources for all 4 ABIs (arm64-v8a, armeabi-v7a, x86, x86_64)
- [ ] Remove pre-built `.so` files from `app/libs/`

## Phase 2: JNI Wrapper — Decoding Pipeline (9 methods)

FT8CN Java class: `FT8SignalListener.java`

| JNI Function | ft8_lib Mapping | Status |
|---|---|---|
| `InitDecoder(utcTime, sampleRat, num_samples, isFt8)` → `jlong` | `monitor_init()`, alloc decoder state, return as jlong | [ ] |
| `DecoderMonitorPress(int[], decoder)` | convert int[] → float[], `monitor_process()` | [ ] |
| `DecoderMonitorPressFloat(float[], decoder)` | `monitor_process()` | [ ] |
| `DecoderFt8FindSync(decoder)` → `jint` | `ftx_find_candidates()` | [ ] |
| `DecoderFt8Analysis(idx, decoder, Ft8Message)` → `jboolean` | `ftx_decode_candidate()` + `ftx_message_decode()` + populate Ft8Message fields | [ ] |
| `DecoderGetA91(decoder)` → `jbyteArray` | read `ftx_message_t.payload` | [ ] |
| `DecoderFt8Reset(decoder, utcTime, num_samples)` | `monitor_reset()` | [ ] |
| `DeleteDecoder(decoder)` | `monitor_free()` + free state | [ ] |
| `setDecodeMode(decoder, isDeep)` | toggle `max_iterations` (deep=40, fast=20?) | [ ] |

## Phase 3: JNI Wrapper — Encoding Pipeline (4 methods)

FT8CN Java class: `GenerateFT8.java`

| JNI Function | ft8_lib Mapping | Status |
|---|---|---|
| `pack77(msg, c77)` → `jint` | `ftx_message_encode()` | [ ] |
| `packFreeTextTo77(msg, c77)` → `jint` | `ftx_message_encode_free()` | [ ] |
| `ft8_encode(payload, tones)` | `ft8_encode()` (direct) | [ ] |
| `synth_gfsk(symbols, n_sym, f0, symbol_bt, symbol_period, signal_rate, signal, offset)` | **not in ft8_lib** — implement GFSK synthesis | [ ] |

## Phase 4: JNI Wrapper — Hash Functions (3 methods)

FT8CN Java class: `FT8Package.java`

| JNI Function | ft8_lib Mapping | Status |
|---|---|---|
| `getHash10(callsign)` → `jint` | internal hash function in message.c | [ ] |
| `getHash12(callsign)` → `jint` | internal hash function in message.c | [ ] |
| `getHash22(callsign)` → `jint` | internal hash function in message.c | [ ] |

Note: ft8_lib computes hashes internally but may not expose them as public API. May need to expose or call internal functions.

## Phase 5: JNI Wrapper — Spectrum Display (8 methods, 1 shared impl)

FT8CN Java classes: `SpectrumView.java`, `SpectrumFragment.java`

| JNI Function | ft8_lib Mapping | Status |
|---|---|---|
| `getFFTData(int[], int[])` | `kiss_fftr()` + magnitude, int input | [ ] |
| `getFFTDataFloat(float[], int[])` | `kiss_fftr()` + magnitude + denoise, float input | [ ] |
| `getFFTDataRaw(int[], int[])` | `kiss_fftr()` + magnitude (no filter), int input | [ ] |
| `getFFTDataRawFloat(float[], int[])` | `kiss_fftr()` + magnitude (no filter), float input | [ ] |

8 JNI C functions total (4 per class) but all share common FFT helpers.

## Phase 6: JNI Wrapper — Audio Resampling (6 methods)

FT8CN Java class: `FT8Resample.java`

Not in ft8_lib — needs custom implementation.

| JNI Function | Status |
|---|---|
| `get16Resample16(short[], inputRate, outputRate, channels)` → `jshortArray` | [ ] |
| `get32Resample16(short[], inputRate, outputRate, channels)` → `jfloatArray` | [ ] |
| `get16Resample32(float[], inputRate, outputRate, channels)` → `jshortArray` | [ ] |
| `get32Resample32(float[], inputRate, outputRate, channels)` → `jfloatArray` | [ ] |
| `get8Resample16(short[], inputRate, outputRate, channels)` → `jbyteArray` | [ ] |
| `get8Resample32(float[], inputRate, outputRate, channels)` → `jbyteArray` | [ ] |

## Phase 7: JNI Wrapper — Signal Subtraction (1 method)

FT8CN Java class: `ReBuildSignal.java`

| JNI Function | ft8_lib Mapping | Status |
|---|---|---|
| `doSubtractSignal(decoder, payload, sample_rate, frequency, time_sec)` | **not in ft8_lib** — needs implementation | [ ] |

## Phase 8: Callsign Hash Callback Bridge

ft8_lib uses `ftx_callsign_hash_interface_t` with C function pointers (`lookup_hash`, `save_hash`). FT8CN manages hashes in Java. Need JNI upcalls (C → Java) to bridge this.

- [ ] Design callback mechanism (JNI `CallObjectMethod` or cached hash table in C)
- [ ] Implement `lookup_hash` JNI upcall
- [ ] Implement `save_hash` JNI upcall
- [ ] Test hash round-trip across JNI boundary

---

## Phase 9: Testing

### Tier 1 — Native C tests (no device needed)

- [x] Existing `make run_tests` passes (5,875 tests) — baseline
- [ ] Add tests for synth_gfsk
- [ ] Add tests for resampling
- [ ] Add tests for signal subtraction

### Tier 2 — JNI integration tests (Android instrumented)

- [ ] Capture reference input/output pairs from current `libft8cn.so`
- [ ] Encode test: known message text → expected payload bytes
- [ ] Decode test: known `.wav` audio → expected decoded messages
- [ ] FFT test: known audio buffer → expected magnitude output
- [ ] Resample test: known sample rate conversion → expected output
- [ ] Hash function test: known callsigns → expected hash values

### Tier 3 — App-level smoke test

- [ ] FT8CN builds with new `libft8cn.so` from source
- [ ] Spectrum display renders correctly
- [ ] Decode real FT8 signals from test `.wav` files
- [ ] Encode and verify round-trip (encode → decode → same message)

---

## Open Questions — RESOLVED

### Q1: synth_gfsk — RESOLVED (exists in ft8_lib)

`gfsk_pulse()` and `synth_gfsk()` are fully implemented in `demo/gen_ft8.c` (lines 28-102). Need to move into the library proper or link directly. Old FT8CN tree confirms identical algorithm in `ft8Encoder.c`.

### Q2: Signal subtraction — RESOLVED (deferrable, reference code available)

Signal subtraction is **optional**. FT8CN wraps all calls in try-catch — if it fails, app degrades to single-pass decode gracefully. Used for:
- Batch processing (>120 candidates on busy bands)
- Deep decode (weak signal recovery)

Neither is required for basic operation. The old FT8CN tree (`ft8Listener.cpp`) has the **complete implementation** for reference when we're ready.

### Q3: Denoise filter — RESOLVED (temporal averaging)

User toggle ("DeNoise" / "Original"). Old FT8CN tree confirms two code paths:
- `do_fftr()` — FFT with temporal averaging (denoised)
- `do_fftr_raw()` — straight FFT magnitude (raw)

Implementation in `spectrum_data.c`. Simple moving average over recent FFT frames.

### Q4: Hash exposure — RESOLVED (need new public API)

Hash algorithm in `save_callsign()` (static, message.c line 660-681):
```c
n22 = ((47055833459ull * n58) >> (64 - 22)) & 0x3FFFFFul;
n12 = n22 >> 10;
n10 = n22 >> 12;
```
**Not publicly exposed.** Need to add 3 public functions to `message.h/.c`:
- `uint32_t ftx_callsign_hash22(const char* callsign);`
- `uint16_t ftx_callsign_hash12(const char* callsign);`
- `uint16_t ftx_callsign_hash10(const char* callsign);`

Old FT8CN tree confirms same algorithm in `ft8/hash22.c` with `hashcall_10/12/22()`.

### Q5: Ft8Message field mapping — RESOLVED (reference impl available)

Old FT8CN tree's `ft8Listener.cpp` → `DecoderFt8Analysis` shows the **exact JNI field-setting logic**. Mapping summary:

| ft8_lib output | Ft8Message field | How to extract |
|---|---|---|
| `ftx_message_get_i3/n3()` | `i3`, `n3` | Direct |
| `ftx_decode_status_t.freq` | `freq_hz` | Direct |
| `ftx_decode_status_t.time` | `time_sec` | Direct |
| `ftx_candidate_t.score` | `score` | Direct |
| `call_to` from decode | `callsignTo` | `NewStringUTF` |
| `call_de` from decode | `callsignFrom` | `NewStringUTF` |
| `extra` from decode | `extraInfo` | `NewStringUTF` |
| `field_types[2] == GRID` | `maidenGrid` | Parse from extra |
| `field_types[2] == RST` | `report` | Parse sign+number from extra |
| Compute from callsigns | `callFrom/ToHash10/12/22` | Call hash functions |
| SNR estimation | `snr` | From candidate analysis |
| CRC + LDPC check | `isValid` | `true` if decode succeeds |

Type-specific fields (by i3.n3):
- i3=1,2: Standard — callsigns, grid/report, modifier (/R, /P)
- i3=4: Nonstandard — one hashed call + one plaintext
- i3=0,n3=0: Free text
- i3=0,n3=3,4: Field Day → `arrl_class`, `arrl_rac`
- i3=3: RTTY → `rtty_state`, `rtty_tu`
- i3=5: EU VHF → `eu_serial`

### Q6: max_iterations for decode modes — RESOLVED

- ft8_lib demo uses `kLDPC_iterations = 25`
- Both `bp_decode()` and `ldpc_decode()` **early-exit on convergence**
- **Fast mode (isDeep=false):** `12` iterations
- **Deep mode (isDeep=true):** `25` iterations

---

## Reference: Old FT8CN JNI Source

**Location:** https://github.com/N0BOY/FT8CN/tree/cb1d1284c/ft8CN/app/src/main/cpp

Complete JNI source with all 39 native methods implemented. Uses an **older FT8 library** (separate pack.c/unpack.c) rather than current ft8_lib, so can't be used as-is but is an invaluable reference for:

| File | Contains |
|---|---|
| `ft8Listener.cpp` | Decoder JNI: InitDecoder, DecoderFt8Analysis (field population), doSubtractSignal |
| `ft8Spectrum.cpp` | FFT JNI: getFFTData/Raw/Float variants |
| `generate_ft8.cpp` | Encoder JNI: pack77, ft8_encode, synth_gfsk |
| `ft8Decoder.c/h` | Core decode logic, candidate processing |
| `ft8Encoder.c/h` | GFSK synthesis, encoding pipeline |
| `spectrum_data.c/h` | FFT helpers: do_fftr (denoised), do_fftr_raw |
| `monitor_opr.c/h` | Waterfall/monitor operations |
| `ft8/hash22.c/h` | hashcall_10/12/22() implementations |
| `CMakeLists.txt` | NDK build config (20 source files, links log library) |

---

## Notes

- FT8CN sample rate: 12,000 Hz
- FT8 slot time: 15 seconds, FT4 slot time: 7.5 seconds
- Spectrum display: 160ms audio chunks (~1920 samples), ~6 updates/sec
- ft8_lib waterfall stores magnitudes as uint8_t [0-255] = -120 to 0 dB in 0.5 dB steps
- FT8CN loads native library as `System.loadLibrary("ft8cn")`
- `long decoder` in Java = native pointer to decoder state struct, cast via `(jlong)(intptr_t)`
- 39 total native methods, 7 Java classes
- SpectrumView and SpectrumFragment declare identical FFT methods — 8 JNI entry points, 1 shared implementation
