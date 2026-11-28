#ifndef DOLPHIN_GXAURORA_H
#define DOLPHIN_GXAURORA_H

#include <dolphin/types.h>

#if __cplusplus
extern "C" {
#endif

//
// Subcommands for GX_LOAD_AURORA.
//

/**
 * Sets the actual render viewport in native framebuffer coordinates.
 * Must be followed by six f32 values: left, top, width, height, nearz, farz.
 */
#define GX_LOAD_AURORA_VIEWPORT_RENDER 0x0001

/**
 * Sets the actual render scissor in native framebuffer coordinates.
 * Must be followed by four u32 values: left, top, width, height.
 */
#define GX_LOAD_AURORA_SCISSOR_RENDER 0x0002

/**
 * Aurora equivalent of CP_REG_ARRAYBASE_ID: sets the base address and size of a vertex array.
 * This command must be followed by a 64-bit memory address, 32-bit size, 1-byte little-endian flag,
 * a 64-bit guest-write generation (the value of the array's bytes at publish time; see
 * guest_write_generation in gfx/common.hpp), and a 64-bit content hash of the array's first 64
 * bytes (0 when the publish was not sampled; see hash_first_64_bytes). The index of the vertex
 * array is given by the lowest 4 bits of the command ID,
 * e.g. writing GX_LOAD_AURORA_ARRAYBASE + 5 will set the vertex array for the sixth vertex attribute.
 * To set strides, use the normal CP_REG_ARRAYSTRIDE_ID register.
 */
#define GX_LOAD_AURORA_ARRAYBASE 0x0010

/**
 * Pushes a debug group to the backend graphics API. These may show in debugging tools such as RenderDoc.
 * Must be followed by a u16 string length and that many UTF-8 characters (no null terminator required).
 * It is considered an error to have unpopped debug groups at the end of the frame. They will be automatically cleared.
 */
#define GX_LOAD_AURORA_DEBUG_GROUP_PUSH 0x0020

/**
 * Pops a previously pushed debug group.
 * Followed by nothing.
 */
#define GX_LOAD_AURORA_DEBUG_GROUP_POP 0x0021

/**
 * Sends a debug marker to the backend graphics API.
 * Must be followed by a u16 string length and that many UTF-8 characters (no null terminator required).
 */
#define GX_LOAD_AURORA_DEBUG_MARKER_INSERT 0x0022

#define GX_LOAD_AURORA_TEXOBJ 0x0030

#define GX_LOAD_AURORA_TLUT 0x0031

#define GX_LOAD_AURORA_DESTROY_TEXOBJ 0x0032

#define GX_LOAD_AURORA_DESTROY_TLUT 0x0033

#define GX_LOAD_AURORA_DESTROY_COPY_TEX 0x0034

#define GX_LOAD_AURORA_INVALIDATE_TEX_ALL 0x0035


/*
 * Debug marker stuff
 */

/**
 * Pushes a debug group to the backend graphics API. These may show in debugging tools such as RenderDoc.
 * It is considered an error to have unpopped debug groups at the end of the frame. They will be automatically cleared.
 */
void GXPushDebugGroup(const char* label);

/**
 * Pop a debug group previously pushed via GXPushDebugGroup().
 */
void GXPopDebugGroup();

/**
 * Sends a debug marker to the backend graphics API. These may show in debugging tools such as RenderDoc.
 */
void GXInsertDebugMarker(const char* label);

typedef enum _AuroraViewportPolicy {
  AURORA_VIEWPORT_FIT = 0,     // Preserve logical aspect in the content framebuffer
  AURORA_VIEWPORT_STRETCH = 1, // Match content framebuffer aspect to the native surface
  AURORA_VIEWPORT_NATIVE = 2,  // Use active framebuffer pixels directly
  AURORA_VIEWPORT_16_9 = 3,    // Fixed 16:9 content with bars on other surfaces
} AuroraViewportPolicy;

/**
 * Configures content framebuffer sizing and how GXSetViewport/GXSetScissor parameters are applied to rendering.
 * When AURORA_VIEWPORT_NATIVE is used, GXSetTexCopySrc/GXSetTexCopyDst will use native framebuffer resolution.
 */
void AuroraSetViewportPolicy(AuroraViewportPolicy policy);
// AURORA_VIEWPORT_16_9 with another fixed content aspect (2.39:1 for a cinematic picture).
void AuroraSetViewportFixedAspect(float aspect);
// Widen cameras (perspective, and screen-sized orthographic) set up for 16:9 to this aspect
// (0 = off), for a screen the picture fills that is wider than 16:9.
void AuroraSetWidePerspectiveAspect(float aspect);
// Copies that patch part of a texture (animated tiles: spinning coins...) on or off.
void AuroraSetTexturePatches(bool enabled);
// GX decoding time, renderer-lock wait and draw count since the last call (profiling).
void AuroraTakeGxStats(uint64_t* processNanos, uint64_t* lockNanos, uint64_t* draws);
// Time spent processing GX commands since start (Windows and Switch always, elsewhere NO100F_LOG_FPS
// only; else 0), and the part of it spent waiting for the renderer lock.
uint64_t AuroraGxProcessNanosTotal(void);
uint64_t AuroraGxLockNanosTotal(void);
// Per-stage gx timer totals since start (NO100F_STAGE_TIMERS; all zero while the timers are off).
void AuroraStageTimerTotals(uint64_t* admitNs, uint64_t* resolveNs, uint64_t* uploadNs,
                            uint64_t* uniformNs, uint64_t* recordNs, uint64_t* bboxNs);
// GXCopyTex calls and the new GPU textures they needed, since the last call (profiling).
void AuroraTakeCopyStats(uint64_t* copies, uint64_t* creates);

/*
 * The decode thread (Switch Diagnostics "cpthread"; see lib/gx/fifo.cpp). What a game-thread
 * wait on the decode thread counts under, for the [cpwait] line. First-named site wins while
 * waits nest, so an outer wait keeps its name.
 */
typedef enum _AuroraGxWaitSite {
  AURORA_GX_WAIT_OTHER = 0,
  AURORA_GX_WAIT_QUEUE,
  AURORA_GX_WAIT_END_FRAME,
  AURORA_GX_WAIT_COPY_DISP,
  AURORA_GX_WAIT_COPY_TEX,
  AURORA_GX_WAIT_COPY_SETUP,
  AURORA_GX_WAIT_DRAW_DONE,
  AURORA_GX_WAIT_DRAW_SYNC,
  AURORA_GX_WAIT_BBOX,
  AURORA_GX_WAIT_SITE_COUNT,
} AuroraGxWaitSite;

/**
 * Waits until the decode thread has decoded what sync mode would have decoded by now (see
 * fifo::sync). A no-op while the decode thread is off.
 */
void AuroraGxSync(void);

/**
 * Names the wait site for waits on the decode thread until the returned previous site is
 * restored with AuroraGxEndWaitSite (first-named site wins while waits nest).
 */
AuroraGxWaitSite AuroraGxBeginWaitSite(AuroraGxWaitSite site);
void AuroraGxEndWaitSite(AuroraGxWaitSite previous);

/**
 * The decode thread's kernel handle while it runs, on Switch; 0 elsewhere and while no decode
 * thread runs. For the guest profiler's sampler, which must sample the decode thread too.
 */
uint32_t AuroraGxDecodeThreadHandle(void);

/** True from the frame the decode thread took over (game thread only). */
int AuroraGxDecodeThreadActive(void);

/*
 * Decode-thread counter totals (NO100F_STAGE_TIMERS; all zero while the timers are off). The
 * arrays are indexed by AuroraGxWaitSite. cpbatch is what the decode thread spent decoding
 * (plus what it spent waiting for the frame worker to seal the frame, and the bytes it decoded);
 * cpwait is what the game thread spent waiting on the decode thread, per site; cpsync is how
 * many syncs and finishes ran, per site. cpSyncPosNs/cpSyncPosCount accumulate, per site,
 * the elapsed time from the last end_frame boundary to each sync and how many syncs ran, so
 * the [cpsyncpos] line can print each site's mean position as a fraction of the frame.
 * cpprobe counts array publish-vs-upload generation
 * mismatches found at decode time (live stream and display-list replays separately) and how
 * many bytes they covered; valveTrips counts the one-off drains the valve forced (live-stream
 * record-time trips and decode-time trips together). hashGuard counts the sampled 64-byte
 * content checks at decode time (checked, and live-stream vs display-list mismatches).
 * xfSnapshotWraps counts the B1 snapshot ring wraps (patch 16).
 */
typedef struct _AuroraCpThreadStats {
  uint64_t cpbatchDecodeNs;
  uint64_t cpbatchSealedWaitNs;
  uint64_t cpbatchBytes;
  uint64_t cpwaitNs[AURORA_GX_WAIT_SITE_COUNT];
  uint64_t cpsyncCount[AURORA_GX_WAIT_SITE_COUNT];
  uint64_t cpSyncPosNs[AURORA_GX_WAIT_SITE_COUNT];
  uint64_t cpSyncPosCount[AURORA_GX_WAIT_SITE_COUNT];
  uint64_t probeLiveMismatches;
  uint64_t probeLiveBytes;
  uint64_t probeDlMismatches;
  uint64_t probeDlBytes;
  uint64_t valveTrips;
  uint64_t hashGuardChecked;
  uint64_t hashGuardLiveMismatches;
  uint64_t hashGuardDlMismatches;
  uint64_t xfSnapshotWraps;
} AuroraCpThreadStats;
void AuroraCpThreadTotals(AuroraCpThreadStats* out);

/** Counts one B1 snapshot-ring wrap (patch 16): the wrap in SnapshotXfArray, for the [cpbatch] line. */
void AuroraGxNoteXfSnapshotWrap(void);

/**
 * Retrieves the current content framebuffer size.
 */
void AuroraGetRenderSize(u32* width, u32* height);

/** The game's visible picture within the content framebuffer: its visible EFB lines, scaled. */
void AuroraGetPictureSize(u32* width, u32* height);

/** Retrieves the current native presentation-surface size, ignoring the GX sizing policy. */
void AuroraGetSurfaceSize(u32* width, u32* height);

/**
 * Sets the actual render viewport in native framebuffer coordinates.
 * Overrides the automatically scaled values set by the logical GXSetViewport.
 */
void GXSetViewportRender(f32 left, f32 top, f32 wd, f32 ht, f32 nearz, f32 farz);

/**
 * Sets the actual render scissor in native framebuffer coordinates.
 * Overrides the automatically scaled values set by the logical GXSetScissor.
 */
void GXSetScissorRender(u32 left, u32 top, u32 wd, u32 ht);

/** Maps the logical GX viewport and scissor into a centered safe area, for fixed-aspect UI bridges. */
void GXSetViewportScissorRenderSafeArea(f32 aspect);

/** Restores the viewport and scissor from logical GX state after GXSetViewportScissorRenderSafeArea. */
void GXRestoreViewportScissorRender(void);

/** Sets the texture-copy source in active render-target coordinates, for bridges that already
 *  resolved VI/window scaling. */
void GXSetTexCopySrcRender(u16 left, u16 top, u16 wd, u16 ht);

/**
 * Create an offscreen framebuffer and switch rendering to it.
 * All subsequent GX rendering will target this framebuffer until GXRestoreFrameBuffer() is called.
 * Use GXCopyTex to resolve the offscreen content into a texture.
 */
void GXCreateFrameBuffer(u32 width, u32 height);

/**
 * Restore rendering to the main EFB framebuffer.
 * Must be called after GXCreateFrameBuffer() to resume normal rendering.
 */
void GXRestoreFrameBuffer(void);

void GXApplyBPReg(u8 reg, u32 value);

#if __cplusplus
}
#endif

#if defined(__cplusplus)
/** RAII wrapper for AuroraGxBeginWaitSite / AuroraGxEndWaitSite. Game thread only. */
class AuroraGxWaitSiteScope {
public:
  explicit AuroraGxWaitSiteScope(AuroraGxWaitSite site) : m_previous(AuroraGxBeginWaitSite(site)) {}
  ~AuroraGxWaitSiteScope() { AuroraGxEndWaitSite(m_previous); }
  AuroraGxWaitSiteScope(const AuroraGxWaitSiteScope&) = delete;
  AuroraGxWaitSiteScope& operator=(const AuroraGxWaitSiteScope&) = delete;

private:
  AuroraGxWaitSite m_previous;
};
#endif

#endif
