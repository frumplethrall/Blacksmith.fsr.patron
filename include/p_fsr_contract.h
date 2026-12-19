/*
 * Blacksmith/patrons/patron_fsr/include/p_fsr_contract.h
 * Sealed Pure-C23 API for Optional Patron Plugin "fsr.v1" (AMD FidelityFX FSR 3.1 / FSR 4).
 *
 * Clean-room pure-C23 ABI matching MIT AMD FidelityFX SDK 5-function C API
 * (ffxCreateContext / ffxDestroyContext / ffxConfigure / ffxQuery / ffxDispatch),
 * backed by forge_polish + forge_frame (Anvil -> Core Lane 5 MetalFX & Apple M5 Frame Interpolation).
 *
 * ZERO Metal, MetalFX, ObjC, AppKit, Vulkan, Core HAL, or Win32 headers.
 * ZERO static inline functions. ZERO mutable globals (Rule 6).
 * Exports strictly ONE Patron contract getter: p_fsr_get_contract_v1().
 */
#ifndef P_FSR_CONTRACT_H
#define P_FSR_CONTRACT_H

#include "bs_abi_gpu_wire.h"
#include "bs_forge_services_contract.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct bs_core_cmd_enc;
struct bs_anvil_polish_fx_ids;

#define P_FSR_PATRON_ID    60u
#define P_FSR_SERVICE_NAME "fsr.v1"

#define P_FSR_QUALITY_NATIVEAA          0u
#define P_FSR_QUALITY_QUALITY           1u
#define P_FSR_QUALITY_BALANCED          2u
#define P_FSR_QUALITY_PERFORMANCE       3u
#define P_FSR_QUALITY_ULTRA_PERFORMANCE 4u

#define P_FSR_ENABLE_HIGH_DYNAMIC_RANGE      (1u << 0)
#define P_FSR_ENABLE_DISPLAY_RES_MV          (1u << 1)
#define P_FSR_ENABLE_MV_JITTER_CANCELLATION  (1u << 2)
#define P_FSR_ENABLE_DEPTH_INVERTED          (1u << 3)
#define P_FSR_ENABLE_DEPTH_INFINITE          (1u << 4)
#define P_FSR_ENABLE_AUTO_EXPOSURE           (1u << 5)

typedef struct p_fsr_create_desc {
    uint32_t is_fg;          /* 0 = Upscale (FSR 3.1/4 SR), 1 = FrameGeneration */
    uint32_t max_render_w;
    uint32_t max_render_h;
    uint32_t max_upscale_w;
    uint32_t max_upscale_h;
    uint32_t flags;          /* P_FSR_ENABLE_* */
    uint32_t color_mtl_fmt;
    uint32_t output_mtl_fmt;
    uint32_t depth_mtl_fmt;
    uint32_t motion_mtl_fmt;
} p_fsr_create_desc_t;

typedef struct p_fsr_dispatch_desc {
    uint32_t ctx_handle;
    uint32_t is_fg;
    uint32_t color_slot;
    uint32_t color_gen;
    uint32_t prev_color_slot;
    uint32_t prev_color_gen;
    uint32_t output_slot;
    uint32_t output_gen;
    uint32_t depth_slot;
    uint32_t depth_gen;
    uint32_t motion_slot;
    uint32_t motion_gen;
    float    jitter_x;
    float    jitter_y;
    float    mv_scale_x;
    float    mv_scale_y;
    float    pre_exposure;
    float    frame_time_delta_ms;
    float    camera_near;
    float    camera_far;
    float    camera_fov_y;
    uint32_t reset;
    uint32_t enable_sharpening;
    float    sharpness;
} p_fsr_dispatch_desc_t;

typedef struct p_fsr_service_v1 {
    uint32_t size;
    uint32_t abi_version;
    void    *ctx;

    int      (*get_caps)(void *ctx, uint32_t *out_sr_supported, uint32_t *out_fg_supported);
    int      (*query_render_res)(void *ctx, uint32_t disp_w, uint32_t disp_h, uint32_t quality,
                                 uint32_t *out_render_w, uint32_t *out_render_h);
    uint32_t (*query_jitter_phase_count)(void *ctx, uint32_t render_w, uint32_t disp_w);
    void     (*query_jitter_offset)(void *ctx, uint32_t index, uint32_t phase_count,
                                    float *out_x, float *out_y);
    int      (*create_ctx)(void *ctx, const p_fsr_create_desc_t *desc, uint32_t *out_handle);
    void     (*destroy_ctx)(void *ctx, uint32_t handle);
    int      (*prepare_dispatch)(void *ctx, const p_fsr_dispatch_desc_t *desc,
                                 bs_core_fx_encode_t *out_fx_params);
    int      (*execute_direct)(void *ctx, struct bs_core_cmd_enc *enc_or_null,
                               const struct bs_anvil_polish_fx_ids *tex_ids,
                               const p_fsr_dispatch_desc_t *desc);
} p_fsr_service_v1_t;

const bs_forge_services_contract_v1_t *p_fsr_get_contract_v1(void);

#ifdef __cplusplus
}
#endif

#endif /* P_FSR_CONTRACT_H */
