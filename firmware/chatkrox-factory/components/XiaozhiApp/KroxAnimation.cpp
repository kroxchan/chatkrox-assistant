#include "KroxAnimation.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <new>

#include "bsp/esp-bsp.h"
#include "esp_heap_caps.h"
#include "esp_jpeg_dec.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "src/misc/cache/instance/lv_image_cache.h"

namespace krox {
namespace {
constexpr char Tag[] = "KroxAnimation";
constexpr unsigned Side = 320;
constexpr size_t PixelBytes = Side * Side * sizeof(uint16_t);
constexpr size_t PreloadChunk = 8192;
constexpr long MaxPackBytes = 768 * 1024;
constexpr unsigned ClipCount = static_cast<unsigned>(Clip::Count);
constexpr const char *Paths[ClipCount] = {
    BSP_SPIFFS_MOUNT_POINT "/krox/still.krx",
    BSP_SPIFFS_MOUNT_POINT "/krox/idle.krx",
    BSP_SPIFFS_MOUNT_POINT "/krox/thinking.krx",
    BSP_SPIFFS_MOUNT_POINT "/krox/speaking.krx",
    BSP_SPIFFS_MOUNT_POINT "/krox/dunk.krx",
};
constexpr unsigned ExpectedFrames[ClipCount] = {1, 48, 60, 48, DunkFrames};

unsigned slot(Clip clip) { return static_cast<unsigned>(clip); }

uint32_t nowMs() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }
}

struct Animation {
    std::atomic_uint refs{2};
    std::atomic_bool stop{false};
    std::atomic_bool defer_preload{false};
    std::atomic<Clip> wanted{Clip::Still};
    std::atomic_uint32_t celebration{0};
    std::atomic_int ready{-1};
    lv_image_dsc_t images[2]{};
    uint16_t *pixels[2]{};
    uint8_t *packs[ClipCount]{};
    Frames clips[ClipCount]{};

    ~Animation()
    {
        for (auto buffer : pixels) heap_caps_free(buffer);
        for (auto buffer : packs) heap_caps_free(buffer);
    }

    void release()
    {
        if (refs.fetch_sub(1, std::memory_order_acq_rel) == 1) delete this;
    }

    bool waitForPreload()
    {
        while (defer_preload.load() && !stop.load()) vTaskDelay(pdMS_TO_TICKS(30));
        return !stop.load();
    }

    size_t load(unsigned i)
    {
        if (!waitForPreload()) return 0;
        FILE *file = fopen(Paths[i], "rb");
        if (!file) return 0;
        long length = -1;
        if (fseek(file, 0, SEEK_END) == 0) length = ftell(file);
        if (length <= 0 || length > MaxPackBytes || fseek(file, 0, SEEK_SET) != 0) {
            fclose(file);
            return 0;
        }
        auto *bytes = static_cast<uint8_t *>(heap_caps_malloc(length, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        size_t read = 0;
        while (bytes && read < static_cast<size_t>(length) && waitForPreload()) {
            size_t chunk = std::min(PreloadChunk, static_cast<size_t>(length) - read);
            if (fread(bytes + read, 1, chunk, file) != chunk) break;
            read += chunk;
            // Give flash users a scheduling opportunity between reads.
            vTaskDelay(1);
        }
        fclose(file);
        if (read == static_cast<size_t>(length) && clips[i].parse(bytes, read) &&
                clips[i].count == ExpectedFrames[i]) {
            packs[i] = bytes;
            return read;
        }
        clips[i].count = 0;
        heap_caps_free(bytes);
        return 0;
    }

    bool decode(jpeg_dec_handle_t decoder, unsigned index, Frame frame, Clip clip)
    {
        if (!frame.data) return false;
        jpeg_dec_io_t io{};
        io.inbuf = frame.data;
        io.inbuf_len = static_cast<int>(frame.size);
        jpeg_dec_header_info_t header{};
        int output_bytes = 0;
        if (jpeg_dec_parse_header(decoder, &io, &header) != JPEG_ERR_OK ||
                header.width != Side || header.height != Side ||
                jpeg_dec_get_outbuf_len(decoder, &output_bytes) != JPEG_ERR_OK ||
                output_bytes != static_cast<int>(PixelBytes)) return false;
        io.outbuf = reinterpret_cast<uint8_t *>(pixels[index]);
        if (jpeg_dec_process(decoder, &io) != JPEG_ERR_OK) return false;
        if (clip == Clip::Thinking) {
            for (unsigned y = 0; y < Side; ++y) {
                auto *row = pixels[index] + y * Side;
                for (unsigned x = 0; x < 54; ++x) row[x] = thinkingPixel(x, y, row[x]);
                for (unsigned x = 266; x < Side; ++x) row[x] = thinkingPixel(x, y, row[x]);
                if (y < 9 || y >= 314) {
                    for (unsigned x = 54; x < 266; ++x) row[x] = thinkingPixel(x, y, row[x]);
                }
            }
        }
        return true;
    }

    void run()
    {
        for (unsigned i = 0; i < 2; ++i) {
            pixels[i] = static_cast<uint16_t *>(heap_caps_aligned_alloc(
                16, PixelBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
            if (!pixels[i]) {
                ESP_LOGW(Tag, "No PSRAM for animation buffers");
                return;
            }
            images[i].header.magic = LV_IMAGE_HEADER_MAGIC;
            images[i].header.cf = LV_COLOR_FORMAT_RGB565;
            images[i].header.w = images[i].header.h = Side;
            images[i].header.stride = Side * sizeof(uint16_t);
            images[i].data_size = PixelBytes;
            images[i].data = reinterpret_cast<const uint8_t *>(pixels[i]);
        }
        jpeg_dec_config_t config = DEFAULT_JPEG_DEC_CONFIG();
        config.output_type = JPEG_PIXEL_FORMAT_RGB565_LE;
        jpeg_dec_handle_t decoder = nullptr;
        if (jpeg_dec_open(&config, &decoder) != JPEG_ERR_OK) {
            ESP_LOGW(Tag, "JPEG decoder unavailable");
            return;
        }

        size_t total = load(slot(Clip::Still));
        unsigned next_buffer = 0;
        if (!stop.load() && decode(decoder, 0, clips[slot(Clip::Still)].at(0), Clip::Still)) {
            ready.store(0, std::memory_order_release);
            next_buffer = 1;
        }
        for (unsigned i = 1; i < ClipCount && !stop.load(); ++i) total += load(i);
        bool healthy = !stop.load();
        for (const auto &clip : clips) healthy = healthy && clip.count != 0;
        if (healthy) {
            ESP_LOGI(Tag, "Animation preloaded: %u bytes; largest PSRAM block %u",
                     unsigned(total), unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)));
        } else if (!stop.load()) {
            ESP_LOGW(Tag, "Animation assets incomplete; using available frames");
        }

        Timeline timeline;
        Sample last{Clip::Count, 0};
        unsigned decode_count = 0;
        int64_t max_decode_us = 0;
        while (!stop.load()) {
            if (ready.load(std::memory_order_acquire) < 0) {
                const Clip target = wanted.load();
                Sample next = timeline.sample(nowMs(), target, celebration.load(), clips[slot(target)].count);
                if (!clips[slot(next.clip)].count) next = {Clip::Still, 0};
                if (last.clip != next.clip || last.index != next.index) {
                    last = next;
                    const int64_t begin = esp_timer_get_time();
                    if (decode(decoder, next_buffer, clips[slot(next.clip)].at(next.index), next.clip)) {
                        if (decode_count < 16) {
                            max_decode_us = std::max(max_decode_us, esp_timer_get_time() - begin);
                            if (++decode_count == 16) {
                                ESP_LOGI(Tag, "First 16 animation frames decoded; max %u us",
                                         unsigned(max_decode_us));
                            }
                        }
                        ready.store(static_cast<int>(next_buffer), std::memory_order_release);
                        next_buffer ^= 1;
                    }
                }
            }
            vTaskDelay(pdMS_TO_TICKS(12));
        }
        jpeg_dec_close(decoder);
    }
};

Animation *startAnimation()
{
    auto *animation = new (std::nothrow) Animation;
    if (!animation) return nullptr;
    if (xTaskCreate([](void *context) {
            auto *session = static_cast<Animation *>(context);
            session->run();
            session->release();
            vTaskDelete(nullptr);
        }, "krox_anim", 8192, animation, 1, nullptr) != pdPASS) {
        delete animation;
        return nullptr;
    }
    return animation;
}

void stopAnimation(Animation *animation)
{
    if (!animation) return;
    animation->stop.store(true);
    for (auto &image : animation->images) lv_image_cache_drop(&image);
    animation->release();
}

void setAnimation(Animation *animation, Clip clip, uint32_t celebration, bool deferPreload)
{
    if (!animation) return;
    animation->wanted.store(clip);
    animation->celebration.store(celebration);
    animation->defer_preload.store(deferPreload);
}

bool presentAnimation(Animation *animation, lv_obj_t *image)
{
    if (!animation || !image) return false;
    const int ready = animation->ready.load(std::memory_order_acquire);
    if (ready < 0) return false;
    lv_image_set_src(image, &animation->images[ready]);
    lv_obj_invalidate(image);
    // The newly displayed buffer is now held by LVGL. The worker will only
    // write the old one and can publish at most one frame before we return.
    animation->ready.store(-1, std::memory_order_release);
    return true;
}
} // namespace krox
