# What the process does to protect itself and to leave a trace when it dies:
# refusing other programs' hook DLLs, and recording unhandled exceptions.
# QtCore only.
halo_add_library(halo_platform_process
    QT Core
    SOURCES
        ProcessHardening.cpp
        ProcessHardening.h
        SleepInhibitor.cpp
        SleepInhibitor.h
    INCLUDE_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..
)
