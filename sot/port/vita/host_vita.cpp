// PS Vita host: vita2d presents the engine's ARGB frame on the 960x544 screen, Vita input maps to the
// Nokia key codes the game reads, sound comes from audio_vita.cpp (SceAudioOut), and the game's data
// is taken from a JAR copied to ux0:data/PoPSOT.
//
// Nothing of the game ships in the VPK: the JAR (or an extracted data/ folder) lives on the card,
// next to saves/, which is the same layout the desktop port uses.
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/io/dirent.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <vita2d.h>

#include "audio_vita.h"
#include "engine_api.h"
#include "font_atlas.h"
#include "host_util.h"
#include "midp.h"

namespace {

constexpr const char* kRoot = "ux0:data/PoPSOT";
constexpr const char* kLogPath = "ux0:data/PoPSOT/pop.log";
constexpr int kScreenW = 960, kScreenH = 544;
// The panel is 960x544; the game's 208-line image wants 367 columns to fill it exactly. 366 is what
// the desktop port's widthForClient() picks for this aspect, so the world view matches it.
constexpr int kLogicalW = 366;

// ---------------------------------------------------------------- files

bool readFile(const std::string& path, std::vector<std::uint8_t>& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (size < 0) {
        std::fclose(f);
        return false;
    }
    out.resize(static_cast<std::size_t>(size));
    const std::size_t got = size ? std::fread(out.data(), 1, out.size(), f) : 0;
    std::fclose(f);
    out.resize(got);
    return got == static_cast<std::size_t>(size);
}

bool writeFile(const std::string& path, const std::vector<std::uint8_t>& data) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const std::size_t put = data.empty() ? 0 : std::fwrite(data.data(), 1, data.size(), f);
    std::fclose(f);
    return put == data.size();
}

bool dirExists(const std::string& path) {
    const SceUID d = sceIoDopen(path.c_str());
    if (d < 0) return false;
    sceIoDclose(d);
    return true;
}

void ensureDirs() {
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(kRoot, 0777);
    sceIoMkdir((std::string(kRoot) + "/saves").c_str(), 0777);
}

bool endsWithCi(const std::string& s, const char* suffix) {
    const std::size_t n = std::strlen(suffix);
    if (s.size() < n) return false;
    for (std::size_t i = 0; i < n; ++i)
        if (std::tolower(static_cast<unsigned char>(s[s.size() - n + i])) != suffix[i]) return false;
    return true;
}

std::string findJar() {
    const SceUID d = sceIoDopen(kRoot);
    if (d < 0) return {};
    std::string found;
    SceIoDirent ent;
    std::memset(&ent, 0, sizeof(ent));
    while (sceIoDread(d, &ent) > 0) {
        const std::string name(ent.d_name);
        if (endsWithCi(name, ".jar")) {
            found = std::string(kRoot) + "/" + name;
            break;
        }
        std::memset(&ent, 0, sizeof(ent));
    }
    sceIoDclose(d);
    return found;
}

// The JAR's entries, inflated once at startup; empty when the game runs from an extracted folder.
std::map<std::string, std::vector<std::uint8_t>> g_jar;
std::string g_dataError;

bool loadGameData() {
    const std::string jar = findJar();
    if (!jar.empty()) {
        std::vector<std::uint8_t> bytes;
        if (!readFile(jar, bytes)) {
            g_dataError = "cannot read " + jar;
            return false;
        }
        const std::string sha = pophost::sha256Hex(bytes);
        pop::hostLog("jar " + jar + " (" + std::to_string(bytes.size()) + " bytes) sha256 " + sha);
        if (sha != pophost::kExpectedJarSha256) pop::hostLog("warning: this is not the JAR the port was built for");
        std::vector<pophost::ZipEntry> entries;
        std::string error;
        if (!pophost::readZip(bytes, entries, error)) {
            g_dataError = "JAR is not a readable archive: " + error;
            return false;
        }
        for (auto& entry : entries) g_jar.emplace(entry.name, std::move(entry.data));
        pop::hostLog("loaded " + std::to_string(g_jar.size()) + " resources from the JAR");
        return true;
    }
    if (dirExists(std::string(kRoot) + "/data")) return true;
    g_dataError = "no .jar in ux0:data/PoPSOT and no data folder";
    return false;
}

// ---------------------------------------------------------------- text on a 176x208 buffer

int atlasTextWidth(const char* s, int px) {
    const popatlas::Face* f = popatlas::face(px, 0);
    if (!f) return 0;
    int w = 0;
    for (const char* p = s; *p; ++p) w += f->advance[static_cast<unsigned char>(*p)];
    return w;
}

void atlasText(std::uint32_t* pixels, int width, int height, int x, int y, const char* s, std::uint32_t color, int px) {
    const popatlas::Face* f = popatlas::face(px, 0);
    if (!f) return;
    int pen = x;
    for (const char* p = s; *p; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        int cw = 0, stride = 0;
        const unsigned char* bits = nullptr;
        if (popatlas::glyph(*f, c, cw, bits, stride)) {
            for (int gy = 0; gy < f->height; ++gy) {
                const int py = y + gy;
                if (py < 0 || py >= height) continue;
                for (int gx = 0; gx < cw; ++gx) {
                    const int pxX = pen + gx;
                    if (pxX < 0 || pxX >= width) continue;
                    if (bits[static_cast<std::size_t>(gy) * stride + (gx >> 3)] & (0x80u >> (gx & 7)))
                        pixels[static_cast<std::size_t>(py) * width + pxX] = color;
                }
            }
        }
        pen += f->advance[c];
    }
}

// ---------------------------------------------------------------- presentation

struct Presenter {
    vita2d_texture* texture = nullptr;
    int width = 0, height = 0;

    ~Presenter() {
        if (texture) vita2d_free_texture(texture);
    }

    bool upload(const popapi::Frame& frame) {
        if (!frame.pixels || frame.width <= 0 || frame.height <= 0) return false;
        if (!texture || width != frame.width || height != frame.height) {
            if (texture) vita2d_free_texture(texture);
            texture = vita2d_create_empty_texture_format(static_cast<unsigned>(frame.width), static_cast<unsigned>(frame.height),
                                                         SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR);
            if (!texture) return false;
            vita2d_texture_set_filters(texture, SCE_GXM_TEXTURE_FILTER_POINT, SCE_GXM_TEXTURE_FILTER_LINEAR);
            width = frame.width;
            height = frame.height;
        }
        auto* dst = static_cast<std::uint32_t*>(vita2d_texture_get_datap(texture));
        unsigned pitchBytes = vita2d_texture_get_stride(texture);
        if (pitchBytes < static_cast<unsigned>(width) * 4) pitchBytes = static_cast<unsigned>(width) * 4;
        const unsigned pitch = pitchBytes / 4;
        for (int y = 0; y < height; ++y) {
            const std::uint32_t* src = frame.pixels + static_cast<std::size_t>(y) * width;
            std::uint32_t* row = dst + static_cast<std::size_t>(y) * pitch;
            for (int x = 0; x < width; ++x) {
                // 0xAARRGGBB (engine) -> 0xAABBGGRR (vita2d's RGBA8 byte order, R lowest).
                const std::uint32_t p = src[x];
                row[x] = (p & 0xff00ff00u) | ((p & 0x00ff0000u) >> 16) | ((p & 0x000000ffu) << 16);
            }
        }
        return true;
    }

    void draw() const {
        if (!texture) return;
        const float sx = static_cast<float>(kScreenW) / width;
        const float sy = static_cast<float>(kScreenH) / height;
        vita2d_draw_texture_part_scale(texture, 0.0f, 0.0f, 0.0f, 0.0f, static_cast<float>(width),
                                       static_cast<float>(height), sx, sy);
    }
};

void present(const popapi::Frame& frame, Presenter& presenter) {
    vita2d_start_drawing();
    vita2d_clear_screen();
    if (presenter.upload(frame)) presenter.draw();
    vita2d_end_drawing();
    vita2d_swap_buffers();
}

void showMessage(const std::vector<std::string>& lines, Presenter& presenter) {
    std::vector<std::uint32_t> buffer(static_cast<std::size_t>(kLogicalW) * popapi::kBaseHeight, 0xff000000u);
    int y = 64;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const int px = i == 0 ? 16 : 12;
        const int w = atlasTextWidth(lines[i].c_str(), px);
        atlasText(buffer.data(), kLogicalW, popapi::kBaseHeight, (kLogicalW - w) / 2, y, lines[i].c_str(), 0xffffffffu, px);
        y += i == 0 ? 24 : 16;
    }
    popapi::Frame frame;
    frame.pixels = buffer.data();
    frame.width = kLogicalW;
    frame.height = popapi::kBaseHeight;
    for (;;) {
        SceCtrlData pad;
        std::memset(&pad, 0, sizeof(pad));
        sceCtrlPeekBufferPositive(0, &pad, 1);
        present(frame, presenter); // vita2d_swap_buffers waits for vblank
        if (pad.buttons & SCE_CTRL_CROSS) return;
    }
}

// ---------------------------------------------------------------- input

const int kDirections[4] = {popapi::KeyUp, popapi::KeyDown, popapi::KeyLeft, popapi::KeyRight};
unsigned g_directionMask = 0;

// Cross has two meanings, like FIRE on the desktop host: in play it jumps (the game's Up key),
// in menus and prompts it confirms. Everything else keeps one Nokia key.
enum ActionSlot { ActJump, ActAttack, ActStar, ActPound, ActSoftLeft, ActSoftRight, ActKey0, ActCount };
struct HeldKey {
    bool down = false;
    int code = 0;
};
HeldKey g_actions[ActCount];

unsigned directionMask(const SceCtrlData& pad) {
    unsigned m = 0;
    if (pad.buttons & SCE_CTRL_UP) m |= 1u << 0;
    if (pad.buttons & SCE_CTRL_DOWN) m |= 1u << 1;
    if (pad.buttons & SCE_CTRL_LEFT) m |= 1u << 2;
    if (pad.buttons & SCE_CTRL_RIGHT) m |= 1u << 3;
    if (pad.lx < 64) m |= 1u << 2;
    if (pad.lx > 192) m |= 1u << 3;
    if (pad.ly < 64) m |= 1u << 0;
    if (pad.ly > 192) m |= 1u << 1;
    return m;
}

unsigned actionMask(const SceCtrlData& pad) {
    unsigned m = 0;
    if (pad.buttons & (SCE_CTRL_CROSS | SCE_CTRL_CIRCLE)) m |= 1u << ActJump;
    if (pad.buttons & SCE_CTRL_SQUARE) m |= 1u << ActAttack;
    if (pad.buttons & SCE_CTRL_TRIANGLE) m |= 1u << ActStar;
    if (pad.buttons & SCE_CTRL_SELECT) m |= 1u << ActPound;
    if (pad.buttons & SCE_CTRL_LTRIGGER) m |= 1u << ActSoftLeft;
    if (pad.buttons & SCE_CTRL_RTRIGGER) m |= 1u << ActSoftRight;
    if (pad.buttons & SCE_CTRL_START) m |= 1u << ActKey0;
    return m;
}

int codeForSlot(int slot, bool gameplay) {
    switch (slot) {
        case ActJump: return gameplay ? popapi::KeyUp : popapi::KeyFire;
        case ActAttack: return popapi::KeyFire;
        case ActStar: return popapi::KeyStar;
        case ActPound: return popapi::KeyPound;
        case ActSoftLeft: return popapi::KeySoftLeft;
        case ActSoftRight: return popapi::KeySoftRight;
        default: return popapi::Key0;
    }
}

void updateKeyMask(unsigned mask, unsigned& previous, const int* keys, int count) {
    if (mask == previous) return;
    for (int i = 0; i < count; ++i) {
        const unsigned bit = 1u << i;
        if ((previous & bit) && !(mask & bit)) popapi::keyReleased(keys[i]);
        if (!(previous & bit) && (mask & bit)) popapi::keyPressed(keys[i]);
    }
    previous = mask;
}

// A held button whose meaning changes with the screen (Cross) is released and re-sent as its new
// key, so the game never sees a key it is not expecting between frames.
void updateActions(const SceCtrlData& pad) {
    const unsigned mask = actionMask(pad);
    const bool gameplay = popapi::inputContext() == 1;
    for (int i = 0; i < ActCount; ++i) {
        const int code = codeForSlot(i, gameplay);
        const bool wanted = (mask >> i) & 1u;
        HeldKey& held = g_actions[i];
        if (held.down && (!wanted || held.code != code)) {
            popapi::keyReleased(held.code);
            held.down = false;
        }
        if (wanted && !held.down) {
            popapi::keyPressed(code);
            held.down = true;
            held.code = code;
        }
    }
}
void releaseAllKeys() {
    updateKeyMask(0, g_directionMask, kDirections, 4);
    for (HeldKey& held : g_actions) {
        if (!held.down) continue;
        popapi::keyReleased(held.code);
        held.down = false;
    }
}

} // namespace

namespace pop {

// ---------------------------------------------------------------- host hooks (midp.h)

bool hostReadResource(const std::string& name, std::vector<std::uint8_t>& out) {
    if (!g_jar.empty()) {
        auto it = g_jar.find(name);
        if (it == g_jar.end()) return false;
        out = it->second;
        return true;
    }
    return readFile(std::string(kRoot) + "/data/" + name, out);
}

void hostLog(const std::string& line) {
    FILE* f = std::fopen(kLogPath, "a");
    if (!f) return;
    std::fprintf(f, "%s\n", line.c_str());
    std::fclose(f);
}

bool hostLoadSave(const std::string& name, std::vector<std::uint8_t>& out) {
    return readFile(std::string(kRoot) + "/saves/" + name, out);
}

bool hostStoreSave(const std::string& name, const std::vector<std::uint8_t>& data) {
    return writeFile(std::string(kRoot) + "/saves/" + name, data);
}

bool hostDeleteSave(const std::string& name) {
    return std::remove((std::string(kRoot) + "/saves/" + name).c_str()) == 0;
}

// Sound effects, tones and music play through SceAudioOut; the game's Sound: On/Off setting is
// enforced by the engine (Game.m_a_II / Game.o), which needs hostAudioPlaying() to be accurate and
// calls hostAudioStop() when the setting is turned off.
void hostAudioStart(const std::vector<std::uint8_t>& data, int kind, int loops, int gain) {
    vitaaudio::play(data, kind, loops, gain);
}
void hostAudioStop() { vitaaudio::stop(); }
bool hostAudioPlaying() { return vitaaudio::playing(); }

// The in-game OPTIONS screen has no Vita entries yet.
int hostSettingCount(int) { return 0; }
std::string hostSettingName(int, int) { return {}; }
std::string hostSettingValue(int, int) { return {}; }
void hostSettingChange(int, int, int) {}
bool hostSettingCapturing() { return false; }
void hostSettingsClosed() {}

// The handset identity decides the game's keypad layout and CLDC/MIDP behaviour.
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

int main() {
    ensureDirs();
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    if (vita2d_init() < 0) return 1;
    vita2d_set_clear_color(RGBA8(0, 0, 0, 255));
    Presenter presenter;

    if (!loadGameData()) {
        pop::hostLog("cannot start: " + g_dataError);
        showMessage({"Prince of Persia SoT", "Game data not found.", "Copy the game JAR to", "ux0:data/PoPSOT/", "then start again."},
                    presenter);
        vita2d_wait_rendering_done();
        vita2d_fini();
        sceKernelExitProcess(1);
        return 1;
    }

    vitaaudio::start();

    popapi::Options options;
    options.screenWidth = kLogicalW; // wide 16:9 view: the level shows the area the PC port shows
    popapi::configure(options);
    popapi::start(1, true);

    double pending = 0.0;
    double step = popapi::tickSeconds();
    std::uint64_t last = sceKernelGetProcessTimeWide();
    bool quitCombo = false;
    while (!popapi::finished()) {
        SceCtrlData pad;
        std::memset(&pad, 0, sizeof(pad));
        sceCtrlPeekBufferPositive(0, &pad, 1);
        if ((pad.buttons & SCE_CTRL_SELECT) && (pad.buttons & SCE_CTRL_START)) quitCombo = true;
        updateKeyMask(directionMask(pad), g_directionMask, kDirections, 4);
        updateActions(pad);

        const std::uint64_t now = sceKernelGetProcessTimeWide();
        pending += static_cast<double>(now - last) / 1000000.0;
        last = now;
        step = popapi::tickSeconds();
        for (int catchUp = 0; pending >= step && catchUp < 4; ++catchUp) {
            popapi::tick();
            pending -= step;
            if (popapi::finished()) break;
        }
        if (pending > step * 4) pending = 0.0; // a stall (JAR read, first level) must not fast-forward
        present(popapi::frame(), presenter);
        if (quitCombo) break;
    }

    releaseAllKeys();
    popapi::shutdown();
    vitaaudio::shutdown();
    vita2d_wait_rendering_done();
    vita2d_fini();
    sceKernelExitProcess(0);
    return 0;
}
