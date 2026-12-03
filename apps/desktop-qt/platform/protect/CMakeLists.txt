# The platform's way of sealing small secrets for this user (DPAPI on
# Windows). QtCore only; nothing above it needs to know the platform.
halo_add_library(halo_platform_protect
    QT Core
    SOURCES
        DataProtectorFactory.cpp
        DataProtectorFactory.h
        KeyringProtector.cpp
        KeyringProtector.h
    DEPENDS halo_core
    INCLUDE_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..
)
if(WIN32)
    target_sources(halo_platform_protect PRIVATE DpapiProtector.cpp DpapiProtector.h)
    target_link_libraries(halo_platform_protect PRIVATE Crypt32)
endif()
