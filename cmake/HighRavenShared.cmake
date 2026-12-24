# personal-ai-shared (https://github.com/RangelReale/personal-ai-shared), the modules that the author's
# apps share: only shared::update_check, which reads the update.json of the latest release
# (docs/design.md, "Updates"). It needs Qt Core and Network, and is linked into the UI alone.

include(FetchContent)

set(PAS_BUILD_UPDATE_CHECK ON)
FetchContent_Declare(personal_ai_shared
    URL https://github.com/RangelReale/personal-ai-shared/archive/refs/tags/v0.3.0.tar.gz
    URL_HASH SHA256=88984f388f58e77a342d11e444414d4a525b599a0d58102a9ec9b971dd564527
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR cpp
    SYSTEM) # its headers never trip our warnings, which are errors
FetchContent_MakeAvailable(personal_ai_shared)
