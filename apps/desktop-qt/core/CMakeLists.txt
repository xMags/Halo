# Everything that is not user interface or a platform call: QtCore and
# QtNetwork only.
halo_add_library(halo_core
    QT Core Network
    SOURCES
        async/Reply.h
        auth/LocalAuth.cpp
        auth/LocalAuth.h
        auth/ServerAddress.cpp
        auth/ServerAddress.h
        auth/SignInFailure.cpp
        auth/SignInFailure.h
        art/ArtworkUrl.cpp
        art/ArtworkUrl.h
        api/Codec.cpp
        api/Codec.h
        api/HaloClient.cpp
        api/HaloClient.h
        api/Json.cpp
        api/Json.h
        api/TokenProvider.h
        api/Types.h
        error/Error.cpp
        error/Error.h
        net/HttpTransport.cpp
        net/HttpTransport.h
        net/NetworkTransport.cpp
        net/NetworkTransport.h
        secrets/SecretStore.cpp
        secrets/SecretStore.h
        rules/ActionEntries.cpp
        rules/ActionEntries.h
)
# Built here so a break in the pinned dependency shows up at once; the secret
# store that uses it is part of this library.
target_link_libraries(halo_core PRIVATE qt6keychain)
