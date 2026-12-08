#ifndef API_H
#define API_H

#if defined(_WIN32) || defined(__CYGWIN__)
    #if defined(NOVA_BUILD_SHARED)
        #if defined(NOVA_CORE_EXPORTS)
            #define NOVA_API __declspec(dllexport)
        #else
            #define NOVA_API __declspec(dllimport)
        #endif
    #else
        #define NOVA_API
    #endif
#else
    #if defined(NOVA_BUILD_SHARED)
        #define NOVA_API __attribute__((visibility("default")))
    #else
        #define NOVA_API
    #endif
#endif

#endif // API_H