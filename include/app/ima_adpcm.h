#pragma once

#include <stddef.h>
#include <stdint.h>

// Decoder for the mono IMA ADPCM blocks ffmpeg writes (`-c:a adpcm_ima_wav`). A block starts with
// a 4-byte header (the first sample as int16, the step index, one unused byte) followed by two
// 4-bit samples per byte, low nibble first. Blocks are independent, so playback can start or loop
// at any block. No Arduino types: checked on a computer against ffmpeg's own decoder.
namespace ima_adpcm {

constexpr int16_t kStepTable[89] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,
    28,    31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,
    107,   118,   130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,
    408,   449,   494,   544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,
    1552,  1707,  1878,  2066,  2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,
    5894,  6484,  7132,  7845,  8630,  9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
    22385, 24623, 27086, 29794, 32767};
constexpr int8_t kIndexTable[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

constexpr size_t samples_per_block(size_t block_size) {
    return (block_size - 4) * 2 + 1;
}

// Decodes one block into `out` (samples_per_block(size) values) and returns that count.
inline size_t decode_block(const uint8_t* block, size_t size, int16_t* out) {
    int predictor = static_cast<int16_t>(block[0] | (block[1] << 8));
    int index = block[2] > 88 ? 88 : block[2];
    size_t count = 0;
    out[count++] = static_cast<int16_t>(predictor);
    for (size_t at = 4; at < size; ++at) {
        for (int half = 0; half < 2; ++half) {
            const int nibble = (block[at] >> (half * 4)) & 0x0F;
            const int step = kStepTable[index];
            int diff = step >> 3;
            if (nibble & 4) {
                diff += step;
            }
            if (nibble & 2) {
                diff += step >> 1;
            }
            if (nibble & 1) {
                diff += step >> 2;
            }
            if (nibble & 8) {
                diff = -diff;
            }
            predictor += diff;
            predictor = predictor > 32767 ? 32767 : predictor < -32768 ? -32768 : predictor;
            index += kIndexTable[nibble & 7];
            index = index < 0 ? 0 : index > 88 ? 88 : index;
            out[count++] = static_cast<int16_t>(predictor);
        }
    }
    return count;
}

}  // namespace ima_adpcm
