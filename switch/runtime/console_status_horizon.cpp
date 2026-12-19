// ConsoleStatus (wiicompiled/runtime/include/console_status.h) over libnx, kept out of settings_overlay.cpp so
// <switch.h>'s names stay out of the overlay's translation unit.
#include "console_status.h"

#include <switch.h>

#include <cstdio>

namespace ConsoleStatus {

bool Docked() { return appletGetOperationMode() == AppletOperationMode_Console; }

bool RequestRestart() {
    // No launch buffer: the same call the updater restarts with (updater_horizon.cpp, proven on hardware Dec 1).
    const Result rc = appletRestartProgram(NULL, 0);
    std::fprintf(stderr, "[settings] restart requested: appletRestartProgram rc 0x%x\n", rc);
    return R_SUCCEEDED(rc);
}

} // namespace ConsoleStatus
