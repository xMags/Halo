# One Halo Preview per user session: the claim, and how a second launch hands
# over to the running one. QtCore and QtNetwork only.
halo_add_library(halo_platform_instance
    QT Core Network
    SOURCES
        Activation.cpp
        Activation.h
        InstanceGuard.cpp
        InstanceGuard.h
    INCLUDE_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..
)
