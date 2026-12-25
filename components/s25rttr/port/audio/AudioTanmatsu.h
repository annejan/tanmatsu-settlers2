// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The engine's audio driver on the badge: effects are mixed in the audio
// task, music is Ogg Vorbis from the card, decoded ahead on a task of its
// own. docs/scout/audio.md has the reasons. It takes the place of the drivers
// that AudioDriverWrapper::loadDriver(std::string&) looks for (--wrap in
// main/CMakeLists.txt).
#pragma once

#include "driver/AudioDriver.h"
#include <cstdint>
#include <string>
#include <vector>

class AudioTanmatsu final : public driver::AudioDriver
{
public:
    explicit AudioTanmatsu(IAudioDriverCallback* callback);
    ~AudioTanmatsu() override;
    const char* getName() const override { return "Tanmatsu mixer"; }
    bool initialize() override;
    void cleanUp() override;
    driver::RawSoundHandle loadEffect(const std::string& filepath) override;
    driver::RawSoundHandle loadEffect(const std::vector<char>& data, const std::string& ext) override;
    driver::RawSoundHandle loadMusic(const std::string& filepath) override;
    driver::RawSoundHandle loadMusic(const std::vector<char>& data, const std::string& ext) override;
    void playMusic(const driver::RawSoundHandle& sound, int repeats) override;
    void stopMusic() override;
    bool isEffectPlaying(EffectPlayId play_id) override;
    void changeVolume(EffectPlayId play_id, uint8_t volume) override;
    void setMasterEffectVolume(uint8_t volume) override;
    void setMusicVolume(uint8_t volume) override;

    /// Game thread, once a picture: tells the engine that a track is over.
    static void poll();

protected:
    int doPlayEffect(driver::RawSoundHandle::DriverData driverData, uint8_t volume, bool loop) override;
    void doStopEffect(int channel) override;
    void doUnloadSound(driver::RawSoundHandle sound) override;
};

/// Audio task: 44100 Hz stereo.
void s2_audio_fill(int16_t* samples, int frames);
/// Music task: one step; false when there is nothing to do.
bool s2_music_step();

struct S2AudioStats
{
    uint32_t mixUs, musicUs; ///< time spent since the last call
    unsigned mostVoices;
    unsigned musicStackLeft;
};
void s2_audio_take_stats(S2AudioStats* out);
/// Silence before the restart to the launcher, from any task.
void s2_audio_shutdown();
