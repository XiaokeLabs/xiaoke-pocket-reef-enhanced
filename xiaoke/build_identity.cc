#include "build_identity.h"
#include "sdkconfig.h"

#ifndef XIAOKE_BUILD_BOARD
#error "Use the exact App build entry point to provide its board identity"
#endif
#ifndef XIAOKE_APP_ID
#error "App ID is required"
#endif
#ifndef XIAOKE_EXIT_GPIO
#error "The selected board must declare its exit GPIO"
#endif
#define XIAOKE_STRING_(value) #value
#define XIAOKE_STRING(value) XIAOKE_STRING_(value)
#if defined(CONFIG_SPIRAM) && CONFIG_SPIRAM
#if defined(CONFIG_SPIRAM_MODE_OCT) && CONFIG_SPIRAM_MODE_OCT
#define XIAOKE_MEMORY "oct"
#elif defined(CONFIG_SPIRAM_MODE_HEX) && CONFIG_SPIRAM_MODE_HEX
#define XIAOKE_MEMORY "hex"
#elif defined(CONFIG_SPIRAM_MODE_QUAD) && CONFIG_SPIRAM_MODE_QUAD
#define XIAOKE_MEMORY "quad"
#else
#error "Unsupported PSRAM mode"
#endif
#else
#define XIAOKE_MEMORY "none"
#endif

namespace {
// Referenced from App startup, so linker garbage collection cannot drop it.
const char identity[] =
    "XIAOKE_APP_IDENTITY_V1:"
    "{\"schema\":1,\"app\":\"" XIAOKE_APP_ID
    "\",\"board\":\"" XIAOKE_BUILD_BOARD "\",\"target\":\"" CONFIG_IDF_TARGET
    "\",\"flash\":\"" CONFIG_ESPTOOLPY_FLASHSIZE "\",\"psram\":\"" XIAOKE_MEMORY
    "\",\"exit_gpio\":" XIAOKE_STRING(XIAOKE_EXIT_GPIO) "}"
    "\0XIAOKE_REEF_ART_V1:community:" REEF_PERFORMERS_SHA256;
} // namespace
const char *xiaoke_build_identity() { return identity; }
