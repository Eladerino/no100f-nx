// The Switch backend for the built-in updater (wiicompiled/runtime/include/updater.h),
// over the shared cross-port self-updater core (switch/source/self_updater.{h,cpp},
// design: ~/workspace/spm-updater-2026-11-05/DESIGN.md). Structure follows SPM main's
// glue (switch/runtime/updater_horizon.cpp, 209 lines); the restart is the chain-load
// Brandon chose for this port (call 4, Nov 30): envSetNextLoad + ExitForAuroraWindowClose,
// in the form SPM's claude/forcestock branch carried before main moved to
// appletRestartProgram (which main adopted because the chain-load crashed the Sphaira
// forwarder's in-process reload; no100f launches by title takeover, not through a
// forwarder, so the forwarder reason does not apply here -- the chain-load probe in
// the tap loop, spec step 5, is what proves this path on no100f before any real
// update exists). Current() reports the baked version, so the F10 settings bar's
// Update page appears, and the page's buttons drive the core. Everything is
// menu-triggered (Brandon's locked rule): Start() only stores the core's config --
// no check, no thread, no sockets at boot. Sockets, the download and the staged
// apply all happen inside the core, on its worker, only after a tap.
// Merge-never-replace is the core's rule table below: UserData/ and game/ are Deny,
// everything else in the release zip Overwrites, NRO last (core-side).

#include "updater.h"

#include "aurora_events.h"  // ExitForAuroraWindowClose(): the clean shutdown route
#include "self_updater.h"

#include <switch.h>  // envHasNextLoad / envSetNextLoad (libnx runtime/env.h)

#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>

#ifndef FW_BAKED_VERSION
#define FW_BAKED_VERSION ""
#endif
// CMake passes FW_BAKED_VERSION as a bare token (0.0.1); stringize it in two steps
// so the macro expands before it is quoted.
#define FW_UPD_STR_(x) #x
#define FW_UPD_STR(x) FW_UPD_STR_(x)

namespace Updater {
namespace {

// The runtime root, in the exact form fw_switch_init.cpp exports it as
// WIICOMPILED_RUNTIME_DIR (kRoot, no "sdmc:" prefix: fsdevMountSdmc makes the SD card
// the default device). Read once at Start(); the strings live in statics because the
// core keeps the Config's pointers.
const std::string& InstallRoot() {
    static const std::string root = [] {
        const char* env = std::getenv("WIICOMPILED_RUNTIME_DIR");
        return std::string(env != nullptr && env[0] != '\0' ? env : "/switch/no100f-nx");
    }();
    return root;
}

const std::string& CaCertPath() {
    static const std::string path = InstallRoot() + "/cacert.pem";
    return path;
}

// The chain-load target, in hbmenu's convention (full sdmc: path; the path form was
// proven by SPM's hardware probe, not by argument).
std::string NextLoadPath() { return "sdmc:" + InstallRoot() + "/no100f-nx.nro"; }

// Brandon's locked rule, no exceptions (DESIGN.md §3): the updater may never write
// UserData/ (saves, settings, caches, logs) or game/ (the player's own dump).
const selfupd::FileRule kFileRules[] = {
    {"UserData/", selfupd::RuleMode::Deny},
    {"game/", selfupd::RuleMode::Deny},
};

// The restart offer. The chain-load fires ONLY when the player accepted the offer
// (Update tap at ReadyToApply sets g_restartRequested). Without an accepted restart
// the applied update simply waits: the player relaunches by hand, or taps Update
// again to restart now.
bool g_restartRequested = false;  // the player accepted the offer (Update tap at ReadyToApply)
bool g_chainLoadFired = false;    // the chain-load + shutdown already attempted for this apply
bool g_manualLogged = false;      // the applied-without-restart line, logged once

// Post-apply observation, polled from GetState()/Install() on the menu's own cadence
// (the bar polls GetState() every present; this is one atomic snapshot read plus,
// once, the shutdown). Never blocks, never runs on the core's worker.
void ObserveApplied() {
    if (!selfupd::applied()) return;
    if (!g_restartRequested) {
        if (!g_manualLogged) {
            g_manualLogged = true;
            std::fprintf(stderr, "[updater] update applied; restart the game manually or tap Update to restart now\n");
        }
        return;
    }
    if (g_chainLoadFired) return;
    g_chainLoadFired = true;
    if (!envHasNextLoad()) {
        // Launched outside hbloader: the apply still completed; there is no next-load
        // buffer to chain through, so the player restarts the game by hand. The row
        // keeps reading "restart to apply" (GetState stays ReadyToApply), which is
        // exactly that instruction.
        std::fprintf(stderr, "[updater] update applied; no next-load buffer, restart the game manually\n");
        return;
    }
    const std::string path = NextLoadPath();
    // argv is the path itself as the SINGLE token: the runtime throws on argc != 1.
    // Nothing else, ever.
    const Result rc = envSetNextLoad(path.c_str(), path.c_str());
    if (R_FAILED(rc)) {
        std::fprintf(stderr, "[updater] envSetNextLoad failed (rc 0x%x); staying in game, tap Update to retry\n", rc);
        g_chainLoadFired = false;
        g_restartRequested = false;
        return;
    }
    std::fprintf(stderr, "[updater] update applied; chain-loading %s\n", path.c_str());
    std::fflush(stderr);
    // The process's normal clean shutdown, the same route the guest-OS exit paths use:
    // it ends the process through libnx's exit, which runs userAppExit() (debug server
    // stop, guest window unmap, socket exit) before hbloader loads the target above.
    ExitForAuroraWindowClose();
}

} // namespace

void Start() {
    // init() only: stores the config in the core. No check, no thread, no sockets --
    // Brandon's menu-triggered-only rule overrides the desktop updater's boot check,
    // so the existing call site in InitializeRuntimeSettings() stays and stays inert.
    static std::once_flag once;
    std::call_once(once, [] {
        selfupd::Config cfg{};
        cfg.repo = "Eladerino/no100f-nx";
        cfg.app_id = "no100f-nx";
        cfg.user_agent = "no100f-nx-updater/1.0 (+https://github.com/Eladerino/no100f-nx)";
        cfg.endpoint = selfupd::Endpoint::List;
        cfg.asset_match = selfupd::AssetMatch::PrefixZip;
        cfg.asset_template = nullptr;
        cfg.baked_version = FW_UPD_STR(FW_BAKED_VERSION);
        cfg.compare = selfupd::compare_semver_prerelease;
        cfg.channel = nullptr;
        cfg.install_root = InstallRoot().c_str();
        cfg.zip_prefix = "switch/no100f-nx/";
        cfg.nro_name = "no100f-nx.nro";
        cfg.file_rules = kFileRules;
        cfg.file_rule_count = sizeof(kFileRules) / sizeof(kFileRules[0]);
        cfg.default_mode = selfupd::RuleMode::Overwrite;
        cfg.cacert_path = CaCertPath().c_str();
        cfg.auto_download = true;  // a check that finds a release chains into its download
        selfupd::init(cfg);
    });
}

State GetState() {
    const selfupd::Status st = selfupd::status();
    switch (st.state) {
    case selfupd::State::Checking: return State::Checking;
    case selfupd::State::UpToDate: return State::UpToDate;
    case selfupd::State::Available: return State::Available;
    case selfupd::State::Downloading: return State::Downloading;
    case selfupd::State::Verifying: return State::Verifying;
    case selfupd::State::Applying: return State::Applying;
    case selfupd::State::Failed: return State::Failed;
    case selfupd::State::ReadyToApply:
        // The core reports a completed apply as ReadyToApply + applied(); observing it
        // here is what fires the chain-load, once. Before completion this is the
        // staged-and-validated state the bar offers as the restart tap.
        ObserveApplied();
        return State::ReadyToApply;
    case selfupd::State::Idle:
    default: return State::Off;
    }
}

std::string Current() { return FW_UPD_STR(FW_BAKED_VERSION); }

std::string Latest() { return selfupd::status().latest; }

void Install() {
    // The page tap, dispatched on the CORE state (the header folds Idle into Off,
    // so the dispatch needs the core's Idle/UpToDate/Failed distinction).
    switch (selfupd::status().state) {
    case selfupd::State::Idle:
    case selfupd::State::UpToDate:
    case selfupd::State::Failed:
        g_restartRequested = false;
        g_chainLoadFired = false;
        g_manualLogged = false;
        selfupd::request_check();  // auto_download chains a hit into the download
        break;
    case selfupd::State::Available:
        selfupd::request_download();
        break;
    case selfupd::State::ReadyToApply:
        // Tapping Update at ReadyToApply ACCEPTS the restart offer: apply (if not
        // already applied) and restart into the new version once the apply lands.
        // The decline path is DeclineRestart(), on the separate Later button.
        g_restartRequested = true;
        if (!selfupd::applied()) {
            selfupd::request_apply();  // completion is observed via ObserveApplied()
        } else {
            ObserveApplied();  // already applied (e.g. restart failed last time): restart now
        }
        break;
    case selfupd::State::Checking:
    case selfupd::State::Downloading:
    case selfupd::State::Verifying:
    case selfupd::State::Applying:
        break;  // work already in flight; the tap changes nothing
    }
}

// The player declined the restart offer (the Later button): the update stays staged
// (update-staging/ + update.zip + update-pending.txt on disk), the game keeps
// running the old build, and the offer is made again on the next boot by
// resume_staged(). No apply, no restart, nothing else changes.
void DeclineRestart() {
    std::fprintf(stderr, "[updater] restart declined; update stays staged, offer again on next boot\n");
}

bool Applied() { return selfupd::applied(); }

// The desktop toggle persists an auto-check-at-boot preference; on Switch that would
// mean checking at boot, which the menu-triggered-only rule forbids, and an inert
// toggle would be a lying control -- so there is no such row on the Switch bar
// (Brandon's call 10) and the backend reports off.
bool CheckEnabled() { return false; }
void SetCheckEnabled(bool) {}

} // namespace Updater
