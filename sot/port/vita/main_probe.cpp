// Headless probe for the PS Vita build: starts the translated game, runs a few dozen iterations and
// prints what it reached. It is the Vita counterpart of engine_check.exe's data-free smoke test and
// proves the engine links and runs on the console; rendering, input and audio come with the real host.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "engine_api.h"

int main(int argc, char** argv) {
    int ticks = 60;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--ticks") == 0 && i + 1 < argc) ticks = std::atoi(argv[++i]);
    }
    popapi::Options options;
    options.screenWidth = popapi::kBaseWidth;
    popapi::configure(options);
    popapi::start(1, true);
    for (int t = 0; t < ticks && !popapi::finished(); ++t) popapi::tick();
    const popapi::Frame frame = popapi::frame();
    std::printf("ticks=%d state=%d level=%d gameplay=%d context=%d hash=%016llx frame=%dx%d\n", ticks,
                popapi::gameState(), popapi::levelIndex(), popapi::inGameplay() ? 1 : 0,
                popapi::inputContext(), static_cast<unsigned long long>(popapi::stateHash()),
                frame.width, frame.height);
    popapi::shutdown();
    return 0;
}
