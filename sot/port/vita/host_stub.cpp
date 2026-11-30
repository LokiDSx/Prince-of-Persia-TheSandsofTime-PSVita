// Minimal PS Vita host: just enough for pop_engine to link and to run its loop headless.
//
// This is scaffolding for the real Vita host, not a game front end. Resources and saves come from a
// directory on the memory card; settings, audio and everything the game only needs on screen are
// stubs. Replaced piece by piece by host_vita.cpp (display, input, audio, settings, JAR install).
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "host_util.h"
#include "midp.h"

namespace {

// Where the game's data and saves live on the card, matching the R&C Vita ports' ux0:data layout.
const char* kDataRoot = "ux0:data/PoPSOT";

bool readWholeFile(const std::string& path, std::vector<std::uint8_t>& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (size < 0) { std::fclose(f); return false; }
    out.resize(static_cast<std::size_t>(size));
    const std::size_t got = size ? std::fread(out.data(), 1, out.size(), f) : 0;
    std::fclose(f);
    out.resize(got);
    return got == static_cast<std::size_t>(size);
}

bool writeWholeFile(const std::string& path, const std::vector<std::uint8_t>& data) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const std::size_t put = data.empty() ? 0 : std::fwrite(data.data(), 1, data.size(), f);
    std::fclose(f);
    return put == data.size();
}

std::string join(const char* leaf) { return std::string(kDataRoot) + "/" + leaf; }

} // namespace

namespace pop {

bool hostReadResource(const std::string& name, std::vector<std::uint8_t>& out) {
    // The JAR's entries live under <root>/data (what the desktop host calls the extracted folder).
    return readWholeFile(join("data") + "/" + name, out);
}

void hostLog(const std::string& line) {
    std::fprintf(stdout, "%s\n", line.c_str());
    std::fflush(stdout);
}

// One record store: the game keeps a single save, so a flat folder of names is enough.
bool hostLoadSave(const std::string& name, std::vector<std::uint8_t>& out) {
    return readWholeFile(join("saves") + "/" + name, out);
}

bool hostStoreSave(const std::string& name, const std::vector<std::uint8_t>& data) {
    return writeWholeFile(join("saves") + "/" + name, data);
}

bool hostDeleteSave(const std::string& name) {
    return std::remove((join("saves") + "/" + name).c_str()) == 0;
}

// Audio: no sound yet. The MIDI/ringtone parsers in host_midi.cpp are portable; the sink is the
// Vita audio port, which comes with the real host.
void hostAudioStart(const std::vector<std::uint8_t>&, int, int, int) {}
void hostAudioStop() {}
bool hostAudioPlaying() { return false; }

// The in-game options menu (PortConfig/PORT MENU). No entries until the real settings exist.
int hostSettingCount(int) { return 0; }
std::string hostSettingName(int, int) { return {}; }
std::string hostSettingValue(int, int) { return {}; }
void hostSettingChange(int, int, int) {}
bool hostSettingCapturing() { return false; }
void hostSettingsClosed() {}

// The handset identity decides the game's keypad layout and CLDC/MIDP behaviour, so the answers are
// the same constants the desktop host uses (engine/host_util.h).
std::string hostAppProperty(const std::string& key) {
    if (key == "MIDlet-Version") return pophost::kMidletVersion;
    if (key == "MIDlet-Name") return pophost::kMidletName;
    if (key == "MIDlet-Vendor") return "Gameloft SA";
    return {};
}

std::string hostSystemProperty(const std::string& key) {
    if (key == "microedition.platform") return pophost::kPlatform;
    if (key == "microedition.configuration") return "CLDC-1.0";
    if (key == "microedition.profiles") return "MIDP-1.0";
    if (key == "microedition.locale") return "en";
    return {};
}

} // namespace pop
