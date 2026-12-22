# QR codes, as squares and as text for a terminal (docs/protocol.md, "The pairing link"). Qt Core
# only.
#
# nayuki/ is the C++ part of https://github.com/nayuki/QR-Code-generator, unchanged: version 1.8.0,
# commit 720f62bddb7226106071d4728c292cb1df519ceb. License: licenses/qrcodegen.txt. SHA-256:
#   qrcodegen.cpp 1f3b3fcdac6954c32cf583ccd02ec9b5901f756a38c461acedc70be4a77d3757
#   qrcodegen.hpp b779c3b156cf7a57ce789d6fee4fc991ccc2913774d26c909d22bb8f26b2a793
# It is copied, not fetched as ecapplog-cpp is: two files out of a repository of seven languages,
# with no CMake files of its own. It gets none of our warnings.
add_library(highraven_qrcodegen STATIC nayuki/qrcodegen.cpp nayuki/qrcodegen.hpp)
target_include_directories(highraven_qrcodegen SYSTEM PUBLIC nayuki)
set_target_properties(highraven_qrcodegen PROPERTIES AUTOMOC OFF)
highraven_harden(highraven_qrcodegen)

highraven_add_library(highraven_qrcode QrCode.cpp QrCode.h)
target_link_libraries(highraven_qrcode PUBLIC Qt6::Core PRIVATE highraven_qrcodegen)
