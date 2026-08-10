set(SOURCES HarmonyAVSession.cpp
            HarmonyFileAssociation.cpp
            HarmonyRuntime.cpp
            HarmonyStorageProvider.cpp
            PlatformHarmonyOS.cpp
            ../linux/CPUInfoLinux.cpp
            ../linux/GPUInfoLinux.cpp
            ../linux/MemUtils.cpp
            ../linux/SysfsPath.cpp)

set(HEADERS HarmonyAVSession.h
            HarmonyFileAssociation.h
            HarmonyRuntime.h
            HarmonyStorageProvider.h
            PlatformHarmonyOS.h)

core_add_library(platform_harmonyos)
