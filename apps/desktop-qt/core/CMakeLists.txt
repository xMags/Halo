# Everything that is not user interface or a platform call: QtCore and
# QtNetwork only.
halo_add_library(halo_core
    QT Core Network
    SOURCES
        art/ArtworkUrl.cpp
        art/ArtworkUrl.h
        error/Error.cpp
        error/Error.h
)
# Built here so a break in the pinned dependency shows up at once; the secret
# store that uses it is part of this library.
target_link_libraries(halo_core PRIVATE qt6keychain)
