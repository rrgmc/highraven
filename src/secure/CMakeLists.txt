# What makes the connection to a collector safe (docs/protocol.md, "Pairing"): the collector's key,
# the client that checks it, pairing, and tokens. Never Qt Gui or Widgets.
highraven_add_library(highraven_secure
    CollectorIdentity.cpp CollectorIdentity.h
    CollectorPairing.cpp CollectorPairing.h
    Der.cpp Der.h
    Fingerprint.cpp Fingerprint.h
    Hex.cpp Hex.h
    LocalPairing.cpp LocalPairing.h
    MachinePairer.cpp MachinePairer.h
    MachinePairing.cpp MachinePairing.h
    OwnerClient.cpp OwnerClient.h
    PairingLink.cpp PairingLink.h
    PairingNumber.cpp PairingNumber.h
    PinnedClient.cpp PinnedClient.h
    PrivateStore.cpp PrivateStore.h
    RsaKey.h
    SecureRandom.h
    ShownName.cpp ShownName.h
    StoredKey.h
    Tls.cpp Tls.h
    Tokens.cpp Tokens.h)
target_link_libraries(highraven_secure PUBLIC highraven_platform_core Qt6::Core Qt6::Network)

if(WIN32)
    target_sources(highraven_secure PRIVATE
        RsaKey_windows.cpp SecureRandom_windows.cpp StoredKey_windows.cpp)
    target_link_libraries(highraven_secure PRIVATE Bcrypt Ncrypt)
else()
    target_sources(highraven_secure PRIVATE SecureRandom_posix.cpp StoredKey_other.cpp)
    if(APPLE)
        target_sources(highraven_secure PRIVATE RsaKey_mac.cpp)
        target_link_libraries(highraven_secure PRIVATE
            "-framework CoreFoundation" "-framework Security")
    else()
        # Qt loads the same library for HTTPS, so every package holds it anyway.
        find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
        target_sources(highraven_secure PRIVATE RsaKey_linux.cpp)
        target_link_libraries(highraven_secure PRIVATE OpenSSL::Crypto)
    endif()
endif()
