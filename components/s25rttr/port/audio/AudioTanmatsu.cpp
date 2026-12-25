// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See AudioTanmatsu.h. Without ESP_PLATFORM the tasks and the codec are
// left out: a test calls s2_audio_fill() and s2_music_step() itself.

#include "AudioTanmatsu.h"

#include "driver/IAudioDriverCallback.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#ifdef ESP_PLATFORM
#    include "drivers/AudioDriverWrapper.h"
#    include "esp_attr.h"
#    include "esp_heap_caps.h"
#    include "esp_log.h"
#    include "esp_timer.h"
#    include "freertos/FreeRTOS.h"
#    include "freertos/task.h"
#    include "tpk_audio.h"
#    include <memory>
#    define BIG_ALLOC(n) heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#    define NOW_US() esp_timer_get_time()
#    define WARN(...) ESP_LOGW("s2-audio", __VA_ARGS__)
#else
#    define BIG_ALLOC(n) malloc(n)
#    define NOW_US() 0
#    define WARN(...) (void)(std::fprintf(stderr, __VA_ARGS__), std::fputc('\n', stderr))
#    define EXT_RAM_BSS_ATTR
#endif
extern "C" {
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
}

namespace {
constexpr int outRate = 44100;
constexpr unsigned numVoices = 16;
constexpr uint32_t ringFrames = 65536; // 1.5 s
constexpr int arenaSize = 320 * 1024;
#ifdef ESP_PLATFORM
constexpr uint32_t musicStack = 10240; // 5 KB used on a 64-bit PC; the card's driver comes on top
#endif

struct Sample
{
    uint32_t frames, step; // step: 16.16 source frames for each output frame
    uint8_t pcm[1];        // unsigned 8 bit mono, one more frame than `frames`
};
struct Voice
{
    const Sample* s = nullptr;
    uint32_t pos = 0; // 16.16: a sample has at most 65535 frames (the longest here: 19849)
    std::atomic<int> gain{0}; // 256 = 1.0
    bool loop = false;
    std::atomic<bool> active{false};
};
struct Song
{
    std::string path;
};

std::mutex mixLock; // voices, ring; held for one block at most, never while reading
Voice voices[numVoices];
std::atomic<int> masterEffects{255}, masterMusic{255};
int16_t* ring = nullptr;
uint32_t ringRead = 0, ringCount = 0;
int32_t fadeLeft = 0; // frames of the fade-out still to play; 0 = no fade
bool sourceEnded = false;
std::atomic<bool> finished{false};

std::mutex askLock; // the newest request wins
bool asked = false;
std::string askedPath; // empty: stop
int askedRepeats = 0;

stb_vorbis* decoder = nullptr; // music task only
FILE* file = nullptr;
char* arena = nullptr;
int repeatsLeft = 0;
AudioTanmatsu* instance = nullptr;
std::atomic<uint32_t> mixUs{0}, musicUs{0};
std::atomic<unsigned> mostVoices{0};
#ifdef ESP_PLATFORM
std::atomic<TaskHandle_t> musicTask{nullptr};
void musicMain(void*)
{
    for(;;)
    {
        const int64_t from = NOW_US();
        const bool more = s2_music_step();
        musicUs += static_cast<uint32_t>(NOW_US() - from);
        if(!more)
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50));
    }
}
#endif

uint32_t le(const uint8_t* p, int n)
{
    uint32_t v = 0;
    while(n--)
        v = v << 8 | p[n];
    return v;
}
void ask(const std::string& path, int repeats)
{
    {
        // The end of the old song is no news any more.
        const std::lock_guard<std::mutex> lock(mixLock);
        sourceEnded = false;
    }
    {
        const std::lock_guard<std::mutex> lock(askLock);
        asked = true;
        askedPath = path;
        askedRepeats = repeats;
        finished = false;
    }
#ifdef ESP_PLATFORM
    if(musicTask)
        xTaskNotifyGive(musicTask);
#endif
}
void closeSong()
{
    if(decoder)
        stb_vorbis_close(decoder);
    decoder = nullptr;
    if(file)
        fclose(file);
    file = nullptr;
}
} // namespace

void s2_audio_fill(int16_t* out, int frames)
{
    static int32_t mono[512];
    while(frames > 512)
    {
        s2_audio_fill(out, 512);
        out += 1024;
        frames -= 512;
    }
    const int64_t from = NOW_US();
    std::memset(mono, 0, sizeof(int32_t) * frames);
    unsigned playing = 0;
    const std::lock_guard<std::mutex> lock(mixLock);
    for(Voice& v : voices)
    {
        if(!v.active)
            continue;
        ++playing;
        const Sample& s = *v.s;
        const uint32_t end = s.frames << 16, step = s.step;
        const int gain = v.gain * masterEffects / 255;
        uint32_t pos = v.pos;
        const uint8_t* const pcm = s.pcm;
        for(int i = 0; i < frames; ++i)
        {
            if(pos >= end)
            {
                if(!v.loop)
                {
                    v.active = false;
                    break;
                }
                pos -= end;
            }
            const uint32_t f = pos >> 16;
            const int frac = int(pos >> 8) & 255;
            mono[i] += (((pcm[f] - 128) * (256 - frac) + (pcm[f + 1] - 128) * frac) * gain) >> 8;
            pos += step;
        }
        v.pos = pos;
    }
    const uint32_t n = ring ? std::min<uint32_t>(ringCount, frames) : 0;
    const bool fading = fadeLeft > 0;
    const int musicGain = masterMusic;
    for(int i = 0; i < frames; ++i)
    {
        int32_t l = mono[i], r = mono[i];
        if(uint32_t(i) < n)
        {
            const int16_t* m = ring + 2 * ((ringRead + i) % ringFrames);
            int g = musicGain;
            if(fading)
                g = fadeLeft > 0 ? g * (--fadeLeft >> 4) / (outRate >> 4) : 0;
            l += (m[0] * g) >> 8;
            r += (m[1] * g) >> 8;
        }
        out[2 * i] = l > 32767 ? 32767 : (l < -32768 ? -32768 : l);
        out[2 * i + 1] = r > 32767 ? 32767 : (r < -32768 ? -32768 : r);
    }
    ringRead = (ringRead + n) % ringFrames;
    ringCount -= n;
    if(fading && fadeLeft == 0)
        ringCount = 0; // the fade is over: drop what waits
    if(sourceEnded && ringCount == 0)
    {
        sourceEnded = false;
        finished = true;
    }
    if(playing > mostVoices)
        mostVoices = playing;
    mixUs += static_cast<uint32_t>(NOW_US() - from);
}

bool s2_music_step()
{
    std::string path;
    bool go = false;
    {
        const std::lock_guard<std::mutex> lock(askLock);
        if(asked)
        {
            asked = false;
            go = true;
            path = askedPath;
            repeatsLeft = askedRepeats;
        }
    }
    if(go)
    {
        closeSong();
        {
            const std::lock_guard<std::mutex> lock(mixLock);
            sourceEnded = false;
            finished = false;
            if(!path.empty())
                ringRead = ringCount = fadeLeft = 0;
        }
        if(path.empty() || !ring || !arena)
            return false;
        file = fopen(path.c_str(), "rb");
        if(!file)
        {
            WARN("No music: cannot open %.150s", path.c_str());
            return false;
        }
        setvbuf(file, nullptr, _IOFBF, 16384);
        stb_vorbis_alloc a = {arena, arenaSize};
        int err = 0;
        decoder = stb_vorbis_open_file(file, 0, &err, &a);
        if(!decoder || stb_vorbis_get_info(decoder).sample_rate != unsigned(outRate))
        {
            WARN("No music from %.150s: error %d (Ogg Vorbis at 44100 Hz is needed)", path.c_str(), err);
            closeSong();
            return false;
        }
    }
    if(!decoder)
        return false;
    {
        const std::lock_guard<std::mutex> lock(mixLock);
        if(ringFrames - ringCount < 1024)
            return false;
    }
    static EXT_RAM_BSS_ATTR int16_t block[2 * 1024];
    const int n = stb_vorbis_get_samples_short_interleaved(decoder, 2, block, 2 * 1024);
    if(n == 0)
    {
        if(repeatsLeft != 0)
        {
            if(repeatsLeft > 0)
                --repeatsLeft;
            stb_vorbis_seek_start(decoder);
            return false; // a file without sound must not spin the task
        }
        closeSong();
        const std::lock_guard<std::mutex> lock(mixLock);
        sourceEnded = true;
        return false;
    }
    const std::lock_guard<std::mutex> lock(mixLock);
    for(int i = 0; i < n; ++i)
        std::memcpy(ring + 2 * ((ringRead + ringCount + i) % ringFrames), block + 2 * i, 4);
    ringCount += n;
    return true;
}

AudioTanmatsu::AudioTanmatsu(IAudioDriverCallback* callback) : AudioDriver(callback) {}
AudioTanmatsu::~AudioTanmatsu()
{
    cleanUp();
}

bool AudioTanmatsu::initialize()
{
    if(!ring)
        ring = static_cast<int16_t*>(BIG_ALLOC(ringFrames * 4));
    if(!arena)
        arena = static_cast<char*>(BIG_ALLOC(arenaSize));
    if(!ring || !arena)
        WARN("No memory for music");
    setNumChannels(numVoices);
    instance = this;
#ifdef ESP_PLATFORM
    if(musicTask == nullptr)
    {
        TaskHandle_t handle = nullptr;
        if(xTaskCreatePinnedToCore(musicMain, "s2-music", musicStack, nullptr, 3, &handle, 1) != pdPASS)
            WARN("The music task did not start");
        musicTask = handle;
    }
    const esp_err_t res = tpk_audio_start(s2_audio_fill);
    if(res != ESP_OK)
    {
        WARN("No sound: %s", esp_err_to_name(res));
        return false;
    }
#endif
    return initialized = true;
}

void AudioTanmatsu::cleanUp()
{
    instance = nullptr;
    ask("", 0);
#ifdef ESP_PLATFORM
    tpk_audio_stop();
#endif
    for(Voice& v : voices)
        v.active = false;
    AudioDriver::cleanUp();
}

driver::RawSoundHandle AudioTanmatsu::loadEffect(const std::string&)
{
    return createRawSoundHandle(nullptr, driver::SoundType::Effect); // the engine never calls this
}

driver::RawSoundHandle AudioTanmatsu::loadEffect(const std::vector<char>& data, const std::string&)
{
    // libsiedler2 writes the 44 byte header of WAV_Header.h and the samples
    const auto* p = reinterpret_cast<const uint8_t*>(data.data());
    Sample* s = nullptr;
    if(data.size() > 44 && data.size() < 65535 && !std::memcmp(p, "RIFF", 4) && le(p + 22, 2) == 1 && le(p + 34, 2) == 8 && le(p + 24, 4))
    {
        const uint32_t frames = data.size() - 44;
        s = static_cast<Sample*>(BIG_ALLOC(sizeof(Sample) + frames));
        if(s)
        {
            s->frames = frames;
            s->step = (uint64_t(le(p + 24, 4)) << 16) / outRate;
            std::memcpy(s->pcm, p + 44, frames);
            s->pcm[frames] = s->pcm[frames - 1];
        }
    }
    return createRawSoundHandle(s, driver::SoundType::Effect);
}

driver::RawSoundHandle AudioTanmatsu::loadMusic(const std::string& filepath)
{
    return createRawSoundHandle(new Song{filepath}, driver::SoundType::Music);
}

driver::RawSoundHandle AudioTanmatsu::loadMusic(const std::vector<char>& data, const std::string& ext)
{
    // The data is the path of the file: see LoadSND.cpp
    if(ext != ".ogg" || data.empty() || data.size() > 512)
        return createRawSoundHandle(nullptr, driver::SoundType::Music);
    return loadMusic(std::string(data.begin(), data.end()));
}

int AudioTanmatsu::doPlayEffect(driver::RawSoundHandle::DriverData driverData, uint8_t volume, bool loop)
{
    const std::lock_guard<std::mutex> lock(mixLock);
    for(unsigned i = 0; i < numVoices; ++i)
    {
        Voice& v = voices[i];
        if(v.active)
            continue;
        v.s = static_cast<const Sample*>(driverData);
        v.pos = 0;
        v.gain = volume;
        v.loop = loop;
        v.active = true;
        return i;
    }
    return -1;
}
void AudioTanmatsu::doStopEffect(int channel)
{
    const std::lock_guard<std::mutex> lock(mixLock);
    voices[channel].active = false;
}
bool AudioTanmatsu::isEffectPlaying(EffectPlayId play_id)
{
    const int channel = getEffectChannel(play_id);
    if(channel < 0)
        return false;
    if(voices[channel].active)
        return true;
    removeEffect(play_id);
    return false;
}
void AudioTanmatsu::changeVolume(EffectPlayId play_id, uint8_t volume)
{
    const int channel = getEffectChannel(play_id);
    if(channel >= 0)
        voices[channel].gain = volume;
}
void AudioTanmatsu::setMasterEffectVolume(uint8_t volume)
{
    masterEffects = volume;
}
void AudioTanmatsu::setMusicVolume(uint8_t volume)
{
    masterMusic = volume;
}
void AudioTanmatsu::playMusic(const driver::RawSoundHandle& sound, int repeats)
{
    if(sound.getDriverData() && sound.getType() == driver::SoundType::Music)
        ask(static_cast<Song*>(sound.getDriverData())->path, repeats);
}
void AudioTanmatsu::stopMusic()
{
    ask("", 0);
    const std::lock_guard<std::mutex> lock(mixLock);
    if(ringCount)
        fadeLeft = outRate;
}
void AudioTanmatsu::doUnloadSound(driver::RawSoundHandle sound)
{
    if(sound.getType() == driver::SoundType::Music)
    {
        delete static_cast<Song*>(sound.getDriverData()); // the task has its own copy of the path
        return;
    }
    {
        const std::lock_guard<std::mutex> lock(mixLock);
        for(Voice& v : voices)
        {
            if(v.s == sound.getDriverData())
                v.active = false;
        }
    }
    free(sound.getDriverData());
}
void AudioTanmatsu::poll()
{
    if(instance && finished.exchange(false))
        instance->driverCallback->msgMusicFinished();
}

void s2_audio_take_stats(S2AudioStats* out)
{
    out->mixUs = mixUs.exchange(0);
    out->musicUs = musicUs.exchange(0);
    out->mostVoices = mostVoices.exchange(0);
#ifdef ESP_PLATFORM
    out->musicStackLeft = musicTask != nullptr ? uxTaskGetStackHighWaterMark(musicTask) : 0;
#else
    out->musicStackLeft = 0;
#endif
}

void s2_audio_shutdown()
{
#ifdef ESP_PLATFORM
    tpk_audio_stop();
#endif
    ask("", 0);
}

#ifdef ESP_PLATFORM
extern "C" bool __wrap__ZN18AudioDriverWrapper10loadDriverERNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE(
  AudioDriverWrapper* self, std::string&)
{
    return self->loadDriver(std::unique_ptr<driver::IAudioDriver>(new AudioTanmatsu(self)));
}
#endif
