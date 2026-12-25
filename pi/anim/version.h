// Firmware-Version des Wuerfels (Pi-Software). Wird im Start-Logo gezeigt, in /api/state gemeldet und vom
// Firmware-Update (cube-update.sh) aus anim/version.cpp gelesen. Aendern: nur anim/version.cpp.
#pragma once

namespace cube {

extern const char *const kVersion;  // "HAUPT.NEBEN", z. B. "1.0" (hoechstens 4 Zeichen, damit es im Start-Logo lesbar bleibt)

}  // namespace cube
