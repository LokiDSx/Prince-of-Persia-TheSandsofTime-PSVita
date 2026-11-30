// PS Vita audio: the engine plays one source at a time, as the phones the game was made for did, so
// the host keeps a single active source. A mixing thread renders WAV samples or a software-
// synthesized ringing tone / MIDI song and feeds the main SceAudioOut port.
#pragma once
#include <cstdint>
#include <vector>

namespace vitaaudio {

// Opens the main output port (48 kHz stereo) and starts the mixing thread. False if the port cannot
// be opened; the game then runs silently but still ticks.
bool start();
void shutdown();

// Kinds match midp.h's AudioKind: a Standard MIDI file, a RIFF WAV, or a Nokia ringing tone.
// loops: -1 plays forever, otherwise the number of plays. gain: 0..255, the source's own volume.
void play(const std::vector<std::uint8_t>& data, int kind, int loops, int gain);
void stop();
bool playing();

} // namespace vitaaudio
