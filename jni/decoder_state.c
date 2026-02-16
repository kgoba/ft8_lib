#include "decoder_state.h"

#include <stdlib.h>
#include <string.h>

/// Thread-local pointer to the current decoder instance.
/// Used by hash callbacks to access the correct decoder's hash table.
/// THREADING CONTRACT: decoder_set_current() must be called before any decode
/// operation, and only one decode operation may be in progress per OS thread.
/// Do not call DecoderFt8Analysis concurrently on the same thread with
/// different decoder instances.
static __thread decoder_t* tls_current_decoder = NULL;

void decoder_set_current(decoder_t* dec)
{
    tls_current_decoder = dec;
}

/// Hash table save callback: stores a callsign and its 22-bit hash
static void hash_save_cb(const char* callsign, uint32_t n22)
{
    decoder_t* dec = tls_current_decoder;
    if (dec == NULL)
        return;

    // Linear probing hash table
    uint32_t idx = n22 % DECODER_HASH_TABLE_SIZE;
    for (int i = 0; i < DECODER_HASH_TABLE_SIZE; ++i)
    {
        uint32_t slot = (idx + i) % DECODER_HASH_TABLE_SIZE;
        callsign_hash_entry_t* entry = &dec->callsign_hashtable[slot];

        if (!entry->occupied)
        {
            // Empty slot — insert here
            strncpy(entry->callsign, callsign, 11);
            entry->callsign[11] = '\0';
            entry->n22 = n22;
            entry->occupied = true;
            return;
        }

        if (entry->n22 == n22)
        {
            // Same hash — update callsign (may be the same or a collision)
            strncpy(entry->callsign, callsign, 11);
            entry->callsign[11] = '\0';
            return;
        }
    }
    // Table full — silently drop (should not happen with 256 slots for ~100 decodes)
}

/// Hash table lookup callback: finds a callsign by its hash
static bool hash_lookup_cb(ftx_callsign_hash_type_t hash_type, uint32_t hash, char* callsign)
{
    decoder_t* dec = tls_current_decoder;
    if (dec == NULL)
        return false;

    for (int i = 0; i < DECODER_HASH_TABLE_SIZE; ++i)
    {
        callsign_hash_entry_t* entry = &dec->callsign_hashtable[i];
        if (!entry->occupied)
            continue;

        uint32_t stored_hash;
        switch (hash_type)
        {
        case FTX_CALLSIGN_HASH_22_BITS:
            stored_hash = entry->n22;
            break;
        case FTX_CALLSIGN_HASH_12_BITS:
            stored_hash = entry->n22 >> 10;
            break;
        case FTX_CALLSIGN_HASH_10_BITS:
            stored_hash = entry->n22 >> 12;
            break;
        default:
            return false;
        }

        if (stored_hash == hash)
        {
            strncpy(callsign, entry->callsign, 11);
            callsign[11] = '\0';
            return true;
        }
    }

    return false;
}

decoder_t* decoder_init(long utc_time, int sample_rate, int num_samples, bool is_ft8)
{
    decoder_t* dec = (decoder_t*)calloc(1, sizeof(decoder_t));
    if (dec == NULL)
        return NULL;

    dec->utc_time = utc_time;
    dec->max_ldpc_iterations = 12; // Fast mode default
    dec->num_candidates = 0;
    dec->num_decoded = 0;

    // Set up hash interface
    dec->hash_if.save_hash = hash_save_cb;
    dec->hash_if.lookup_hash = hash_lookup_cb;

    // Clear hash table
    memset(dec->callsign_hashtable, 0, sizeof(dec->callsign_hashtable));

    // Configure monitor
    dec->monitor_config.f_min = 100.0f;
    dec->monitor_config.f_max = 3000.0f;
    dec->monitor_config.sample_rate = sample_rate;
    dec->monitor_config.time_osr = 2;
    dec->monitor_config.freq_osr = 2;
    dec->monitor_config.protocol = is_ft8 ? FTX_PROTOCOL_FT8 : FTX_PROTOCOL_FT4;

    monitor_init(&dec->monitor, &dec->monitor_config);

    return dec;
}

void decoder_free(decoder_t* dec)
{
    if (dec == NULL)
        return;
    monitor_free(&dec->monitor);
    free(dec);
}

void decoder_reset(decoder_t* dec, long utc_time, int num_samples)
{
    if (dec == NULL)
        return;
    dec->utc_time = utc_time;
    dec->num_candidates = 0;
    dec->num_decoded = 0;
    memset(dec->callsign_hashtable, 0, sizeof(dec->callsign_hashtable));
    monitor_reset(&dec->monitor);
}

bool decoder_is_duplicate(decoder_t* dec, const ftx_message_t* msg)
{
    for (int i = 0; i < dec->num_decoded; ++i)
    {
        if (dec->decoded[i].hash == msg->hash)
        {
            // Compare full payload to confirm
            if (memcmp(dec->decoded[i].payload, msg->payload, FTX_PAYLOAD_LENGTH_BYTES) == 0)
                return true;
        }
    }
    return false;
}

bool decoder_add_decoded(decoder_t* dec, const ftx_message_t* msg)
{
    if (dec->num_decoded >= DECODER_MAX_DECODED)
        return false;
    dec->decoded[dec->num_decoded] = *msg;
    dec->num_decoded++;
    return true;
}
