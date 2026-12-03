# What the process does to protect itself and to leave a trace when it dies:
# refusing other programs' hook DLLs, and recording unhandled exceptions.
# QtCore only.
halo_add_library(halo_platform_process
    QT Core
    SOURCES
        AudioSession.cpp
        AudioSession.h
        ProcessHardening.cpp
        ProcessHardening.h
        SleepInhibitor.cpp
        SleepInhibitor.h
    INCLUDE_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..
)
if(WIN32)
    target_link_libraries(halo_platform_process PRIVATE ole32 uuid)
endif()
