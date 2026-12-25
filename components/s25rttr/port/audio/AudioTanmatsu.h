#pragma once
#include <driver/AudioDriver.h>
#include <atomic>
#include <mutex>
#include <string>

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
