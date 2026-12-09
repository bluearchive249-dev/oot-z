// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
// oot-z: Zwei's own sounds and voice, mixed into the game's output (OTRAudio_Thread, after the game's own audio).
//
// Every .wav or .ogg in zwei_sounds/ (beside the game, or in mods/zwei_sounds/) is loaded at start-up and played by
// its name; "gunshot_1", "gunshot_2"... are variants of "gunshot", one picked at random each time. A name with no file
// plays nothing (ZweiAudio_Play says so, and the caller falls back to the game's own sound).
// Loudness: zwei.volume (all of them) and the game's master volume.
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"
#include "soh/Enhancements/audio/AudioSettings.h"
#include "vorbis/vorbisfile.h"
#include <ship/Context.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <vector>

extern "C" {
#include "z64.h"
#include "GanondorfTuning.h"
#include "ZweiMode.h"
}

namespace {

constexpr int kRate = 32000; // (the game's output: 32 kHz stereo)

using Pcm = std::vector<int16_t>;

// a name, and its variants
std::map<std::string, std::vector<Pcm>> sSounds;
bool sLoaded = false;

struct Voice {
    const Pcm* pcm = nullptr;
    double pos = 0.0;
    float step = 1.0f; // (pitch: how fast it's read)
    float vol = 1.0f;
    int group = 0;     // (one voice line at a time: a new one cuts the last)
};
std::vector<Voice> sVoices;
std::mutex sMutex;
std::mt19937 sRand(1234);
std::atomic<float> sVolume{ 1.0f }; // (zwei.volume, read on the game's side: the tuning isn't read from the audio thread)

bool Resample(const std::vector<float>& pcm, long rate, Pcm& out) {
    size_t frames = pcm.size() / 2;
    if ((rate <= 0) || (frames == 0)) {
        return false;
    }
    size_t outN = (size_t)((double)frames * kRate / rate);
    out.resize(outN * 2);
    for (size_t i = 0; i < outN; i++) {
        double src = (double)i * rate / kRate;
        size_t a = (size_t)src;
        size_t c = std::min(a + 1, frames - 1);
        float w = (float)(src - a);
        for (int k = 0; k < 2; k++) {
            float v = pcm[a * 2 + k] * (1.0f - w) + pcm[c * 2 + k] * w;
            out[i * 2 + k] = (int16_t)std::clamp(v * 32767.0f, -32768.0f, 32767.0f);
        }
    }
    return !out.empty();
}

bool LoadOgg(const std::string& path, Pcm& out) {
    OggVorbis_File vf;
    if (ov_fopen(path.c_str(), &vf) != 0) {
        return false;
    }
    vorbis_info* info = ov_info(&vf, -1);
    int ch = (info != nullptr) ? info->channels : 0;
    long rate = (info != nullptr) ? info->rate : 0;
    std::vector<float> pcm;
    int section = 0;
    float** buf;
    long n;
    while ((ch > 0) && ((n = ov_read_float(&vf, &buf, 4096, &section)) > 0)) {
        for (long i = 0; i < n; i++) {
            pcm.push_back(buf[0][i]);
            pcm.push_back(buf[std::min(1, ch - 1)][i]);
        }
    }
    ov_clear(&vf);
    return Resample(pcm, rate, out);
}

// PCM 16/24/32-bit or 32-bit float, mono or stereo, any rate
bool LoadWav(const std::string& path, Pcm& out) {
    std::ifstream f(path, std::ios::binary);
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if ((b.size() < 12) || memcmp(b.data(), "RIFF", 4) || memcmp(b.data() + 8, "WAVE", 4)) {
        return false;
    }
    uint16_t fmt = 0, ch = 0, bits = 0;
    uint32_t rate = 0;
    const uint8_t* data = nullptr;
    size_t dataLen = 0;
    for (size_t o = 12; o + 8 <= b.size();) {
        uint32_t len;
        memcpy(&len, &b[o + 4], 4);
        size_t body = o + 8;
        if (!memcmp(&b[o], "fmt ", 4) && (len >= 16) && (body + 16 <= b.size())) {
            memcpy(&fmt, &b[body], 2);
            memcpy(&ch, &b[body + 2], 2);
            memcpy(&rate, &b[body + 4], 4);
            memcpy(&bits, &b[body + 14], 2);
            if ((fmt == 0xFFFE) && (len >= 26)) {
                memcpy(&fmt, &b[body + 24], 2);
            }
        } else if (!memcmp(&b[o], "data", 4)) {
            data = &b[body];
            dataLen = std::min<size_t>(len, b.size() - body);
            break;
        }
        o = body + len + (len & 1);
    }
    if (!data || (ch < 1) || (rate == 0) ||
        !((fmt == 1 && (bits == 16 || bits == 24 || bits == 32)) || (fmt == 3 && bits == 32))) {
        return false;
    }
    size_t step = (size_t)(bits / 8) * ch;
    size_t n = dataLen / step;
    std::vector<float> pcm(n * 2);
    for (size_t i = 0; i < n; i++) {
        for (int c = 0; c < 2; c++) {
            const uint8_t* p = data + i * step + (size_t)(bits / 8) * (size_t)std::min<int>(c, ch - 1);
            float v;
            if (fmt == 3) {
                memcpy(&v, p, 4);
            } else if (bits == 16) {
                int16_t s;
                memcpy(&s, p, 2);
                v = s / 32768.0f;
            } else if (bits == 24) {
                int32_t s = (p[0] << 8) | (p[1] << 16) | (p[2] << 24);
                v = (float)(s >> 8) / 8388608.0f;
            } else {
                int32_t s;
                memcpy(&s, p, 4);
                v = (float)s / 2147483648.0f;
            }
            pcm[i * 2 + c] = v;
        }
    }
    return Resample(pcm, (long)rate, out);
}

// "gunshot_3" -> "gunshot"; "quip_07" stays itself (a quip is one line, not a variant)
std::string BaseName(const std::string& stem) {
    if (stem.rfind("quip_", 0) == 0) {
        return stem;
    }
    size_t u = stem.find_last_of('_');
    if ((u != std::string::npos) && (u + 1 < stem.size()) &&
        std::all_of(stem.begin() + (long)u + 1, stem.end(), [](char c) { return (c >= '0') && (c <= '9'); })) {
        return stem.substr(0, u);
    }
    return stem;
}

void LoadAll() {
    std::map<std::string, std::vector<Pcm>> found;
    for (const std::string& dir : { Ship::Context::GetPathRelativeToAppDirectory("zwei_sounds"),
                                    Ship::Context::GetPathRelativeToAppDirectory("mods/zwei_sounds") }) {
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec)) {
            continue;
        }
        std::vector<std::filesystem::path> files;
        for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
            files.push_back(e.path());
        }
        std::sort(files.begin(), files.end());
        for (const auto& path : files) {
            std::string ext = path.extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if ((ext != ".wav") && (ext != ".ogg")) {
                continue;
            }
            std::string stem = path.stem().string();
            std::transform(stem.begin(), stem.end(), stem.begin(), ::tolower);
            Pcm pcm;
            if ((ext == ".ogg") ? LoadOgg(path.string(), pcm) : LoadWav(path.string(), pcm)) {
                found[BaseName(stem)].push_back(std::move(pcm));
            }
        }
    }
    std::lock_guard<std::mutex> lock(sMutex);
    sVoices.clear();
    sSounds = std::move(found);
    sLoaded = true;
}

void RegisterZweiAudio() {
    LoadAll();
}

RegisterShipInitFunc initFunc(RegisterZweiAudio, {});

} // namespace

extern "C" s32 ZweiAudio_Has(const char* name) {
    std::lock_guard<std::mutex> lock(sMutex);
    return sSounds.count(name) != 0;
}

// Plays one of a name's variants (pitch: 1 as recorded; group: nonzero, a new sound of the group cuts the last).
// False if there's no file for it
extern "C" s32 ZweiAudio_PlayEx(const char* name, f32 vol, f32 pitch, s32 group) {
    sVolume = GdfTune("zwei.volume", 1.0f);
    std::lock_guard<std::mutex> lock(sMutex);
    auto it = sSounds.find(name);
    if ((it == sSounds.end()) || it->second.empty()) {
        return false;
    }
    const auto& variants = it->second;
    const Pcm* pcm = &variants[std::uniform_int_distribution<size_t>(0, variants.size() - 1)(sRand)];
    if (group != 0) {
        sVoices.erase(std::remove_if(sVoices.begin(), sVoices.end(), [&](const Voice& v) { return v.group == group; }),
                      sVoices.end());
    }
    if (sVoices.size() >= 24) {
        sVoices.erase(sVoices.begin()); // (the oldest gives way)
    }
    Voice v;
    v.pcm = pcm;
    v.step = std::max(pitch, 0.1f);
    v.vol = vol;
    v.group = group;
    sVoices.push_back(v);
    return true;
}

// The same, with a little pitch wobble each time (no two gunshots or steps quite alike)
extern "C" s32 ZweiAudio_Play(const char* name, f32 vol) {
    float wobble = GdfTune("zwei.sound_wobble", 0.06f);
    float pitch = 1.0f + std::uniform_real_distribution<float>(-wobble, wobble)(sRand);
    return ZweiAudio_PlayEx(name, vol, pitch, 0);
}

// From the audio thread: every sound under way, added in
extern "C" void ZweiAudio_Mix(int16_t* samples, uint32_t frames) {
    std::lock_guard<std::mutex> lock(sMutex);
    if (sVoices.empty()) {
        return;
    }
    float master = AudioSettings_GetMasterVolume() * sVolume.load();
    for (Voice& v : sVoices) {
        const Pcm& pcm = *v.pcm;
        size_t len = pcm.size() / 2;
        float vol = v.vol * master;
        for (uint32_t i = 0; (i < frames) && (v.pos < (double)(len - 1)); i++) {
            size_t a = (size_t)v.pos;
            float w = (float)(v.pos - (double)a);
            for (int k = 0; k < 2; k++) {
                float s = (float)pcm[a * 2 + k] * (1.0f - w) + (float)pcm[(a + 1) * 2 + k] * w;
                int32_t out = samples[i * 2 + k] + (int32_t)(s * vol);
                samples[i * 2 + k] = (int16_t)std::clamp(out, -32768, 32767);
            }
            v.pos += v.step;
        }
    }
    sVoices.erase(std::remove_if(sVoices.begin(), sVoices.end(),
                                 [](const Voice& v) { return v.pos >= (double)(v.pcm->size() / 2 - 1); }),
                  sVoices.end());
}
