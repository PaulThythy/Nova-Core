#ifndef ENTRYPOINT_H
#define ENTRYPOINT_H
#include "Core/Application.h"
#include "Core/Platform.h"

#if defined(NOVA_WINDOWS) || defined(NOVA_LINUX) || defined(NOVA_MACOS)

namespace Nova::Core::Detail {

    inline int Main(int argc, char** argv)
    {
        // nullptr: the application refused to start (e.g. missing game data), already reported.
        Application* app = CreateApplication({ argc, argv });
        if (!app)
            return 1;
        app->Run();
        delete app;
        return 0;
    }

} // namespace Nova::Core::Detail

// Dist on Windows: GUI subsystem entry (no console window).
// Other desktop platforms / configs: standard console-capable main.
#if defined(NOVA_WINDOWS) && defined(NOVA_DIST)

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

int APIENTRY WinMain(HINSTANCE, HINSTANCE, LPSTR, int)
{
    // MSVC / clang-cl CRT exposes the process command line as __argc / __argv.
    return Nova::Core::Detail::Main(__argc, __argv);
}

#else

int main(int argc, char** argv)
{
    return Nova::Core::Detail::Main(argc, argv);
}

#endif // NOVA_WINDOWS && NOVA_DIST

#endif // NOVA_WINDOWS || NOVA_LINUX || NOVA_MACOS

#endif // ENTRYPOINT_H