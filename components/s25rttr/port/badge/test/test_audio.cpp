// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The audio driver on the PC: the two tasks of the badge are threads here,
// so that the thread sanitizer sees them. The argument is an Ogg Vorbis file
// of 44100 Hz, or nothing for a test without music.

#include "AudioTanmatsu.h"
#include "driver/IAudioDriverCallback.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

namespace {
int failures = 0;
#define CHECK(x) ((x) ? void() : (void)(++failures, fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x)))

struct Callback final : IAudioDriverCallback
{
    int finished = 0;
    void msgMusicFinished() override { ++finished; }
};

std::vector<char> wave(unsigned rate, unsigned frames, uint8_t value)
{
    std::vector<char> v(44 + frames, static_cast<char>(value));
    memcpy(v.data(), "RIFF", 4);
    const auto put = [&](size_t at, uint32_t x, int n) {
        for(int i = 0; i < n; ++i)
            v[at + i] = static_cast<char>(x >> (8 * i));
    };
    put(22, 1, 2);
    put(24, rate, 4);
    put(34, 8, 2);
    return v;
}

long energy(const int16_t* p, int samples)
{
    long sum = 0;
    for(int i = 0; i < samples; ++i)
        sum += std::abs(p[i]);
    return sum / samples;
}

void nap(int ms)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}
} // namespace

int main(int argc, char** argv)
{
    Callback callback;
    AudioTanmatsu d(&callback);
    CHECK(d.initialize());
    static int16_t out[2 * 1500];
    s2_audio_fill(out, 1500);
    CHECK(energy(out, 3000) == 0);

    // A constant sample of 11025 Hz: 4 output frames for each of its own
    const auto loud = d.loadEffect(wave(11025, 100, 228), ".wav");
    CHECK(loud.getDriverData());
    d.setMasterEffectVolume(255);
    EffectPlayId id = d.playEffect(loud, 255, false);
    CHECK(d.isEffectPlaying(id));
    s2_audio_fill(out, 1500);
    CHECK(out[0] > 24000 && out[0] < 25600 && out[1] == out[0] && out[2 * 399] == out[0] && out[2 * 401] == 0);
    CHECK(!d.isEffectPlaying(id));
    // It loops until it is stopped, and half the volume is half as loud
    id = d.playEffect(loud, 128, true);
    s2_audio_fill(out, 1500);
    CHECK(out[2 * 1400] > 12000 && out[2 * 1400] < 13000 && d.isEffectPlaying(id));
    d.stopEffect(id);
    s2_audio_fill(out, 10);
    CHECK(out[0] == 0);
    // More effects than voices, and no overflow
    int playing = 0;
    for(int i = 0; i < 40; ++i)
        playing += d.playEffect(loud, 255, true) != EffectPlayId::Invalid;
    CHECK(playing == 16);
    s2_audio_fill(out, 100);
    CHECK(out[0] == 32767);
    d.unloadSound(loud); // while it plays
    s2_audio_fill(out, 100);
    CHECK(out[0] == 0);
    CHECK(!d.loadEffect(std::vector<char>(20, 'x'), ".wav").getDriverData());
    CHECK(!d.loadEffect(wave(11025, 0, 0), ".wav").getDriverData());

    S2AudioStats stats;
    s2_audio_take_stats(&stats);
    CHECK(stats.mostVoices == 16);

    // The badge's two tasks
    std::atomic<bool> stop{false};
    std::atomic<long> heard{0};
    std::thread music([&] {
        while(!stop)
        {
            if(!s2_music_step())
                nap(5);
        }
    });
    std::thread audio([&] {
        static int16_t block[2 * 441];
        while(!stop)
        {
            s2_audio_fill(block, 441);
            heard = energy(block, 882);
            nap(1); // ten times as fast as the codec
        }
    });
    const auto missing = d.loadMusic("/nothing/here.ogg");
    d.playMusic(missing, 0);
    const auto text = d.loadMusic(__FILE__);
    d.playMusic(text, 0);
    nap(100);
    const auto beep = d.loadEffect(wave(11025, 4000, 200), ".wav");
    if(argc > 1 && strcmp(argv[1], "/dev/null") != 0)
    {
        const std::string path = argv[1];
        const auto song = d.loadMusic(std::vector<char>(path.begin(), path.end()), ".ogg");
        d.setMusicVolume(255);
        d.playMusic(song, 0);
        for(int i = 0; i < 400 && heard == 0; ++i)
            nap(5);
        CHECK(heard > 0);
        d.stopMusic(); // a fade of a second, 0.1 s here
        for(int i = 0; i < 400 && heard != 0; ++i)
            nap(5);
        CHECK(heard == 0);
        AudioTanmatsu::poll();
        CHECK(callback.finished == 0);
        for(int i = 0; i < 200; ++i)
        {
            d.playMusic(song, i % 3);
            const EffectPlayId play = d.playEffect(beep, 200, i % 2);
            d.changeVolume(play, 100);
            d.setMusicVolume(static_cast<uint8_t>(i));
            if(i % 5 == 0)
                d.stopMusic();
            nap(1);
            if(i % 2)
                d.stopEffect(play);
        }
        d.setMusicVolume(255);
        d.playMusic(song, 0);
        for(int i = 0; i < 6000 && callback.finished == 0; ++i)
        {
            nap(5);
            AudioTanmatsu::poll();
        }
        CHECK(callback.finished == 1);
        printf("The song ended and the engine was told\n");
    }
    s2_audio_shutdown();
    stop = true;
    music.join();
    audio.join();
    d.cleanUp();
    printf(failures ? "%d checks failed\n" : "All checks passed\n", failures);
    return failures != 0;
}
