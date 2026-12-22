#include "app/music.h"

#include <M5Cardputer.h>
#include <esp_partition.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <string.h>

#include "app/ima_adpcm.h"

namespace music {
namespace {

// Partition image written by tools/music/build.sh: a 16-byte header, then ADPCM blocks.
struct Header {
    char magic[4];  // "ADP1"
    uint32_t sample_rate;
    uint16_t block_size;
    uint16_t samples_per_block;
    uint32_t blocks;
};
static_assert(sizeof(Header) == 16, "header layout is part of the image format");

constexpr const char* kPartition = "audio";
constexpr uint8_t kChannel = 7;  // a speaker channel of its own
constexpr uint8_t kVolume = 160;
constexpr size_t kBuffers = 3;  // two may be queued while the third is being filled
constexpr size_t kMaxBlockSamples = 2048;
constexpr uint32_t kTaskStackBytes = 6 * 1024;

int16_t buffers[kBuffers][kMaxBlockSamples];
volatile bool running = false;         // the task exists (or is about to)
volatile bool stop_requested = false;

void play(void*) {
    const esp_partition_t* partition =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, kPartition);
    const void* mapped = nullptr;
    esp_partition_mmap_handle_t handle = 0;
    if (partition != nullptr &&
        esp_partition_mmap(partition, 0, partition->size, ESP_PARTITION_MMAP_DATA, &mapped,
                           &handle) == ESP_OK) {
        Header header;
        memcpy(&header, mapped, sizeof(header));
        const bool valid = memcmp(header.magic, "ADP1", 4) == 0 && header.blocks > 0 &&
                           header.samples_per_block > 0 &&
                           header.samples_per_block <= kMaxBlockSamples &&
                           header.samples_per_block == ima_adpcm::samples_per_block(header.block_size) &&
                           sizeof(Header) + static_cast<size_t>(header.blocks) * header.block_size <=
                               partition->size;
        if (valid) {
            auto& speaker = M5Cardputer.Speaker;
            const uint8_t previous_volume = speaker.getVolume();
            speaker.setVolume(kVolume);
            speaker.setChannelVolume(kChannel, 255);
            const uint8_t* blocks = static_cast<const uint8_t*>(mapped) + sizeof(Header);
            size_t block = 0;
            size_t slot = 0;
            while (!stop_requested) {
                if (speaker.isPlaying(kChannel) >= 2) {
                    vTaskDelay(pdMS_TO_TICKS(5));
                    continue;
                }
                const size_t samples = ima_adpcm::decode_block(
                    blocks + block * header.block_size, header.block_size, buffers[slot]);
                if (!speaker.playRaw(buffers[slot], samples, header.sample_rate, false, 1, kChannel,
                                     false)) {
                    vTaskDelay(pdMS_TO_TICKS(5));
                    continue;
                }
                slot = (slot + 1) % kBuffers;
                block = (block + 1) % header.blocks;  // loop
            }
            speaker.stop(kChannel);
            speaker.setVolume(previous_volume);
        }
        esp_partition_munmap(handle);
    }
    running = false;
    vTaskDelete(nullptr);
}

}  // namespace

void toggle() {
    if (running) {
        stop_requested = true;
        return;
    }
    stop_requested = false;
    running = true;
    if (xTaskCreatePinnedToCore(play, "music", kTaskStackBytes, nullptr, 1, nullptr, 0) != pdPASS) {
        running = false;
    }
}

}  // namespace music
