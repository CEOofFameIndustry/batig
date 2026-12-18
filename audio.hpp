#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <pulse/simple.h>
#include <random>
#include <thread>

enum class Sound { Wind, Crack, Sonic };
constexpr unsigned rate = 48000;
using Samples = std::array<float, rate / 4>;

inline Samples synthesize(Sound sound) {
    Samples samples{};
    std::minstd_rand rng(227);
    std::uniform_real_distribution<float> noise(-1, 1);
    double low = 0, bass = 0;
    for (size_t i = 0; i < samples.size(); ++i) {
        double t = double(i) / rate, white = noise(rng);
        low += .14 * (white - low);
        bass += .035 * (low - bass);
        if (sound == Sound::Wind) {
            double sweep = (t - .084) / .044;
            samples[i] = .082 * (low - bass) * std::exp(-sweep * sweep);
            continue;
        }
        double body = std::sin(6.2831853 * t * (145 + 240 * std::exp(-90 * t)));
        double crack = .42 * white * std::exp(-175 * t) + (.5 * low + .11 * body) * std::exp(-42 * t);
        samples[i] = .30 * crack;
        if (i > 1500)
            samples[i] += .14 * samples[i - 1500];
        if (sound == Sound::Sonic) {
            // A short pressure pulse followed by a lower, falling resonance.
            double thump = std::sin(6.2831853 * t * (82 + 84 * std::exp(-34 * t)));
            samples[i] += (.046 * thump + .12 * bass) * std::exp(-23 * t);
        }
    }
    return samples;
}

inline void playSound(Sound sound) {
    std::thread([sound] {
        auto samples = synthesize(sound);
        pa_sample_spec format{PA_SAMPLE_FLOAT32NE, rate, 1};
        pa_buffer_attr buffer{UINT32_MAX, 3840, UINT32_MAX, UINT32_MAX, UINT32_MAX};
        if (auto stream = pa_simple_new(nullptr, "Batig", PA_STREAM_PLAYBACK, nullptr, "Whip", &format,
                                        nullptr, &buffer, nullptr)) {
            pa_simple_write(stream, samples.data(), sizeof samples, nullptr);
            pa_simple_drain(stream, nullptr);
            pa_simple_free(stream);
        }
    }).detach();
}
