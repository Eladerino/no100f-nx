#pragma once

// The console's own state, for the Switch settings board (switch/runtime/console_status_horizon.cpp). Switch only.
namespace ConsoleStatus {
// Docked on a TV (true), or handheld / tabletop (false).
bool Docked();
// Asks Horizon to start the game again once it has quit (appletRestartProgram, the updater's proven route). The caller
// then quits the way Quit Game does. False when Horizon refuses, e.g. for a homebrew that isn't running as a title.
bool RequestRestart();
} // namespace ConsoleStatus
