// PS Vita audio for the engine's sound hooks (midp.h hostAudio*).
//
// The game's resources are short Nokia ringing tones (com.nokia.mid.sound.Sound FORMAT_TONE), so the
// same parsers the Windows host uses (engine/host_midi.cpp: parseNokiaTone, parseMidi) turn them into
// note events here, and a small square-wave synthesizer plays them. RIFF WAVs are resampled instead.
// Everything is mixed to 48 kHz stereo for the main SceAudioOut port: the panel's port requires that
// rate, and the phones' tones sit far below it anyway.
//
// As on the handsets, one source plays at a time: a new sound replaces the old one, and the engine's
// getState()/Sound: On-Off toggle see hostAudioPlaying() turn false the moment the sound ends.
#include "audio_vita.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>

#include "host_midi.h"
#include "midp.h"

namespace vitaaudio {
namespace {

constexpr int kRate = 48000;
// One sceAudioOutOutput call: 512 frames per channel, about 10 ms, small enough for sound effects.
constexpr int kBlock = 512;
constexpr int kMaxVoices = 16;
constexpr double kFrameMs = 1000.0 / kRate;
constexpr double kAttackStep = 1.0 / (0.002 * kRate);   // 2 ms fade in, no click at note start
constexpr double kReleaseStep = 1.0 / (0.030 * kRate);  // 30 ms fade out after a note ends
constexpr double kStopStep = 1.0 / (0.006 * kRate);     // stop() fades instead of cutting the wave

struct Voice {
    bool active = false;
    bool held = false;
    int channel = 0;
    int note = -1;
    double freq = 0.0;
    double phase = 0.0;
    double gain = 0.0;
    double level = 0.0;
};

struct Source {
    enum Kind { Empty, Wave, Song } kind = Empty;
    double gain = 1.0;
    int loopsLeft = 0;    // < 0 plays forever
    double fade = 1.0;    // 1 normally, ramps to 0 after stop()
    bool fading = false;

    // WAV, already converted to interleaved stereo
    std::vector<std::int16_t> pcm;
    double rate = kRate;
    double frame = 0.0;

    // MIDI file or ringing tone
    pophost::MidiSong song;
    double ms = 0.0;
    std::size_t next = 0;
    bool tail = false;   // song over: let the last notes ring out before clearing
    int channelVolume[16] = {};
    Voice voices[kMaxVoices];
};

// libstdc++'s std::thread and std::mutex cannot be used here: the toolchain's gthr decides whether
// threads are available by probing the weak symbol pthread_cancel, which a static archive never
// supplies, so std::thread throws std::system_error (uncaught -> the app dies at startup) and the
// std::mutex lock becomes a no-op. The native SceKernel primitives have no such problem.
SceUID g_mutex = -1;
Source g_source;
std::atomic<bool> g_playing{false};
std::atomic<bool> g_running{false};
SceUID g_thread = -1;
int g_port = -1;

// Guards g_source between the game thread and the mixer thread.
struct Lock {
    Lock() {
        if (g_mutex >= 0) sceKernelLockMutex(g_mutex, 1, nullptr);
    }
    ~Lock() {
        if (g_mutex >= 0) sceKernelUnlockMutex(g_mutex, 1);
    }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};

std::string hex(int v) {
    char text[16];
    std::snprintf(text, sizeof(text), "0x%08x", static_cast<unsigned>(v));
    return text;
}

std::uint32_t le32(const std::vector<std::uint8_t>& d, std::size_t p) {
    return d[p] | (d[p + 1] << 8) | (d[p + 2] << 16) | (static_cast<std::uint32_t>(d[p + 3]) << 24);
}

// RIFF/WAVE PCM (8 or 16 bit, mono or stereo) to interleaved 16-bit stereo frames.
bool loadWav(const std::vector<std::uint8_t>& d, Source& s) {
    if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) != 0 || std::memcmp(d.data() + 8, "WAVE", 4) != 0) return false;
    std::size_t fmt = 0, body = 0, bodySize = 0, p = 12;
    unsigned format = 0, channels = 0, bits = 0;
    std::uint32_t rate = 0;
    while (p + 8 <= d.size()) {
        const std::uint32_t size = le32(d, p + 4);
        if (std::memcmp(d.data() + p, "fmt ", 4) == 0 && size >= 16 && p + 24 <= d.size()) {
            format = static_cast<unsigned>(d[p + 8] | (d[p + 9] << 8));
            channels = static_cast<unsigned>(d[p + 10] | (d[p + 11] << 8));
            rate = le32(d, p + 12);
            bits = static_cast<unsigned>(d[p + 22] | (d[p + 23] << 8));
            fmt = p + 8;
        } else if (std::memcmp(d.data() + p, "data", 4) == 0) {
            body = p + 8;
            bodySize = std::min<std::size_t>(size, d.size() - body);
        }
        p += 8 + static_cast<std::size_t>(size) + (size & 1);
    }
    if (!fmt || !body || !rate || channels < 1 || channels > 2 || (bits != 8 && bits != 16) || format != 1) return false;
    const std::size_t bytes = bits / 8;
    const std::size_t count = bodySize / (bytes * channels);
    if (!count) return false;
    s.pcm.resize(count * 2);
    for (std::size_t i = 0; i < count; ++i) {
        std::int16_t sample[2] = {0, 0};
        for (unsigned c = 0; c < channels; ++c) {
            const std::size_t at = body + (i * channels + c) * bytes;
            if (bits == 8) sample[c] = static_cast<std::int16_t>((static_cast<int>(d[at]) - 128) * 256);
            else sample[c] = static_cast<std::int16_t>(d[at] | (d[at + 1] << 8));
        }
        s.pcm[i * 2] = sample[0];
        s.pcm[i * 2 + 1] = channels == 2 ? sample[1] : sample[0];
    }
    s.rate = rate;
    s.frame = 0.0;
    return true;
}

void resetSong(Source& s) {
    s.ms = 0.0;
    s.next = 0;
    s.tail = false;
    for (int& v : s.channelVolume) v = 100;
    for (Voice& v : s.voices) v = Voice();
}

void noteOff(Source& s, int channel, int note) {
    for (Voice& v : s.voices)
        if (v.active && v.held && v.channel == channel && (note < 0 || v.note == note)) v.held = false;
}

void noteOn(Source& s, int channel, int note, int velocity) {
    Voice* slot = nullptr;
    for (Voice& v : s.voices)
        if (!v.active) {
            slot = &v;
            break;
        }
    if (!slot) {
        slot = &s.voices[0];
        for (Voice& v : s.voices)
            if (v.level < slot->level) slot = &v;
    }
    *slot = Voice();
    slot->active = true;
    slot->held = true;
    slot->channel = channel;
    slot->note = note;
    slot->freq = 440.0 * std::pow(2.0, (note - 69) / 12.0);
    slot->gain = (velocity / 127.0) * (s.channelVolume[channel] / 127.0) * 0.30;
}

void dispatch(Source& s, std::uint32_t msg) {
    const int status = static_cast<int>(msg & 0xf0);
    const int channel = static_cast<int>(msg & 0x0f);
    const int d1 = static_cast<int>((msg >> 8) & 0x7f);
    const int d2 = static_cast<int>((msg >> 16) & 0x7f);
    switch (status) {
        case 0x80: noteOff(s, channel, d1); break;
        case 0x90: if (d2 > 0) noteOn(s, channel, d1, d2); else noteOff(s, channel, d1); break;
        case 0xb0: if (d1 == 7) s.channelVolume[channel] = d2; break;  // channel volume
        default: break;                                                // program, pitch bend: unused
    }
}

// One frame of a MIDI song or ringing tone: play due events, mix the voices, advance the timeline.
double songFrame(Source& s) {
    while (s.next < s.song.events.size() && s.song.events[s.next].ms <= s.ms) dispatch(s, s.song.events[s.next++].msg);
    double mix = 0.0;
    for (Voice& v : s.voices) {
        if (!v.active) continue;
        v.phase += v.freq / kRate;
        if (v.phase >= 1.0) v.phase -= 1.0;
        if (v.held) {
            if (v.level < 1.0) v.level = std::min(1.0, v.level + kAttackStep);
        } else {
            v.level -= kReleaseStep;
            if (v.level <= 0.0) {
                v.level = 0.0;
                v.active = false;
                continue;
            }
        }
        mix += (v.phase < 0.5 ? v.gain * v.level : -v.gain * v.level);
    }
    s.ms += kFrameMs;
    if (!s.tail && s.next >= s.song.events.size() && s.ms >= s.song.lengthMs) {
        if (s.loopsLeft < 0 || --s.loopsLeft > 0) {
            resetSong(s);
        } else {
            // Release the notes that are still sounding instead of cutting them.
            s.tail = true;
            for (Voice& v : s.voices) v.held = false;
        }
    }
    if (s.tail) {
        bool ringing = false;
        for (const Voice& v : s.voices)
            if (v.active) ringing = true;
        if (!ringing) s.kind = Source::Empty;
    }
    return mix;
}

std::int16_t toSample(double v) {
    v = std::max(-1.0, std::min(1.0, v));
    return static_cast<std::int16_t>(std::lround(v * 32767.0));
}

void renderBlock(std::int16_t* out, int frames) {
    Lock lock;
    Source& s = g_source;
    int i = 0;
    for (; i < frames; ++i) {
        if (s.kind == Source::Empty) break;
        double left = 0.0, right = 0.0;
        if (s.kind == Source::Song) {
            left = right = songFrame(s);
        } else {
            const std::size_t count = s.pcm.size() / 2;
            if (s.frame >= static_cast<double>(count)) {
                if (s.loopsLeft < 0 || --s.loopsLeft > 0) s.frame -= static_cast<double>(count);
                else {
                    s.kind = Source::Empty;
                    break;
                }
            }
            const std::size_t at0 = static_cast<std::size_t>(s.frame);
            const std::size_t at1 = std::min(at0 + 1, count - 1);
            const double t = s.frame - static_cast<double>(at0);
            left = (s.pcm[at0 * 2] * (1.0 - t) + s.pcm[at1 * 2] * t) / 32768.0;
            right = (s.pcm[at0 * 2 + 1] * (1.0 - t) + s.pcm[at1 * 2 + 1] * t) / 32768.0;
            s.frame += s.rate / kRate;
        }
        if (s.fading) {
            s.fade -= kStopStep;
            if (s.fade <= 0.0) {
                s.fade = 0.0;
                s.kind = Source::Empty;
            }
        }
        const double scale = s.gain * s.fade;
        out[i * 2] = toSample(left * scale);
        out[i * 2 + 1] = toSample(right * scale);
    }
    if (i < frames) std::memset(out + i * 2, 0, static_cast<std::size_t>(frames - i) * 2 * sizeof(std::int16_t));
    if (s.kind == Source::Empty) g_playing.store(false);
}

int audioThread(SceSize, void*) {
    std::vector<std::int16_t> block(static_cast<std::size_t>(kBlock) * 2);
    while (g_running.load()) {
        renderBlock(block.data(), kBlock);
        if (sceAudioOutOutput(g_port, block.data()) < 0) {
            pop::hostLog("audio: sceAudioOutOutput failed, stopping");
            break;
        }
    }
    if (g_port >= 0) sceAudioOutReleasePort(g_port);
    g_port = -1;
    return 0;
}

Source buildSource(const std::vector<std::uint8_t>& data, int kind, int loops, int gain) {
    Source s;
    if (data.empty()) return s;
    s.gain = std::max(0, std::min(255, gain)) / 255.0;
    s.loopsLeft = loops == 0 ? 1 : loops;

    const bool riff = data.size() >= 12 && std::memcmp(data.data(), "RIFF", 4) == 0;
    if (riff || kind == 1) {
        if (loadWav(data, s)) {
            s.kind = Source::Wave;
            return s;
        }
        if (riff) {
            pop::hostLog("audio: unreadable WAV (" + std::to_string(data.size()) + " bytes)");
            return s;
        }
    }
    pophost::MidiSong song;
    std::string error;
    const bool ok = kind == 2 ? pophost::parseNokiaTone(data, song, error) : pophost::parseMidi(data, song, error);
    if (!ok) {
        pop::hostLog("audio: " + error);
        return s;
    }
    s.song = std::move(song);
    s.kind = Source::Song;
    resetSong(s);
    return s;
}

} // namespace

bool start() {
    if (g_running.load()) return true;
    pop::hostLog("audio: opening main port (48 kHz stereo, " + std::to_string(kBlock) + " frames)");
    g_mutex = sceKernelCreateMutex("pop_sot_audio", 0, 0, nullptr);
    if (g_mutex < 0) pop::hostLog("audio: sceKernelCreateMutex failed (" + hex(g_mutex) + ")");
    g_port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, kBlock, kRate, SCE_AUDIO_OUT_MODE_STEREO);
    if (g_port < 0) {
        pop::hostLog("audio: sceAudioOutOpenPort failed (" + hex(g_port) + ")");
        if (g_mutex >= 0) sceKernelDeleteMutex(g_mutex);
        g_mutex = -1;
        return false;
    }
    g_thread = sceKernelCreateThread("pop_sot_audio", audioThread, 0x10000100, 0x8000, 0, 0, nullptr);
    if (g_thread < 0) {
        pop::hostLog("audio: sceKernelCreateThread failed (" + hex(g_thread) + ")");
        sceAudioOutReleasePort(g_port);
        g_port = -1;
        if (g_mutex >= 0) sceKernelDeleteMutex(g_mutex);
        g_mutex = -1;
        return false;
    }
    g_running.store(true);
    const int started = sceKernelStartThread(g_thread, 0, nullptr);
    if (started < 0) {
        g_running.store(false);
        pop::hostLog("audio: sceKernelStartThread failed (" + hex(started) + ")");
        sceKernelDeleteThread(g_thread);
        g_thread = -1;
        sceAudioOutReleasePort(g_port);
        g_port = -1;
        if (g_mutex >= 0) sceKernelDeleteMutex(g_mutex);
        g_mutex = -1;
        return false;
    }
    pop::hostLog("audio: 48 kHz stereo port " + std::to_string(g_port) + " (" + hex(g_port) + "), mixer thread running");
    return true;
}

void shutdown() {
    if (!g_running.exchange(false)) return;
    if (g_thread >= 0) {
        sceKernelWaitThreadEnd(g_thread, nullptr, nullptr);
        sceKernelDeleteThread(g_thread);
        g_thread = -1;
    }
    // The mixer thread has ended, so nothing else can touch the source now.
    g_source = Source();
    g_playing.store(false);
    if (g_mutex >= 0) sceKernelDeleteMutex(g_mutex);
    g_mutex = -1;
}

void play(const std::vector<std::uint8_t>& data, int kind, int loops, int gain) {
    Source next = buildSource(data, kind, loops, gain);
    const bool started = next.kind != Source::Empty;
    {
        Lock lock;
        g_source = std::move(next);
        g_playing.store(started);
    }
}

void stop() {
    {
        Lock lock;
        // Fade the tail out; the source clears itself when the ramp reaches zero.
        if (g_source.kind != Source::Empty) g_source.fading = true;
    }
    g_playing.store(false);
}

bool playing() {
    return g_playing.load();
}

} // namespace vitaaudio
