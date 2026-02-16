cmake_minimum_required(VERSION 3.18.1)

project("ft8cn" C CXX)

# ft8_lib root is the parent directory
set(FT8_LIB_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)

# Collect all ft8_lib core sources
set(FT8_CORE_SOURCES
    ${FT8_LIB_ROOT}/ft8/constants.c
    ${FT8_LIB_ROOT}/ft8/crc.c
    ${FT8_LIB_ROOT}/ft8/decode.c
    ${FT8_LIB_ROOT}/ft8/encode.c
    ${FT8_LIB_ROOT}/ft8/ldpc.c
    ${FT8_LIB_ROOT}/ft8/message.c
    ${FT8_LIB_ROOT}/ft8/synth.c
    ${FT8_LIB_ROOT}/ft8/text.c
)

set(COMMON_SOURCES
    ${FT8_LIB_ROOT}/common/monitor.c
)

set(FFT_SOURCES
    ${FT8_LIB_ROOT}/fft/kiss_fft.c
    ${FT8_LIB_ROOT}/fft/kiss_fftr.c
)

# JNI wrapper sources
set(JNI_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/decoder_state.c
    ${CMAKE_CURRENT_SOURCE_DIR}/spectrum_data.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ft8_listener_jni.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/generate_ft8_jni.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ft8_package_jni.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/spectrum_jni.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/resample_jni.cpp
)

add_library(ft8cn SHARED
    ${FT8_CORE_SOURCES}
    ${COMMON_SOURCES}
    ${FFT_SOURCES}
    ${JNI_SOURCES}
)

# Include paths: ft8_lib root for "ft8/...", "common/...", "fft/...", "jni/..." headers
target_include_directories(ft8cn PRIVATE
    ${FT8_LIB_ROOT}
)

# Compile definitions
target_compile_definitions(ft8cn PRIVATE
    HAVE_STPCPY
)

# Link the Android log library and math library
find_library(log-lib log)
target_link_libraries(ft8cn
    ${log-lib}
    m
)

# Compiler flags
target_compile_options(ft8cn PRIVATE
    -O2
    -Wall
)
