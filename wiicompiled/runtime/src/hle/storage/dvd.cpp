#include "hle_stubs.h"
#include "isa/big_endian.h"
#include "hle/dvd_contract.h"
#include "hle/no100f_xbox_text.h"
#include "hle/runtime_parse_helpers.h"
#include "memory.h"
#include "no100f_game_state.h"

// Defined in hle/gx/gx_objects.cpp. DVD reads are DMA-class writes to guest
// RAM: the game brackets them with DCInvalidateRange (not a flush), so the GX
// layer's caches must be notified explicitly that these bytes changed.
extern "C" void GxNotifyGuestRamDmaWrite(uint32_t addr, uint32_t size);
#include "hle/storage/riivolution.h"
#include "ppc_runtime.h"
#include "recomp_mod_loader.h"
#include "runtime_config.h"
#include "runtime_log.h"
#include "runtime_product.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <vector>
#include <string>
#include <map>
#include <unordered_set>
#include <filesystem>
#include <iostream>
#include <fstream>
#include <mutex>
#include <atomic>
#include <chrono>
#include <memory>
#include <thread>
#include <unordered_map>
#include <sstream>
#include <deque>
#include <utility>
#if defined(__SWITCH__)
#include <array>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

// ============================================================================
// Configuration
// ============================================================================

// The extracted ISO "DATA" folder. We map its "files" subfolder to the DVD
// root "/" and its "sys" subfolder to "/sys/". The root is user-owned input:
// it is never embedded into or copied by the public runtime.
static fs::path g_dvdRoot;
static std::once_flag g_dvdRootOnce;

static uint32_t CurrentDiscGameCode() {
    return RuntimeHle::CurrentGameCode(0x52385045u); // fallback
}

// ============================================================================
// DVD Constants & Structures
// ============================================================================

#define DVD_STATE_FATAL_ERROR  -1
#define DVD_STATE_END           0
#define DVD_STATE_BUSY          1
#define DVD_STATE_WAITING       2
#define DVD_STATE_COVER_CLOSED  3
#define DVD_STATE_NO_DISK       4
#define DVD_STATE_COVER_OPEN    5

// Offsets in DVD Command Block (OS standard)
#define DVD_CB_OFFSET_STATE       0x0C
#define DVD_CB_OFFSET_TRANSFERRED 0x20
#define DVD_FILEINFO_OFFSET_ADDR  0x30
#define DVD_FILEINFO_OFFSET_LEN   0x34

struct DVDFileEntry {
    fs::path hostPath;
    std::string dvdPath;  // Virtual Wii path (e.g., "/dir/file.bin")
    uint32_t size;
    uint32_t discOffsetWords = 0;
    bool isDirectory = false;
};

struct FstFileEntry {
    uint32_t start;
    uint32_t end;
    uint32_t size;
    std::string dvdPath;
    fs::path hostPath;
};

// Global State
static std::vector<DVDFileEntry> g_fileEntries;

// ============================================================================
// Host read cache
// ============================================================================

// The game's reads (course and object archives, and the music it streams while playing) run on the
// one host thread every guest thread shares, so a slow read stalls the frame. Each read used to open
// the file again, which on a busy PC (antivirus and sync filters, a hard disk) took long enough to
// drop frames during play. On Windows the whole disc (about 340 MB) is read into memory once, on a
// background thread at the lowest I/O priority, and reads are then served from it. Phones keep
// reading from flash, which is fast and has less memory to spare.
namespace {

using FileBytes = std::shared_ptr<const std::vector<uint8_t>>;
std::mutex g_readCacheMutex;
std::unordered_map<fs::path::string_type, FileBytes> g_readCache;
std::atomic<uint64_t> g_dvdReadNanos{0};
std::atomic<uint32_t> g_dvdReads{0};

FileBytes CachedFile(const fs::path& path) {
    std::lock_guard lock(g_readCacheMutex);
    const auto it = g_readCache.find(path.native());
    return it != g_readCache.end() ? it->second : nullptr;
}

#if defined(__SWITCH__)
// The Switch: disc files stay open. DvdReadContract::ReadExact opens an ifstream per read, which on
// Horizon is an fs open, a timestamp query, a size query, the read and a close: five IPCs to the fs
// service per DVD read (15.6% of the game thread during the Bink intro in a profile, Nov 14 2026).
// Here the last 8 files read keep a descriptor and their size (taken once, at open: the game's files
// do not change while it runs), so a read is a seek (no IPC: fsdev keeps the offset) and one fs read.
// Same failure contract as ReadExact. All open files close at exit.
namespace {
struct OpenDiscFile {
    std::string path;
    int fd = -1;
    uint64_t size = 0;
    uint64_t lastUse = 0;
};
constexpr size_t kOpenDiscFiles = 8;
std::mutex g_openDiscFilesMutex;
std::array<OpenDiscFile, kOpenDiscFiles> g_openDiscFiles;
uint64_t g_openDiscFilesClock = 0;

void CloseOpenDiscFiles() {
    std::lock_guard<std::mutex> lock(g_openDiscFilesMutex);
    for (auto& f : g_openDiscFiles) {
        if (f.fd >= 0) ::close(f.fd);
        f = OpenDiscFile{};
    }
}

// Reads into `dst` (length bytes) directly: guest RAM for the DVD DMA paths, or a vector's storage.
bool ReadDiscFileInto(const fs::path& hostPath, uint64_t offset, uint32_t length, uint8_t* dst,
                      DvdReadContract::HostReadFailure& failure) {
    failure = DvdReadContract::HostReadFailure::None;
    const std::string path = hostPath.string();
    std::lock_guard<std::mutex> lock(g_openDiscFilesMutex);
    OpenDiscFile* file = nullptr;
    for (auto& f : g_openDiscFiles) {
        if (f.fd >= 0 && f.path == path) {
            file = &f;
            break;
        }
    }
    if (file == nullptr) {
        const int fd = ::open(path.c_str(), O_RDONLY);
        if (fd < 0) {
            failure = DvdReadContract::HostReadFailure::MissingFile;
            return false;
        }
        const off_t end = ::lseek(fd, 0, SEEK_END);
        if (end < 0) {
            ::close(fd);
            failure = DvdReadContract::HostReadFailure::BadOffset;
            return false;
        }
        // the least recently used slot (an empty one first)
        file = &g_openDiscFiles[0];
        for (auto& f : g_openDiscFiles) {
            if (f.fd < 0) {
                file = &f;
                break;
            }
            if (f.lastUse < file->lastUse) file = &f;
        }
        if (file->fd >= 0) ::close(file->fd);
        static std::once_flag s_atExit;
        std::call_once(s_atExit, [] { std::atexit(&CloseOpenDiscFiles); });
        *file = OpenDiscFile{path, fd, static_cast<uint64_t>(end), 0};
    }
    file->lastUse = ++g_openDiscFilesClock;
    if (offset >= file->size) {
        failure = DvdReadContract::HostReadFailure::BadOffset;
        return false;
    }
    if (static_cast<uint64_t>(length) > file->size - offset) {
        failure = DvdReadContract::HostReadFailure::ShortRead;
        return false;
    }
    if (::lseek(file->fd, static_cast<off_t>(offset), SEEK_SET) < 0) {
        failure = DvdReadContract::HostReadFailure::BadOffset;
        return false;
    }
    size_t got = 0;
    while (got < length) {
        const ssize_t n = ::read(file->fd, dst + got, length - got);
        if (n <= 0) {
            failure = DvdReadContract::HostReadFailure::ShortRead;
            return false;
        }
        got += static_cast<size_t>(n);
    }
    return true;
}

bool ReadDiscFileOpen(const fs::path& hostPath, uint64_t offset, uint32_t length, std::vector<uint8_t>& destination,
                      DvdReadContract::HostReadFailure& failure) {
    std::vector<uint8_t> staged(length);
    if (!ReadDiscFileInto(hostPath, offset, length, staged.data(), failure)) return false;
    destination = std::move(staged);
    return true;
}
}  // namespace
#endif

bool ReadHostFile(const fs::path& path, uint64_t offset, uint32_t length, std::vector<uint8_t>& destination,
                  DvdReadContract::HostReadFailure& failure) {
    const auto start = std::chrono::steady_clock::now();
    bool ok = false;
#if defined(__SWITCH__)
    ok = ReadDiscFileOpen(path, offset, length, destination, failure);
#else
    if (const FileBytes bytes = CachedFile(path)) {
        failure = DvdReadContract::HostReadFailure::None;
        if (offset >= bytes->size()) {
            failure = DvdReadContract::HostReadFailure::BadOffset;
        } else if (length > bytes->size() - offset) {
            failure = DvdReadContract::HostReadFailure::ShortRead;
        } else {
            destination.assign(bytes->begin() + static_cast<std::ptrdiff_t>(offset),
                               bytes->begin() + static_cast<std::ptrdiff_t>(offset + length));
            ok = true;
        }
    } else {
        ok = DvdReadContract::ReadExact(path, offset, length, destination, failure);
    }
#endif
    g_dvdReadNanos.fetch_add(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                                       std::chrono::steady_clock::now() - start)
                                                       .count()),
                             std::memory_order_relaxed);
    g_dvdReads.fetch_add(1, std::memory_order_relaxed);
    return ok;
}

void StartReadCachePreload() {
#if defined(_WIN32)
    constexpr uint64_t kCacheLimitBytes = 1ull << 30;  // mods can be larger than the disc; stop at 1 GiB
    std::vector<fs::path> paths;
    for (const DVDFileEntry& entry : g_fileEntries) {
        if (!entry.isDirectory && entry.size > 0) {
            paths.push_back(entry.hostPath);
        }
    }
    std::thread([paths = std::move(paths)] {
        ::SetThreadPriority(::GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
        const auto start = std::chrono::steady_clock::now();
        uint64_t total = 0;
        size_t files = 0;
        for (const fs::path& path : paths) {
            std::error_code ec;
            const uint64_t size = fs::file_size(path, ec);
            if (ec || size == 0 || total + size > kCacheLimitBytes || CachedFile(path)) {
                continue;
            }
            std::ifstream file(path, std::ios::binary);
            auto bytes = std::make_shared<std::vector<uint8_t>>(static_cast<size_t>(size));
            if (!file.read(reinterpret_cast<char*>(bytes->data()), static_cast<std::streamsize>(size))) {
                continue;
            }
            {
                std::lock_guard lock(g_readCacheMutex);
                g_readCache.emplace(path.native(), std::move(bytes));
            }
            total += size;
            ++files;
        }
        ::SetThreadPriority(::GetCurrentThread(), THREAD_MODE_BACKGROUND_END);
        RT_LOG(RT_TAG_DVD) << "read cache: " << files << " file(s), " << (total >> 20) << " MiB in "
                           << std::chrono::duration_cast<std::chrono::milliseconds>(
                                  std::chrono::steady_clock::now() - start)
                                  .count()
                           << " ms" << std::endl;
    }).detach();
#endif
}

}  // namespace

// Time spent in the game's disc reads since start, and how many (slow-frame breakdowns take deltas).
uint64_t DvdReadNanosTotal() { return g_dvdReadNanos.load(std::memory_order_relaxed); }
uint32_t DvdReadCount() { return g_dvdReads.load(std::memory_order_relaxed); }
static std::map<std::string, int32_t> g_pathToEntry;
// Maps each published file's disc range back to its runtime entry.
struct PublishedExtent {
    uint64_t startBytes = 0;
    uint64_t endBytes = 0;
    int32_t entryIndex = -1;
};
static std::vector<PublishedExtent> g_publishedExtents;
static bool g_dvdInitialized = false;
static std::vector<FstFileEntry> g_fstFiles;
static bool g_fstLoaded = false;
static std::unordered_set<std::string> g_loggedReadErrors;
static constexpr int32_t kDvdFatalError = -3;

extern "C" void DVDInit_8015EA1C();

// This MEM2 region is reserved at startup for the published FST.
extern "C" uint32_t g_dvdFstReservedBase;
extern "C" uint32_t g_dvdFstReservedSize;

// Byte-wise copy into guest RAM plus the DMA notification the GX caches need.
#if defined(__SWITCH__)
// The guest RAM behind [dest, dest + size) as one host range, or null: then the byte-wise
// Memory::Write8 path below runs instead. A DMA into an executable range goes the byte-wise way too, so
// RecompMod's executable-write guard sees it exactly as before (it reports or allows per range).
static uint8_t* GuestDmaTarget(uint32_t dest, size_t size) {
    if (size == 0 || size > UINT32_MAX) return nullptr;
    try {
        if (RecompMod::HandleExecutableWrite(dest, size, 0)) return nullptr;
        return Memory::GetPointer(dest, size);
    } catch (const Memory::AccessViolation&) {
        return nullptr;
    }
}
#endif

static void CopyToGuestAsDma(uint32_t dest, const uint8_t* data, size_t size) {
#if defined(__SWITCH__)
    // One memcpy instead of a checked Memory::Write8 per byte (the "DVDLowRead" share of the route
    // profile, Nov 14 2026).
    if (uint8_t* host = GuestDmaTarget(dest, size)) {
        std::memcpy(host, data, size);
        GxNotifyGuestRamDmaWrite(dest, static_cast<uint32_t>(size));
        return;
    }
#endif
    for (size_t i = 0; i < size; ++i) {
        Memory::Write8(dest + static_cast<uint32_t>(i), data[i]);
    }
    GxNotifyGuestRamDmaWrite(dest, static_cast<uint32_t>(size));
}

// A DVD read straight into guest RAM where it is one host range (the Switch: no staging vector, no
// second copy), else through ReadHostFile and CopyToGuestAsDma. Same failure contract as ReadHostFile;
// the range was checked against the file's size before any byte moves, so a failure here is an I/O
// error, which the callers treat as fatal (the destination may then hold part of the read, as a
// failed DMA would).
static bool ReadHostFileToGuest(const fs::path& path, uint64_t offset, uint32_t length, uint32_t dest,
                                DvdReadContract::HostReadFailure& failure) {
#if defined(__SWITCH__)
    if (uint8_t* host = GuestDmaTarget(dest, length)) {
        const auto start = std::chrono::steady_clock::now();
        const bool ok = ReadDiscFileInto(path, offset, length, host, failure);
        g_dvdReadNanos.fetch_add(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                                           std::chrono::steady_clock::now() - start)
                                                           .count()),
                                 std::memory_order_relaxed);
        g_dvdReads.fetch_add(1, std::memory_order_relaxed);
        if (ok) GxNotifyGuestRamDmaWrite(dest, length);
        return ok;
    }
#endif
    std::vector<uint8_t> tempBuf;
    if (!ReadHostFile(path, offset, length, tempBuf, failure)) return false;
    CopyToGuestAsDma(dest, tempBuf.data(), tempBuf.size());
    return true;
}

// Host path strings only ever leave this module as UTF-8 display text.
static std::string HostPathText(const fs::path& path) {
    return RuntimeConfigFile::PathToUtf8(path);
}

static bool IsDvdDataRoot(const fs::path& path) {
    std::error_code ec;
    return fs::is_directory(path, ec) && !ec &&
           fs::is_directory(path / "files", ec) && !ec &&
           fs::is_regular_file(path / "sys" / "fst.bin", ec) && !ec;
}

// Single fatal idiom for this module: crash artifacts under `reason`, the same
// text in the popup, a non-zero exit code, and no second generic report from
// the atexit handler.
[[noreturn]] static void FailDvd(const char* reason, const char* category,
                                 const std::string& details) {
    RuntimeCrash::WriteCrashArtifacts(reason, details);
    SetRuntimeExitCode(EXIT_FAILURE);
    ShowRuntimeFatalPopup(category, details);
    MarkFatalErrorReported();
    std::exit(EXIT_FAILURE);
}

[[noreturn]] static void FailDvdRoot(const char* source, const fs::path& path = {}) {
    RT_LOGF(RT_TAG_DVD, "ERROR: %s", source);
    if (!path.empty()) {
        std::fprintf(stderr, ": %s", HostPathText(path).c_str());
    }
    std::fprintf(stderr,
                 "\n[dvd] Set [paths] dvd_root in Config.toml to your Scooby-Doo! Night of 100 Frights, "
                 "extracted with Dolphin's Extract Entire Disc.\n");
    std::string details = source ? source : "The configured DVD root could not be opened.";
    if (!path.empty()) {
        details += "\n\nPath: ";
        details += HostPathText(path);
    }
    details += "\n\nSet [paths] dvd_root in Config.toml to your Scooby-Doo! Night of 100 Frights "
               "(GIHE78), extracted with Dolphin's Extract Entire Disc.";
    FailDvd("dvd_root", "DVD data is unavailable", details);
}

static const fs::path& GetDvdRoot() {
    std::call_once(g_dvdRootOnce, []() {
        const fs::path path = RuntimeConfigFile::ResolvedDvdRoot();
        if (path.empty()) {
            FailDvdRoot("No DVD root is configured");
        }
        if (!IsDvdDataRoot(path)) {
            FailDvdRoot("Configured DVD root is not an extracted DATA directory", path);
        }
        g_dvdRoot = path;
    });

    return g_dvdRoot;
}

static std::string NormalizePath(const std::string& path);
static fs::path ResolveDvdMappedHostPath(const std::string& dvdPath, const fs::path& fallbackHostPath);

[[maybe_unused]] static void InvokeDvdCallback(uint32_t callbackPtr, int32_t result, uint32_t fileInfoPtr) {
    if (callbackPtr == 0) {
        return;
    }
    if (!TranslatedFunctionRegistry::FindByAddressPtr(callbackPtr)) {
        return;
    }
    auto& cpu = GetPersistentCpuContext();
    cpu.gpr[3] = static_cast<uint32_t>(result);
    cpu.gpr[4] = fileInfoPtr;
    InvokeIndirectCpu(callbackPtr, &cpu);
}

// DVD*Async completions are queued and run from the scheduler's callback drain, as the DI interrupt
// does on hardware. Calling them inside DVDReadAsync re-entered chunked loaders
// (the callback issues the next chunk before the caller has advanced its offset) without end.
struct PendingDvdCallback { uint32_t callbackPtr; int32_t result; uint32_t commandBlock; };
static std::mutex g_pendingDvdCallbackMutex;
static std::deque<PendingDvdCallback> g_pendingDvdCallbacks;
// Stall-service feeder (hle/vi.cpp): counts every call to QueueDvdCallback below, the
// choke point all DVD/CARD async completions queue through (CARD via QueueGuestCallback).
// A guest busy-waiting without queueing work leaves this frozen; the stall service only
// drains the queue and never calls QueueDvdCallback, so before an episode's first firing
// any movement here is guest-caused. Read host-side through Dvd_HLE_TraceEnqueues.
static std::atomic<uint32_t> g_traceEnqueues{0};
static void QueueDvdCallback(uint32_t callbackPtr, int32_t result, uint32_t commandBlock) {
    g_traceEnqueues.fetch_add(1, std::memory_order_relaxed);
    static const bool trace = std::getenv("SCOOBY_TRACE_IO") != nullptr;  // diagnostic: async completions
    if (trace) {
        static int n = 0;
        // Caps raised to 100000 Nov 16, 2026: the first trace boot saturated the 400-line cap in the front-end (FMV stream reader), leaving the junction invisible.
        if (n++ < 100000) RT_LOGF(RT_TAG_DVD, "[io] queue cb 0x%08X (r3=0x%08X r4=0x%08X)\n", callbackPtr,
                               static_cast<uint32_t>(result), commandBlock);
    }
    if (callbackPtr == 0) return;
    std::lock_guard<std::mutex> lock(g_pendingDvdCallbackMutex);
    g_pendingDvdCallbacks.push_back({callbackPtr, result, commandBlock});
}
// Two-argument guest callback (r3, r4) on the same drain, for other async HLE (memory card: cb(chan, result)).
void QueueGuestCallback(uint32_t callbackPtr, uint32_t r3, uint32_t r4) {
    QueueDvdCallback(callbackPtr, static_cast<int32_t>(r3), r4);
}

// seamfix (SEAMFIX-DESIGN.md element 2): the GX PE-interrupt callback class -
// the token callback, the draw-done callback and the GX finish-queue wake
// queued from RaisePeInterruptForBp (hle/gx/gx_fifo.cpp) - is HELD here
// instead of joining the general drain, and delivered only at
// interrupt-shaped points (the OSSleepThread seam pass and the scheduler
// idle pump, via DvdProcessPendingGxCallbacks below). Rationale: on hardware
// the draw-done interrupt lands asynchronously, after the display-sync
// waiter has linked into its sleep queue; the eager drain delivered it
// before the link and spent its advance/wake on an awake waiter, which is
// the convicted display-sync park. Unarmed (no SCOOBY_SEAMFIX) the entries
// take the general deque exactly as before. The enqueue accounting
// (g_traceEnqueues, the [io] queue line) is identical on both paths, so the
// stall service's enqueue feeder and traceio readouts do not change.
static std::mutex g_pendingGxCallbackMutex;
static std::deque<PendingDvdCallback> g_pendingGxCallbacks;
// Follow-up instrument (SEAMFIX-FOLLOWUP-STUDY): high-water mark of the held GX
// deque, updated under the deque mutex on the armed push path below and read
// host-side via Dvd_HLE_GxHeldHighWater by the tracecnt sampler in hle/vi.cpp.
static std::atomic<uint32_t> g_gxHeldHighWater{0};
// Drain-at-retrace (RETRACE-HALF-STUDY R5): boot-total of callbacks actually
// delivered by DvdProcessPendingGxCallbacks below (registry-miss drops
// excluded), read host-side via Dvd_HLE_GxDeliveredTotal by the retrace drain
// in hle/vi.cpp, which diffs it across its own drain call to count what that
// call delivered. Maintained unconditionally; touches no guest state.
static std::atomic<uint32_t> g_gxDeliveredTotal{0};
void QueueGxInterruptCallback(uint32_t callbackPtr, uint32_t r3, uint32_t r4) {
    if (!OS_HLE_SeamFixArmed()) {
        QueueDvdCallback(callbackPtr, static_cast<int32_t>(r3), r4);
        return;
    }
    g_traceEnqueues.fetch_add(1, std::memory_order_relaxed);
    static const bool trace = std::getenv("SCOOBY_TRACE_IO") != nullptr;
    if (trace) {
        static int n = 0;
        if (n++ < 100000) RT_LOGF(RT_TAG_DVD, "[io] queue cb 0x%08X (r3=0x%08X r4=0x%08X)\n", callbackPtr, r3, r4);
    }
    if (callbackPtr == 0) return;
    std::lock_guard<std::mutex> lock(g_pendingGxCallbackMutex);
    g_pendingGxCallbacks.push_back({callbackPtr, static_cast<int32_t>(r3), r4});
    const uint32_t depthNow = static_cast<uint32_t>(g_pendingGxCallbacks.size());
    if (depthNow > g_gxHeldHighWater.load(std::memory_order_relaxed))
        g_gxHeldHighWater.store(depthNow, std::memory_order_relaxed);
}

// Stall-service feeder accessor (declared in hle_stubs.h): relaxed load of the enqueue
// counter above. No state is touched.
uint32_t Dvd_HLE_TraceEnqueues() {
    return g_traceEnqueues.load(std::memory_order_relaxed);
}
uint32_t Dvd_HLE_GxHeldHighWater() {
    return g_gxHeldHighWater.load(std::memory_order_relaxed);
}
uint32_t Dvd_HLE_GxPendingCount() {
    std::lock_guard<std::mutex> lock(g_pendingGxCallbackMutex);
    return static_cast<uint32_t>(g_pendingGxCallbacks.size());
}
uint32_t Dvd_HLE_GxDeliveredTotal() {
    return g_gxDeliveredTotal.load(std::memory_order_relaxed);
}
// Wedge hunt, Nov 16, 2026: drain-side SCOOBY_TRACE_IO lines (early-return / deliver / DROP); trace only, env-gated, no behaviour change.
bool DvdProcessPendingCallbacks(CpuContext* cpu) {
    static const bool trace = std::getenv("SCOOBY_TRACE_IO") != nullptr;  // diagnostic: async completions
    static thread_local int depth = 0;
    if (depth != 0) {
        if (trace) {
            static int earlyN = 0;
            if (earlyN++ < 100000) RT_LOGF(RT_TAG_DVD, "[io] drain early-return depth=%d\n", depth);
        }
        return false;   // a callback that queues another read drains on the outer loop
    }
    ++depth;
    bool any = false;
    for (;;) {
        PendingDvdCallback cb{};
        {
            std::lock_guard<std::mutex> lock(g_pendingDvdCallbackMutex);
            if (g_pendingDvdCallbacks.empty()) break;
            cb = g_pendingDvdCallbacks.front();
            g_pendingDvdCallbacks.pop_front();
        }
        any = true;
        if (!TranslatedFunctionRegistry::FindByAddressPtr(cb.callbackPtr)) {
            if (trace) {
                static int dropN = 0;
                if (dropN++ < 100000) RT_LOGF(RT_TAG_DVD, "[io] drain DROP cb 0x%08X (registry miss)\n", cb.callbackPtr);
            }
            continue;
        }
        if (trace) {
            static int deliverN = 0;
            if (deliverN++ < 100000) RT_LOGF(RT_TAG_DVD, "[io] drain deliver cb 0x%08X\n", cb.callbackPtr);
        }
        CpuContext callbackCpu = cpu ? *cpu : GetPersistentCpuContext();
        callbackCpu.gpr[3] = static_cast<uint32_t>(cb.result);
        callbackCpu.gpr[4] = cb.commandBlock;
        CpuContextScope scope(&callbackCpu);
        InvokeIndirectCpu(cb.callbackPtr, &callbackCpu);
    }
    --depth;
    return any;
}

// seamfix: drain the held GX PE-interrupt class (see QueueGxInterruptCallback
// above). Same delivery discipline as the general drain - FIFO until empty,
// nested calls defer to the outer loop, callbacks invoked on a copy of the
// caller's context, [io] trace lines in the same format - but a separate
// deque and depth guard, reached only from the OSSleepThread seam pass and
// the scheduler idle pump.
bool DvdProcessPendingGxCallbacks(CpuContext* cpu) {
    static const bool trace = std::getenv("SCOOBY_TRACE_IO") != nullptr;
    static thread_local int depth = 0;
    if (depth != 0) {
        if (trace) {
            static int earlyN = 0;
            if (earlyN++ < 100000) RT_LOGF(RT_TAG_DVD, "[io] drain early-return depth=%d\n", depth);
        }
        return false;
    }
    ++depth;
    bool any = false;
    for (;;) {
        PendingDvdCallback cb{};
        {
            std::lock_guard<std::mutex> lock(g_pendingGxCallbackMutex);
            if (g_pendingGxCallbacks.empty()) break;
            cb = g_pendingGxCallbacks.front();
            g_pendingGxCallbacks.pop_front();
        }
        any = true;
        if (!TranslatedFunctionRegistry::FindByAddressPtr(cb.callbackPtr)) {
            if (trace) {
                static int dropN = 0;
                if (dropN++ < 100000) RT_LOGF(RT_TAG_DVD, "[io] drain DROP cb 0x%08X (registry miss)\n", cb.callbackPtr);
            }
            continue;
        }
        if (trace) {
            static int deliverN = 0;
            if (deliverN++ < 100000) RT_LOGF(RT_TAG_DVD, "[io] drain deliver cb 0x%08X\n", cb.callbackPtr);
        }
        g_gxDeliveredTotal.fetch_add(1, std::memory_order_relaxed);
        CpuContext callbackCpu = cpu ? *cpu : GetPersistentCpuContext();
        callbackCpu.gpr[3] = static_cast<uint32_t>(cb.result);
        callbackCpu.gpr[4] = cb.commandBlock;
        CpuContextScope scope(&callbackCpu);
        InvokeIndirectCpu(cb.callbackPtr, &callbackCpu);
    }
    --depth;
    return any;
}

// Same shape as InvokeDvdCallback minus the command block: the DVDLow callbacks
// take only a result, so r4 is deliberately left untouched here.
static void InvokeDvdLowCallback(uint32_t callbackPtr, int32_t result) {
    if (callbackPtr == 0) {
        return;
    }
    if (!TranslatedFunctionRegistry::FindByAddressPtr(callbackPtr)) {
        return;
    }
    auto& cpu = GetPersistentCpuContext();
    cpu.gpr[3] = static_cast<uint32_t>(result);
    InvokeIndirectCpu(callbackPtr, &cpu);
}

static void ReportDvdReadError(const std::string& hostPath,
                               int64_t offset,
                               uint32_t length,
                               const char* reason) {
    const std::string key = hostPath + "\n" + std::to_string(offset);
    if (!g_loggedReadErrors.insert(key).second) {
        return;
    }

    RT_LOGF(RT_TAG_DVD,
                 "ERROR: DVD read failed: host=\"%s\" offset=%lld (0x%llx) "
                 "length=%u: %s\n",
                 hostPath.c_str(),
                 static_cast<long long>(offset),
                 static_cast<unsigned long long>(offset),
                 length,
                 reason ? reason : "unknown read error");
}

static int32_t DvdReadFatal(uint32_t fileInfoPtr,
                            const std::string& hostPath,
                            int64_t offset,
                            uint32_t length,
                            const char* reason) {
    ReportDvdReadError(hostPath, offset, length, reason);
    uint32_t start = 0, size = 0;
    Memory::TryRead32(fileInfoPtr + 0x30u, start);
    Memory::TryRead32(fileInfoPtr + 0x34u, size);
    RT_LOGF(RT_TAG_DVD, "[dvd] failed read: fileInfo 0x%08X start 0x%08X len 0x%08X, active guest 0x%08X\n", fileInfoPtr,
            start, size, RecompMod::CurrentTranslatedExecutionAddress());
    for (const auto& e : g_publishedExtents) {
        if (e.endBytes + 0x100000 > start && e.startBytes < uint64_t(start) + 0x100000)
            RT_LOGF(RT_TAG_DVD, "[dvd]   nearby extent 0x%llX..0x%llX entry %d (of %zu)\n", (unsigned long long)e.startBytes,
                    (unsigned long long)e.endBytes, e.entryIndex, g_publishedExtents.size());
    }
    try {
        Memory::Write32(fileInfoPtr + DVD_CB_OFFSET_STATE,
                        static_cast<uint32_t>(DVD_STATE_FATAL_ERROR));
        Memory::Write32(fileInfoPtr + DVD_CB_OFFSET_TRANSFERRED, 0);
    } catch (const Memory::AccessViolation&) {
    }
    return kDvdFatalError;
}

static void LoadFstIndex() {
    if (g_fstLoaded) {
        return;
    }
    g_fstLoaded = true;

    const fs::path fstPath = GetDvdRoot() / "sys" / "fst.bin";
    std::ifstream fstFile(fstPath, std::ios::binary);
    if (!fstFile.is_open()) {
        return;
    }

    fstFile.seekg(0, std::ios::end);
    const std::streamsize size = fstFile.tellg();
    fstFile.seekg(0, std::ios::beg);
    if (size < 12) {
        return;
    }

    std::vector<uint8_t> data(static_cast<size_t>(size));
    fstFile.read(reinterpret_cast<char*>(data.data()), size);
    if (!fstFile) {
        return;
    }

    const uint32_t entryCount = BigEndian::Read32(&data[8]);
    if (entryCount == 0 || entryCount > 0x10000) {
        return;
    }

    const size_t entriesSize = static_cast<size_t>(entryCount) * 12;
    if (entriesSize >= data.size()) {
        return;
    }

    const size_t stringBase = entriesSize;

    struct DirFrame {
        uint32_t endIndex;
        std::string path;
    };

    std::vector<DirFrame> stack;
    stack.push_back({entryCount, std::string()});

    g_fstFiles.clear();
    g_fstFiles.reserve(entryCount / 2);

    for (uint32_t i = 1; i < entryCount; ++i) {
        while (!stack.empty() && i >= stack.back().endIndex) {
            stack.pop_back();
        }
        if (stack.empty()) {
            break;
        }

        const size_t entryOff = static_cast<size_t>(i) * 12;
        const uint32_t nameWord = BigEndian::Read32(&data[entryOff]);
        const uint8_t type = static_cast<uint8_t>(nameWord >> 24);
        const uint32_t nameOffset = nameWord & 0x00FFFFFFu;
        if (stringBase + nameOffset >= data.size()) {
            break;
        }

        const char* namePtr = reinterpret_cast<const char*>(&data[stringBase + nameOffset]);
        std::string name(namePtr);

        if (type != 0) {
            const uint32_t nextIndex = BigEndian::Read32(&data[entryOff + 8]);
            std::string dirPath = stack.back().path;
            if (!dirPath.empty()) {
                dirPath += "/";
            }
            dirPath += name;
            stack.push_back({nextIndex, dirPath});
            continue;
        }

        const uint32_t fileOffset = BigEndian::Read32(&data[entryOff + 4]);
        const uint32_t fileSize = BigEndian::Read32(&data[entryOff + 8]);

        std::string relPath = stack.back().path;
        if (!relPath.empty()) {
            relPath += "/";
        }
        relPath += name;

        const uint64_t startBytes64 = fileOffset;  // GameCube fst.bin: byte offsets (Wii: offset >> 2)
        if (startBytes64 > 0xFFFFFFFFu) {
            continue;
        }
        const uint32_t startBytes = static_cast<uint32_t>(startBytes64);
        const uint32_t endBytes = startBytes + fileSize;

        FstFileEntry entry;
        entry.start = startBytes;
        entry.end = endBytes;
        entry.size = fileSize;
        entry.dvdPath = "/" + relPath;
        const fs::path baseHostPath = GetDvdRoot() / "files" / fs::path(relPath);
        entry.hostPath = ResolveDvdMappedHostPath(entry.dvdPath, baseHostPath);
        g_fstFiles.push_back(std::move(entry));
    }

    std::sort(g_fstFiles.begin(), g_fstFiles.end(),
              [](const FstFileEntry& a, const FstFileEntry& b) { return a.start < b.start; });

}

static const PublishedExtent* FindPublishedExtentForByteOffset(uint64_t offset) {
    if (g_publishedExtents.empty()) {
        return nullptr;
    }

    auto it = std::upper_bound(
        g_publishedExtents.begin(), g_publishedExtents.end(), offset,
        [](uint64_t value, const PublishedExtent& extent) { return value < extent.startBytes; });
    if (it == g_publishedExtents.begin()) {
        return nullptr;
    }
    --it;
    if (offset >= it->startBytes && offset < it->endBytes) {
        return &(*it);
    }
    return nullptr;
}

struct AbsReadResult {
    const DVDFileEntry* entry = nullptr;
    uint32_t fileOffset = 0;
    uint32_t readLength = 0;
};

static bool ResolveAbsRead(uint32_t offset, uint32_t length, AbsReadResult& out) {
    // The extent table is available after DVDInit publishes the FST.
    DVDInit_8015EA1C();
    const PublishedExtent* extent = FindPublishedExtentForByteOffset(offset);
    uint64_t effectiveOffset = offset;

    if (!extent) {
        // Accept both byte offsets and the FST's four-byte word offsets.
        const uint64_t scaledOffset = static_cast<uint64_t>(offset) * 4ull;
        extent = FindPublishedExtentForByteOffset(scaledOffset);
        if (extent) {
            effectiveOffset = scaledOffset;
        }
    }

    if (!extent) {
        return false;
    }

    const DVDFileEntry& entry = g_fileEntries[extent->entryIndex];
    const uint32_t fileOffset = static_cast<uint32_t>(effectiveOffset - extent->startBytes);
    uint32_t readLength = length;
    if (readLength == 0 || fileOffset + readLength > entry.size) {
        readLength = entry.size - fileOffset;
    }

    out.entry = &entry;
    out.fileOffset = fileOffset;
    out.readLength = readLength;
    return true;
}

// Helper: Normalize paths (Windows backslash -> forward slash, lowercase for lookup)
static std::string NormalizePath(const std::string& path) {
    return DvdFstContract::NormalizeLookupPath(path);
}

static void RegisterFileEntry(std::string dvdPath, const fs::path& hostPath, uint32_t size) {
    dvdPath = DvdFstContract::CanonicalizePath(dvdPath);

    DVDFileEntry fileEntry;
    fileEntry.hostPath = hostPath;
    fileEntry.dvdPath = dvdPath;
    fileEntry.size = size;

    const int32_t entryNum = static_cast<int32_t>(g_fileEntries.size());
    g_fileEntries.push_back(std::move(fileEntry));
    g_pathToEntry[NormalizePath(dvdPath)] = entryNum;
}

// True when a disc path already has an entry (vanilla disc or an earlier
// overlay registration). Uses the same canonicalization as RegisterFileEntry.
static bool DvdEntryExists(const std::string& dvdPath) {
    return g_pathToEntry.find(NormalizePath(DvdFstContract::CanonicalizePath(dvdPath))) !=
           g_pathToEntry.end();
}

// Walk `root` and hand every entry to `visit`. Uses the error_code iterator forms so an
// unreadable entry doesn't abort the rest of the overlay. `announceErrors` keeps the
// disc-index scan noisy and the by-name mapping quiet, matching each caller's old behavior.
template <typename Visit>
static void WalkDirectory(const fs::path& root, bool recursive, bool announceErrors, Visit&& visit) {
    std::error_code ec;

    if (!recursive) {
        for (const auto& entry : fs::directory_iterator(
                 root, fs::directory_options::skip_permission_denied, ec)) {
            if (ec) {
                break;
            }
            visit(entry);
        }
        return;
    }

    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec);
    if (ec) {
        if (announceErrors) {
            RT_LOG(RT_TAG_DVD) << "WARNING: cannot enumerate " << HostPathText(root) << ": "
                      << ec.message() << std::endl;
        }
        return;
    }

    const fs::recursive_directory_iterator end;
    while (it != end) {
        const fs::directory_entry entry = *it;

        it.increment(ec);
        if (ec) {
            if (announceErrors) {
                RT_LOG(RT_TAG_DVD) << "WARNING: stopped enumerating " << HostPathText(root) << ": "
                          << ec.message() << std::endl;
                return;
            }
            visit(entry);
            return;
        }

        visit(entry);
    }
}

// Helper: Scan directory and build file index.
// addNewFiles=false is Riivolution's create="false": only files already on
// the disc may be replaced, nothing new is added.
static void ScanDirectory(const fs::path& root, const std::string& virtualPrefix,
                          bool recursive = true, bool addNewFiles = true) {
    std::error_code ec;
    if (!fs::exists(root, ec)) {
        return;
    }

    const auto registerEntry = [&](const fs::directory_entry& entry) {
        std::error_code entryEc;
        if (!entry.is_regular_file(entryEc) || entryEc) {
            return;
        }

        const std::uintmax_t size = fs::file_size(entry.path(), entryEc);
        if (entryEc) {
            RT_LOG(RT_TAG_DVD) << "WARNING: skipping " << HostPathText(entry.path()) << ": "
                      << entryEc.message() << std::endl;
            return;
        }

        const fs::path relative = fs::relative(entry.path(), root, entryEc);
        if (entryEc) {
            return;
        }

        std::string prefix = virtualPrefix.empty() ? "/" : virtualPrefix;
        if (prefix.back() != '/' && prefix.back() != '\\') {
            prefix += "/";
        }
        std::string dvdPath = prefix + HostPathText(relative);
        if (!addNewFiles && !DvdEntryExists(dvdPath)) {
            return;
        }
        RegisterFileEntry(std::move(dvdPath), entry.path(), static_cast<uint32_t>(size));
    };

    WalkDirectory(root, recursive, /*announceErrors=*/true, registerEntry);
}

// Riivolution <folder> without a disc path: replace disc files that share a
// filename with a file in the external folder (Dolphin's
// FindFilenameNodeInFST behavior, applied across the whole index).
static void ApplyFolderByNameMapping(const RuntimeRiivolution::Mapping& mapping) {
    // Snapshot the current index: matches by filename may only target entries
    // that exist before this mapping, and RegisterFileEntry appends.
    std::map<std::string, std::vector<std::string>> discPathsByName;
    const size_t entryCount = g_fileEntries.size();
    for (size_t i = 0; i < entryCount; ++i) {
        const std::string& dvdPath = g_fileEntries[i].dvdPath;
        const size_t lastSlash = dvdPath.rfind('/');
        std::string name = lastSlash == std::string::npos ? dvdPath : dvdPath.substr(lastSlash + 1);
        RuntimeHle::LowerInPlace(name);
        if (!name.empty()) {
            discPathsByName[name].push_back(dvdPath);
        }
    }

    uint32_t replaced = 0;
    const auto applyEntry = [&](const fs::directory_entry& entry) {
        std::error_code entryEc;
        if (!entry.is_regular_file(entryEc) || entryEc) {
            return;
        }
        std::string name = HostPathText(entry.path().filename());
        RuntimeHle::LowerInPlace(name);
        const auto matches = discPathsByName.find(name);
        if (matches == discPathsByName.end()) {
            return;
        }
        const std::uintmax_t size = fs::file_size(entry.path(), entryEc);
        if (entryEc) {
            return;
        }
        for (const std::string& dvdPath : matches->second) {
            RegisterFileEntry(dvdPath, entry.path(), static_cast<uint32_t>(size));
            ++replaced;
        }
    };

    WalkDirectory(mapping.hostPath, mapping.recursive, /*announceErrors=*/false, applyEntry);

    RT_LOG(RT_TAG_DVD) << HostPathText(mapping.hostPath) << ": replaced " << replaced
              << " disc file(s) by filename" << std::endl;
}

static void ScanOverlayRoot(const RuntimeRiivolution::Overlay& overlay) {
    if (!overlay.patches) {
        // Fallback for mod roots that mirror the disc filesystem directly (not a
        // Riivolution pack, which wouldn't map anything useful this way).
        RT_LOG(RT_TAG_DVD) << HostPathText(overlay.root)
                  << ": no Riivolution XML found, treating the root as a disc-shaped overlay"
                  << std::endl;
        ScanDirectory(overlay.root, "/");
        return;
    }

    for (const auto& mapping : overlay.patches->mappings) {
        switch (mapping.kind) {
        case RuntimeRiivolution::Mapping::Kind::File: {
            if (!mapping.create && !DvdEntryExists(mapping.discPath)) {
                break;
            }
            std::error_code ec;
            const std::uintmax_t size = fs::file_size(mapping.hostPath, ec);
            if (!ec) {
                RegisterFileEntry(mapping.discPath, mapping.hostPath, static_cast<uint32_t>(size));
            }
            break;
        }
        case RuntimeRiivolution::Mapping::Kind::Folder:
            ScanDirectory(mapping.hostPath, mapping.discPath, mapping.recursive, mapping.create);
            break;
        case RuntimeRiivolution::Mapping::Kind::FolderByName:
            ApplyFolderByNameMapping(mapping);
            break;
        }
    }
}

static fs::path ResolveDvdMappedHostPath(const std::string& dvdPath, const fs::path& fallbackHostPath) {
    const std::string normalized = NormalizePath(dvdPath);
    const auto it = g_pathToEntry.find(normalized);
    if (it != g_pathToEntry.end() && it->second >= 0 &&
        it->second < static_cast<int32_t>(g_fileEntries.size())) {
        return g_fileEntries[it->second].hostPath;
    }

    for (const auto& overlay : RuntimeRiivolution::Overlays()) {
        const fs::path candidate = overlay.root / fs::path(normalized.substr(1));
        std::error_code ec;
        if (fs::is_regular_file(candidate, ec)) {
            return candidate;
        }
    }

    return fallbackHostPath;
}

[[noreturn]] static void FailRuntimeFst(const std::string& reason) {
    RT_LOGF(RT_TAG_DVD, "ERROR: cannot publish the runtime FST: %s\n", reason.c_str());
    FailDvd("dvd_fst", "DVD file table is unavailable", reason);
}

static void BuildAndPublishRuntimeFst() {
    // Preserve real disc offsets where a runtime entry replaces a file from the
    // extracted image. Created Riivolution paths have no physical disc extent;
    // they are opened by their shared FST/SDK entry number instead.
    for (const FstFileEntry& fstFile : g_fstFiles) {
        const auto mapped = g_pathToEntry.find(NormalizePath(fstFile.dvdPath));
        if (mapped == g_pathToEntry.end() || mapped->second < 0 ||
            mapped->second >= static_cast<int32_t>(g_fileEntries.size())) {
            continue;
        }
        g_fileEntries[mapped->second].discOffsetWords = fstFile.start / 4u;
    }

    // Give runtime-added files unique synthetic disc ranges so reads can find them.
    uint64_t nextFreeBytes = 0;
    for (const FstFileEntry& fstFile : g_fstFiles) {
        nextFreeBytes = std::max(nextFreeBytes, static_cast<uint64_t>(fstFile.end));
    }
    for (const DVDFileEntry& entry : g_fileEntries) {
        if (entry.discOffsetWords != 0) {
            nextFreeBytes = std::max(
                nextFreeBytes, static_cast<uint64_t>(entry.discOffsetWords) * UINT64_C(4) +
                                   static_cast<uint64_t>(entry.size));
        }
    }
    for (DVDFileEntry& entry : g_fileEntries) {
        if (entry.isDirectory || entry.discOffsetWords != 0) {
            continue;
        }
        nextFreeBytes = (nextFreeBytes + 31ull) & ~31ull;
        if (nextFreeBytes / 4ull > 0xFFFFFFFFull) {
            FailRuntimeFst("synthetic disc extents exceed the 32-bit FST word offset range");
        }
        entry.discOffsetWords = static_cast<uint32_t>(nextFreeBytes / 4ull);
        nextFreeBytes += std::max<uint32_t>(entry.size, 4u);
    }

    std::vector<DvdFstContract::RegisteredFile> registrations;
    registrations.reserve(g_fileEntries.size());
    for (const DVDFileEntry& entry : g_fileEntries) {
        registrations.push_back({entry.hostPath, entry.dvdPath, entry.size, entry.discOffsetWords});
    }

    DvdFstContract::Image image;
    try {
        image = DvdFstContract::BuildImage(registrations);
    } catch (const std::exception& error) {
        FailRuntimeFst(error.what());
    }

    std::vector<DVDFileEntry> indexedEntries;
    indexedEntries.reserve(image.entries.size());
    for (const DvdFstContract::IndexedEntry& entry : image.entries) {
        indexedEntries.push_back({entry.hostPath, entry.dvdPath, entry.size,
                                  entry.discOffsetWords, entry.isDirectory});
    }
    g_fileEntries = std::move(indexedEntries);
    g_pathToEntry = std::move(image.pathToEntry);

    g_publishedExtents.clear();
    g_publishedExtents.reserve(g_fileEntries.size());
    for (size_t i = 0; i < g_fileEntries.size(); ++i) {
        const DVDFileEntry& entry = g_fileEntries[i];
        if (entry.isDirectory || entry.discOffsetWords == 0) {
            continue;
        }
        const uint64_t startBytes = static_cast<uint64_t>(entry.discOffsetWords) * 4ull;
        // Give empty files a one-byte range so their handles still resolve.
        const uint64_t endBytes = startBytes + std::max<uint32_t>(entry.size, 1u);
        g_publishedExtents.push_back({startBytes, endBytes, static_cast<int32_t>(i)});
    }
    std::sort(g_publishedExtents.begin(), g_publishedExtents.end(),
              [](const PublishedExtent& a, const PublishedExtent& b) {
                  return a.startBytes < b.startBytes;
              });

    // Use the FST memory reserved before guest code can allocate over it.
    if (g_dvdFstReservedBase == 0 || image.bytes.size() > g_dvdFstReservedSize ||
        !Memory::Contains(g_dvdFstReservedBase, g_dvdFstReservedSize)) {
        std::ostringstream reason;
        reason << "The " << image.bytes.size() << "-byte runtime FST does not fit the "
               << g_dvdFstReservedSize << "-byte guest reservation at 0x" << std::hex
               << g_dvdFstReservedBase << ".";
        FailRuntimeFst(reason.str());
    }

    const uint32_t fstAddress = g_dvdFstReservedBase;
    for (size_t i = 0; i < image.bytes.size(); ++i) {
        Memory::Write8(fstAddress + static_cast<uint32_t>(i), image.bytes[i]);
    }

    Memory::Write32(0x80000038u, fstAddress);
    Memory::Write32(0x8000003Cu, static_cast<uint32_t>(image.bytes.size()));

    RT_LOG(RT_TAG_DVD) << "published " << image.entries.size() << " FST entries ("
              << image.bytes.size() << " bytes) at 0x" << std::hex << fstAddress
              << " inside the boot-time MEM2 reservation" << std::dec << std::endl;

    if (const char* dumpPath = std::getenv("NO100F_DUMP_FST")) {
        std::ofstream dump(dumpPath, std::ios::binary);
        dump.write(reinterpret_cast<const char*>(image.bytes.data()),
                   static_cast<std::streamsize>(image.bytes.size()));
        RT_LOG(RT_TAG_DVD) << "dumped published FST to " << dumpPath << std::endl;
    }
}

extern "C" const char* DVDResolveHostPathForTest(const char* dvdPath)
{
    static std::string resolved;
    resolved.clear();

    if (!dvdPath || dvdPath[0] == '\0') {
        return nullptr;
    }

    DVDInit_8015EA1C();
    const std::string normalized = NormalizePath(dvdPath);
    const auto it = g_pathToEntry.find(normalized);
    if (it == g_pathToEntry.end() ||
        it->second < 0 ||
        it->second >= static_cast<int32_t>(g_fileEntries.size()) ||
        g_fileEntries[it->second].isDirectory) {
        return nullptr;
    }

    resolved = HostPathText(g_fileEntries[it->second].hostPath);
    return resolved.c_str();
}

// ============================================================================
// High-Level DVD API
// ============================================================================

static void InitDvdWaitingQueues()
{
    // NO100F: the game's own __DVDClearWaitingQueue (0x80111BE0) knows where WaitingQueue[4] is.
    InvokeIndirectCpu(0x80111BE0u, &GetPersistentCpuContext());
}

static void CompleteDvdCancelState()
{
    InitDvdWaitingQueues();

    // These are the SDK DVD globals used by DVDCancelAll/__DVDPrepareReset.
    // The actual drive work is HLE'd, so complete pending cancel/reset waits.
    // NO100F: Canceling/ResumeFromHere/PausingFlag/Prepared/executing are not written (the addresses this code
    // had are inside NO100F's .sdata2). They start zeroed in .sbss; shortcut: map them if DVDCancelAll/reset is used.
}

// 0x801CAD30 -> DVDInit
extern "C" void DVDInit_8015EA1C()
{
    if (g_dvdInitialized) return;
    // The scan below builds g_fileEntries incrementally, so a re-entrant call
    // must not start a second scan on top of a half-built index and duplicate
    // every entry.
    static bool initializing = false;
    if (initializing) return;
    initializing = true;


    // 1. Initialize Global Flags (Emulate OS state)
    // These addresses are standard OS globals for DVD context
    // (dvdContextsInited / DVDLowInitCalled / freeDvdContext are Wii DVD-over-IOS globals; not in this SDK.)
    Memory::Write32(0x802714BCu, 1);  // DVDInitialized (NO100F r13-0x6DC4, DVDInit)
    CompleteDvdCancelState();

    // 2. (dvdContexts[4] are Wii DVD-over-IOS state; not in this SDK.)

    // 3. Set Low Memory Globals (The "Magic" Identification)
    // This tells the game which disc it is running from
    uint32_t diskHeader = 0x80000000;
    Memory::Write32(diskHeader + 0x00, CurrentDiscGameCode());
    Memory::Write16(diskHeader + 0x04, 0x3738);     // '78' (THQ)
    Memory::Write8(diskHeader + 0x06, 0x00);        // disc 0 (boot.bin)
    // 4. Scan Files
    const fs::path& rootPath = GetDvdRoot();
    
    // Map "<dvd_root>/files" -> "/"
    ScanDirectory(rootPath / "files", "/");

    // Map "<dvd_root>/sys" -> "/sys/" (e.g. main.dol, bi2.bin)
    ScanDirectory(rootPath / "sys", "/sys/");

    const auto& overlays = RuntimeRiivolution::Overlays();
    if (overlays.empty() && RuntimeProduct::IsModProduct()) {
        RT_LOG(RT_TAG_DVD) << "WARNING: no mod overlay root was found. "
                     "File replacements will not apply "
                     "and the game will look and play like the unmodded disc. Set "
                     "[paths] retro_rewind_root in Config.toml "
                     "with the mod's folder."
                  << std::endl;
    }
    // RegisterFileEntry lets the last registration win, so apply the roots in
    // reverse discovery order: the explicitly configured root outranks the mod
    // manifest.
    const size_t vanillaEntryCount = g_fileEntries.size();
    for (auto overlay = overlays.rbegin(); overlay != overlays.rend(); ++overlay) {
        ScanOverlayRoot(*overlay);
    }
    RT_LOG(RT_TAG_DVD) << "disc index: " << vanillaEntryCount << " disc file(s), "
              << (g_fileEntries.size() - vanillaEntryCount) << " overlay registration(s) from "
              << overlays.size() << " root(s)" << std::endl;

    StartReadCachePreload();

    // Load FST mapping so real files keep their physical disc extents.
    LoadFstIndex();
    BuildAndPublishRuntimeFst();

    // Initialize the translated DVD filesystem so it can use the published FST.
    constexpr uint32_t kDvdFsInitAddress = 0x8010EB88;  // NO100F __DVDFSInit
    if (TranslatedFunctionRegistry::FindByAddressPtr(kDvdFsInitAddress)) {
        InvokeIndirectCpu(kDvdFsInitAddress, &GetPersistentCpuContext());
    }

    g_dvdInitialized = true;
    initializing = false;
}
PPC_NATIVE_OVERRIDE_VOID(8010F52C, DVDInit_8015EA1C, (), ());

// Original Xbox controls: tutorial hints that name GameCube buttons get the Xbox layout's (hle/no100f_xbox_text.h).
// Each level file is scanned once per Black / White binding, on its first read while the layout is on; `buffer` holds
// the file from `offset` on.
static void ApplyXboxText(const DVDFileEntry& entry, uint64_t offset, std::vector<uint8_t>& buffer) {
    if (buffer.empty() || !RuntimeConfigFile::XboxOriginalLayout()) return;
    const std::string ext = entry.hostPath.extension().string();
    if (ext.size() != 4 || (ext[1] | 0x20) != 'h' || (ext[2] | 0x20) != 'i' || (ext[3] | 0x20) != 'p') return;
    static std::mutex mutex;
    static std::map<std::pair<fs::path, std::string>, std::vector<No100fXboxText::Patch>> patches;
    const No100fXboxText::Names names{No100fXboxText::ButtonName(RuntimeConfigFile::XboxButton(0)),
                                      No100fXboxText::ButtonName(RuntimeConfigFile::XboxButton(1))};
    const auto key = std::make_pair(entry.hostPath, names.black + '|' + names.white);
    std::lock_guard lock(mutex);
    auto it = patches.find(key);
    if (it == patches.end()) {
        std::vector<uint8_t> file;
        DvdReadContract::HostReadFailure failure;
        std::vector<No100fXboxText::Patch> found;
        if (ReadHostFile(entry.hostPath, 0, entry.size, file, failure)) {
            found = No100fXboxText::FindPatches(file.data(), file.size(), names);
            if (!found.empty()) {
                RT_LOGF(RT_TAG_RUNTIME, "[xbox-layout] %zu hint text(s) in %s use the Xbox buttons\n", found.size(),
                        HostPathText(entry.hostPath).c_str());
            }
        }
        it = patches.emplace(key, std::move(found)).first;
    }
    No100fXboxText::Apply(it->second, offset, buffer);
}

// FST-only DVD functions run translated so mods can override them safely.

// 0x801CAB20 -> DVDReadPrio
extern "C" int32_t DVDReadPrio_8015E834(uint32_t fileInfoPtr, uint32_t bufferPtr, int32_t length, int32_t offset, int32_t prio)
{
    (void)prio;

    uint32_t startWords = 0;
    try {
        startWords = Memory::Read32(fileInfoPtr + DVD_FILEINFO_OFFSET_ADDR);
    } catch (const Memory::AccessViolation&) {
        return DvdReadFatal(fileInfoPtr, "<invalid DVD file info>", offset,
                            length > 0 ? static_cast<uint32_t>(length) : 0,
                            "DVD file info is outside guest memory");
    }

    // Treat startAddr as an FST offset, including offsets inside a file. GameCube: bytes (Wii: words).
    const uint64_t startBytes = startWords;
    const PublishedExtent* extent = FindPublishedExtentForByteOffset(startBytes);
    if (!extent) {
        return DvdReadFatal(fileInfoPtr, "<unresolved DVD file handle>", offset,
                            length > 0 ? static_cast<uint32_t>(length) : 0,
                            "DVD file info does not reference a published FST extent");
    }

    const DVDFileEntry& entry = g_fileEntries[extent->entryIndex];
    {  // Bring-up: which disc files the game reads (first chunk of each)
        static int n = 0;
        if (offset == 0 && n++ < 400) RT_LOGF(RT_TAG_RUNTIME, "[dvdread] %s len %d\n", HostPathText(entry.hostPath).c_str(), length);
        static const bool traceAll = std::getenv("NO100F_TRACE_DVD") != nullptr;  // diagnostic: every read
        static int m = 0;
        if (traceAll && HostPathText(entry.hostPath).find("fmv") != std::string::npos && m++ < 300)
            RT_LOGF(RT_TAG_DVD, "[dvdread] %s off 0x%X len 0x%X (file 0x%X)\n", HostPathText(entry.hostPath).c_str(),
                    offset, length, entry.size);
    }

    if (offset < 0 || length < 0) {
        return DvdReadFatal(fileInfoPtr, HostPathText(entry.hostPath), offset,
                            length > 0 ? static_cast<uint32_t>(length) : 0,
                            "negative DVD read offset or length");
    }

    const uint64_t extentBias = startBytes - extent->startBytes;
    const uint64_t requestedOffset = extentBias + static_cast<uint32_t>(offset);
    uint32_t uLength = (uint32_t)length;

    // A zero-length read (Scooby's IO manager issues one at end of file) transfers nothing and succeeds.
    if (uLength == 0 && requestedOffset <= entry.size) {
        Memory::Write32(fileInfoPtr + DVD_CB_OFFSET_TRANSFERRED, 0);
        Memory::Write32(fileInfoPtr + DVD_CB_OFFSET_STATE, DVD_STATE_END);
        CompleteDvdCancelState();
        return 0;
    }

    // A read past the end of the file (NO100F reads sd2.ini in 32-byte rounded chunks) gets the bytes that
    // exist and zeros after them, with the full length transferred, as a disc read past a file would.
    const uint32_t requested = uLength;
    const uint32_t uOffset = requestedOffset < entry.size ? static_cast<uint32_t>(requestedOffset) : entry.size;
    if (uLength > entry.size - uOffset) {
        uLength = entry.size - uOffset;
    }

    if (requested != 0 && !Memory::Contains(bufferPtr, requested)) {
        return DvdReadFatal(fileInfoPtr, HostPathText(entry.hostPath), offset, requested,
                            "DVD read destination is outside guest memory");
    }

    std::vector<uint8_t> tempBuf;
    DvdReadContract::HostReadFailure failure;
    if (uLength != 0 && !ReadHostFile(entry.hostPath, uOffset, uLength, tempBuf, failure)) {
        return DvdReadFatal(fileInfoPtr, HostPathText(entry.hostPath), offset, uLength,
                            DvdReadContract::Describe(failure));
    }
    tempBuf.resize(requested, 0);
    uLength = requested;
    ApplyXboxText(entry, uOffset, tempBuf);
    // A movie's first read (Bink header): note whether it is the credits, for the credits pill (settings_overlay), and
    // its name for the log's movie lines (vi.cpp).
    if (uOffset == 0 && uLength >= 3 && std::memcmp(tempBuf.data(), "BIK", 3) == 0) {
        const std::string movieName = entry.hostPath.filename().string();
        no100f_game_state::g_creditsMovie.store(no100f_game_state::IsCreditsMovie(movieName), std::memory_order_relaxed);
        no100f_game_state::SetLastMovieName(movieName);
    }
    // Skip intro: the boot logos and the intro movie report a single frame (Bink header, frame count at 0x08 and
    // 0x10), so the game's own player ends them at once. Only their first showing per launch (the title screen's
    // idle loop replays the intro); story cutscenes are untouched.
    if (uOffset == 0 && uLength >= 0x14 && RuntimeConfigFile::SkipIntro()) {
        const std::string path = HostPathText(entry.hostPath);
        static constexpr const char* kIntroMovies[] = {"WBLogo.bik", "THQLogo.bik", "HILogo.bik", "RW4.bik", "Intro.bik"};
        static bool skipped[std::size(kIntroMovies)] = {};
        for (size_t m = 0; m < std::size(kIntroMovies); ++m) {
            const char* name = kIntroMovies[m];
            if (!skipped[m] && path.size() >= std::strlen(name) && path.compare(path.size() - std::strlen(name), std::string::npos, name) == 0 &&
                std::memcmp(tempBuf.data(), "BIK", 3) == 0) {
                skipped[m] = true;
                const uint8_t one[4] = {1, 0, 0, 0};
                std::memcpy(tempBuf.data() + 0x08, one, 4);
                std::memcpy(tempBuf.data() + 0x10, one, 4);
            }
        }
    }

    CopyToGuestAsDma(bufferPtr, tempBuf.data(), uLength);

    Memory::Write32(fileInfoPtr + DVD_CB_OFFSET_TRANSFERRED, uLength);
    Memory::Write32(fileInfoPtr + DVD_CB_OFFSET_STATE, DVD_STATE_END);
    CompleteDvdCancelState();

    return static_cast<int32_t>(uLength);
}

// 0x801CAA30 -> DVDReadAsyncPrio (internal)
// HLE: perform synchronous read and invoke callback immediately.
extern "C" int32_t DVD__ReadAsyncPrio_HLE_8015e74c(uint32_t fileInfoPtr,
                                                   uint32_t bufferPtr,
                                                   int32_t length,
                                                   int32_t offset,
                                                   uint32_t callbackPtr,
                                                   int32_t prio)
{
    const int32_t bytesRead = DVDReadPrio_8015E834(fileInfoPtr, bufferPtr, length, offset, prio);

    QueueDvdCallback(callbackPtr, bytesRead, fileInfoPtr);
    CompleteDvdCancelState();
    return bytesRead >= 0 ? 1 : 0;
}
PPC_NATIVE_OVERRIDE(8010F238, DVD__ReadAsyncPrio_HLE_8015e74c, int32_t,
         (uint32_t f, uint32_t b, int32_t l, int32_t o, uint32_t cb, int32_t p),
         (f, b, l, o, cb, p));

// 0x801CECC0 -> DVDReadAbsAsyncPrio (internal)
// HLE: resolve the absolute disc offset to a host file and read it.
extern "C" int32_t DVD__ReadAbsAsyncPrio_HLE_801628cc(uint32_t cmdBlockPtr,
                                                      uint32_t bufferPtr,
                                                      int32_t length,
                                                      int32_t offset,
                                                      uint32_t callbackPtr,
                                                      int32_t prio)
{
    (void)prio;
    int32_t bytesRead = -1;
    {
        AbsReadResult readInfo;
        const uint32_t requestedLength = length > 0 ? static_cast<uint32_t>(length) : 0;
        const uint32_t absoluteOffset = static_cast<uint32_t>(offset);
        if (length < 0) {
            bytesRead = DvdReadFatal(cmdBlockPtr, "<unmapped DVD offset>", absoluteOffset, 0,
                                     "negative absolute DVD read length");
        } else if (!ResolveAbsRead(absoluteOffset, requestedLength, readInfo)) {
            bytesRead = DvdReadFatal(cmdBlockPtr, "<unmapped DVD offset>", absoluteOffset,
                                     requestedLength,
                                     "absolute DVD read offset is not mapped to a host file");
        } else if (requestedLength != 0 && readInfo.readLength != requestedLength) {
            bytesRead = DvdReadFatal(cmdBlockPtr, HostPathText(readInfo.entry->hostPath),
                                     readInfo.fileOffset, requestedLength,
                                     "requested range extends beyond the indexed DVD file");
        } else if (requestedLength != 0 && !Memory::Contains(bufferPtr, requestedLength)) {
            bytesRead = DvdReadFatal(cmdBlockPtr, HostPathText(readInfo.entry->hostPath),
                                     readInfo.fileOffset, requestedLength,
                                     "DVD read destination is outside guest memory");
        } else {
            std::vector<uint8_t> tempBuf;
            DvdReadContract::HostReadFailure failure;
            if (!ReadHostFile(readInfo.entry->hostPath,
                                            readInfo.fileOffset,
                                            readInfo.readLength,
                                            tempBuf,
                                            failure)) {
                bytesRead = DvdReadFatal(cmdBlockPtr, HostPathText(readInfo.entry->hostPath),
                                         readInfo.fileOffset, readInfo.readLength,
                                         DvdReadContract::Describe(failure));
            } else {
                ApplyXboxText(*readInfo.entry, readInfo.fileOffset, tempBuf);
                CopyToGuestAsDma(bufferPtr, tempBuf.data(), tempBuf.size());
                bytesRead = static_cast<int32_t>(tempBuf.size());
            }
        }

        if (bytesRead >= 0) {
            try {
                Memory::Write32(cmdBlockPtr + DVD_CB_OFFSET_STATE, DVD_STATE_END);
                Memory::Write32(cmdBlockPtr + DVD_CB_OFFSET_TRANSFERRED,
                                static_cast<uint32_t>(bytesRead));
            } catch (const Memory::AccessViolation&) {
            }
        }
    }

    QueueDvdCallback(callbackPtr, bytesRead, cmdBlockPtr);
    CompleteDvdCancelState();
    return bytesRead >= 0 ? 1 : 0;
}
PPC_NATIVE_OVERRIDE(80110FCC, DVD__ReadAbsAsyncPrio_HLE_801628cc, int32_t,
         (uint32_t cb, uint32_t b, int32_t l, int32_t o, uint32_t cbfn, int32_t p),
         (cb, b, l, o, cbfn, p));


// ============================================================================
// Low-Level / Core DVD (The "Magic" Handlers)
// ============================================================================

// 0x801D1230 -> DVDLowInit
extern "C" int32_t DVDLowInit_80164848() {
    // Just ensure init is done
    DVDInit_8015EA1C(); 
    return 1;
}

extern "C" int32_t DVDLowInquiry_80165A30(uint32_t cmdBlockPtr, uint32_t callback)
{
    // HLE: acknowledge the drive is present. Must mark the command block complete
    // (State = 0) or callers polling this address hang waiting for "Busy" to clear.
    if (cmdBlockPtr) {
        Memory::Write32(cmdBlockPtr + DVD_CB_OFFSET_STATE, DVD_STATE_END);
    }
    CompleteDvdCancelState();

    return 1; // Return 1 to indicate the command was successfully issued.
}
PPC_NATIVE_OVERRIDE(8010E800, DVDLowInquiry_80165A30, int32_t, (uint32_t b, uint32_t c), (b, c));

// 0x801D14A0 -> DVDLowReadDiskID
extern "C" int32_t DVDLowReadDiskID_80164AAC(uint32_t diskIdPtr, uint32_t callback) {
    if (diskIdPtr) {
        Memory::Write32(diskIdPtr + 0x00, CurrentDiscGameCode());
        Memory::Write16(diskIdPtr + 0x04, 0x3031);
        Memory::Write8 (diskIdPtr + 0x06, 0x01);
    }
    CompleteDvdCancelState();
    return 1; // Success
}
PPC_NATIVE_OVERRIDE(8010E644, DVDLowReadDiskID_80164AAC, int32_t, (uint32_t p, uint32_t c), (p, c));

// ----------------------------------------------------------------------------
// GameCube SDK: requests not covered above would reach the drive state machine
// (stateReady/stateBusy), which polls the DI registers. Complete them on the spot like the read HLE does.
// ----------------------------------------------------------------------------
static void CompleteGcCommandBlock(uint32_t block, uint32_t transferred, uint32_t callback)
{
    if (block) {
        Memory::Write32(block + DVD_CB_OFFSET_STATE, DVD_STATE_END);
        Memory::Write32(block + DVD_CB_OFFSET_TRANSFERRED, transferred);
    }
    QueueDvdCallback(callback, static_cast<int32_t>(transferred), block);
    CompleteDvdCancelState();
}

// DVDInquiryAsync(DVDCommandBlock*, DVDDriveInfo*, DVDCBCallback): OSInit asks for the drive revision.
extern "C" int32_t DVDInquiryAsync_Gc(uint32_t block, uint32_t info, uint32_t callback)
{
    if (info && Memory::Contains(info, 0x20)) {
        for (uint32_t i = 0; i < 0x20; i += 4) Memory::Write32(info + i, 0);
        Memory::Write16(info + 0x00, 0x0002);      // revisionLevel
        Memory::Write16(info + 0x02, 0x0006);      // deviceCode (retail drive)
        Memory::Write32(info + 0x04, 0x20020402);  // releaseDate
    }
    CompleteGcCommandBlock(block, 0x20, callback);
    return 1;
}
PPC_NATIVE_OVERRIDE(80111318, DVDInquiryAsync_Gc, int32_t, (uint32_t b, uint32_t i, uint32_t c), (b, i, c));

// DVDReadDiskID(DVDCommandBlock*, DVDDiskID*, DVDCBCallback): the disc header is already at 0x80000000.
extern "C" int32_t DVDReadDiskID_Gc(uint32_t block, uint32_t diskId, uint32_t callback)
{
    if (diskId && Memory::Contains(diskId, 0x20)) {
        for (uint32_t i = 0; i < 0x20; i += 4) Memory::Write32(diskId + i, Memory::Read32(0x80000000u + i));
    }
    CompleteGcCommandBlock(block, 0x20, callback);
    return 1;
}
PPC_NATIVE_OVERRIDE(80111244, DVDReadDiskID_Gc, int32_t, (uint32_t b, uint32_t d, uint32_t c), (b, d, c));

extern "C" int32_t DVDCheckDisk_Gc() { return 1; }  // disc present, cover closed
PPC_NATIVE_OVERRIDE(801119E0, DVDCheckDisk_Gc, int32_t, (), ());

// DVD_STATE_END: requests finish as they are issued. The game's IO manager busy-waits on a flag its read
// callback sets and polls this each pass, so deliver queued completions here, as the DI interrupt would.
extern "C" int32_t DVDGetDriveStatus_Gc() {
    DvdProcessPendingCallbacks(nullptr);
    return 0;
}
PPC_NATIVE_OVERRIDE(80111478, DVDGetDriveStatus_Gc, int32_t, (), ());

// NO100F: Bink (ReadKickoff) polls DVDGetCommandBlockStatus and re-issues the same read while the completion
// callback that advances its buffer is still queued. Deliver queued completions first, as the DI interrupt would.
extern "C" int32_t DVDGetCommandBlockStatus_Gc(uint32_t block) {
    DvdProcessPendingCallbacks(nullptr);
    uint32_t state = 0;
    if (!Memory::TryRead32(block + DVD_CB_OFFSET_STATE, state)) return -1;
    return state == 3 ? 1 : static_cast<int32_t>(state);  // DVD_STATE_COVER_CLOSED reads as busy, as in the SDK
}
PPC_NATIVE_OVERRIDE(8011142C, DVDGetCommandBlockStatus_Gc, int32_t, (uint32_t block), (block));

// 0x801D2F20 -> DVDLowRead (And 0x801D2130 UnencryptedRead)
// The game calls this to read the Disk Header (offset 0) or raw data.
extern "C" int32_t DVDLowRead_80166330(uint32_t buffer, uint32_t length, uint32_t offset, uint32_t callback)
{
    const auto finish = [callback](bool succeeded) {
        const auto completion = DvdReadContract::CompletionFor(succeeded);
        InvokeDvdLowCallback(callback, completion.callbackResult);
        CompleteDvdCancelState();
        return completion.returnValue;
    };

    if (length == 0) {
        return finish(true);
    }

    if (offset == 0 && length >= 0x20) {
        if (!Memory::Contains(buffer, length)) {
            ReportDvdReadError("<synthetic disc header>", offset, length,
                               "DVD read destination is outside guest memory");
            return finish(false);
        }
        Memory::Write32(buffer + 0x00, CurrentDiscGameCode());
        Memory::Write16(buffer + 0x04, 0x3031);     // 01
        GxNotifyGuestRamDmaWrite(buffer, length);
        return finish(true);
    }

    AbsReadResult readInfo;
    if (!ResolveAbsRead(offset, length, readInfo)) {
        ReportDvdReadError("<unmapped DVD offset>", offset, length,
                           "absolute DVD read offset is not mapped to a host file");
        return finish(false);
    }
    if (readInfo.readLength != length) {
        ReportDvdReadError(HostPathText(readInfo.entry->hostPath), readInfo.fileOffset, length,
                           "requested range extends beyond the indexed DVD file");
        return finish(false);
    }
    if (!Memory::Contains(buffer, length)) {
        ReportDvdReadError(HostPathText(readInfo.entry->hostPath), readInfo.fileOffset, length,
                           "DVD read destination is outside guest memory");
        return finish(false);
    }

    DvdReadContract::HostReadFailure failure;
    if (!ReadHostFileToGuest(readInfo.entry->hostPath, readInfo.fileOffset, readInfo.readLength, buffer, failure)) {
        ReportDvdReadError(HostPathText(readInfo.entry->hostPath), readInfo.fileOffset,
                           readInfo.readLength, DvdReadContract::Describe(failure));
        return finish(false);
    }
    return finish(true);
}
PPC_NATIVE_OVERRIDE(8010E2EC, DVDLowRead_80166330, int32_t, (uint32_t b, uint32_t l, uint32_t o, uint32_t c), (b, l, o, c));

// UnencryptedRead has the same completion and failure contract as DVDLowRead.
extern "C" int32_t DVDLowUnencryptedRead_80165708(uint32_t b, uint32_t l, uint32_t o, uint32_t c) {
    return DVDLowRead_80166330(b, l, o, c);
}

// ============================================================================
// Other Necessary Stubs
// ============================================================================

extern "C" int32_t DVDCheckDevice_801643FC() { return 1; } // Ready

extern "C" int32_t DVDLowClearCoverInterrupt_80166964(uint32_t cb) { return 1; }

