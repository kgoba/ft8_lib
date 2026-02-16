#ifndef _INCLUDE_DECODER_STATE_H_
#define _INCLUDE_DECODER_STATE_H_

#include <stdbool.h>
#include <stdint.h>

#include "common/monitor.h"
#include "ft8/decode.h"
#include "ft8/message.h"

#ifdef __cplusplus
extern "C"
{
#endif

#define DECODER_MAX_CANDIDATES  120
#define DECODER_MAX_DECODED     100
#define DECODER_HASH_TABLE_SIZE 512

/// Entry in the C-side callsign hash table
typedef struct
{
    char callsign[12]; ///< Callsign string (up to 11 chars + null)
    uint32_t n22;      ///< 22-bit hash value (12-bit and 10-bit derived from this)
    bool occupied;     ///< Whether this slot is in use
} callsign_hash_entry_t;

/// Decoder state, wrapping ft8_lib's monitor + decode pipeline
typedef struct
{
    monitor_t monitor;
    monitor_config_t monitor_config;

    ftx_candidate_t candidates[DECODER_MAX_CANDIDATES];
    int num_candidates;

    ftx_message_t decoded[DECODER_MAX_DECODED];
    int num_decoded;

    ftx_message_t last_message; ///< Last successfully decoded message (for DecoderGetA91)

    callsign_hash_entry_t callsign_hashtable[DECODER_HASH_TABLE_SIZE];
    ftx_callsign_hash_interface_t hash_if; ///< Callbacks into callsign_hashtable

    int max_ldpc_iterations; ///< 12 for fast, 25 for deep
    long utc_time;
} decoder_t;

/// Initialize a decoder instance
/// @param[in] utc_time UTC time in milliseconds
/// @param[in] sample_rate Audio sample rate in Hz
/// @param[in] num_samples Total number of samples in the slot
/// @param[in] is_ft8 true for FT8, false for FT4
/// @return Allocated and initialized decoder, or NULL on failure
decoder_t* decoder_init(long utc_time, int sample_rate, int num_samples, bool is_ft8);

/// Free a decoder instance
void decoder_free(decoder_t* dec);

/// Reset the decoder for a new time slot
void decoder_reset(decoder_t* dec, long utc_time, int num_samples);

/// Set the thread-local current decoder pointer (must be called before decode operations)
void decoder_set_current(decoder_t* dec);

/// Check if a message has already been decoded (dedup)
/// @return true if the message is a duplicate
bool decoder_is_duplicate(decoder_t* dec, const ftx_message_t* msg);

/// Add a decoded message to the dedup list
/// @return true if added, false if the decoded list is full
bool decoder_add_decoded(decoder_t* dec, const ftx_message_t* msg);

#ifdef __cplusplus
}
#endif

#endif // _INCLUDE_DECODER_STATE_H_
