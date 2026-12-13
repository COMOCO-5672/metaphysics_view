#include "../../core/Application.h"

#include <cstdlib>
#include <iostream>
#include <string>

int main(int argc, char **argv)
{
    Metaphysics::ApplicationOptions options;

    for (int i = 1; i < argc; ++i) {
        const std::string arg(argv[i]);
        if (arg == "--model" && i + 1 < argc) {
            options.initialModelPath = argv[++i];
        }
        else if (arg == "--hdri" && i + 1 < argc) {
            options.initialHdriPath = argv[++i];
        }
        else if (arg == "--screenshot" && i + 1 < argc) {
            options.screenshotPath = argv[++i];
        }
        else if (arg == "--preset" && i + 1 < argc) {
            options.lightingPreset = argv[++i];
        }
        else if (arg == "--frames" && i + 1 < argc) {
            options.maxFrames = std::atoi(argv[++i]);
        }
        else if (arg == "--width" && i + 1 < argc) {
            options.windowWidth = std::atoi(argv[++i]);
        }
        else if (arg == "--height" && i + 1 < argc) {
            options.windowHeight = std::atoi(argv[++i]);
        }
    }

    Metaphysics::Application app;
    if (!app.Init(options)) {
        std::cerr << "Failed to initialize Metaphysics 3D Studio!" << std::endl;
        return -1;
    }

    app.Run();
    app.Shutdown();
    return 0;
}
