/*
 * fsr.patron/wine/p_fsr_rpc.h
 * Pure-C23 fixed-width Guest RPC wire contract for "guest.rpc.fsr".
 * Shared strictly between fsr.patron (macOS arm64) and its bundled Windows PE DLL
 * (amd_fidelityfx_vk.dll). ZERO static inline, ZERO Blacksmith repo internals.
 */
#ifndef P_FSR_RPC_H
#define P_FSR_RPC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define P_FSR_RPC_CAP_NAME "guest.rpc.fsr"

enum p_fsr_rpc_op {
    P_FSR_RPC_OP_GET_CAPS           = 1u,
    P_FSR_RPC_OP_QUERY_RES          = 2u,
    P_FSR_RPC_OP_QUERY_JITTER_PHASE = 3u,
    P_FSR_RPC_OP_QUERY_JITTER_OFF   = 4u,
    P_FSR_RPC_OP_CREATE_CTX         = 5u,
    P_FSR_RPC_OP_DESTROY_CTX        = 6u,
    P_FSR_RPC_OP_PREPARE_DISP       = 7u,
    P_FSR_RPC_OP_COUNT              = 8u,
};

typedef struct p_fsr_rpc_caps {
    uint32_t sr_supported;
    uint32_t fg_supported;
} p_fsr_rpc_caps_t;
_Static_assert(sizeof(p_fsr_rpc_caps_t) == 8u, "p_fsr_rpc_caps_t ABI size");

typedef struct p_fsr_rpc_res_in {
    uint32_t disp_w;
    uint32_t disp_h;
    uint32_t quality;
    uint32_t reserved;
} p_fsr_rpc_res_in_t;
_Static_assert(sizeof(p_fsr_rpc_res_in_t) == 16u, "p_fsr_rpc_res_in_t ABI size");

typedef struct p_fsr_rpc_res_out {
    uint32_t render_w;
    uint32_t render_h;
} p_fsr_rpc_res_out_t;
_Static_assert(sizeof(p_fsr_rpc_res_out_t) == 8u, "p_fsr_rpc_res_out_t ABI size");

typedef struct p_fsr_rpc_jphase_in {
    uint32_t render_w;
    uint32_t disp_w;
} p_fsr_rpc_jphase_in_t;
_Static_assert(sizeof(p_fsr_rpc_jphase_in_t) == 8u, "p_fsr_rpc_jphase_in_t ABI size");

typedef struct p_fsr_rpc_jphase_out {
    uint32_t phase_count;
} p_fsr_rpc_jphase_out_t;
_Static_assert(sizeof(p_fsr_rpc_jphase_out_t) == 4u, "p_fsr_rpc_jphase_out_t ABI size");

typedef struct p_fsr_rpc_joff_in {
    uint32_t index;
    uint32_t phase_count;
} p_fsr_rpc_joff_in_t;
_Static_assert(sizeof(p_fsr_rpc_joff_in_t) == 8u, "p_fsr_rpc_joff_in_t ABI size");

typedef struct p_fsr_rpc_joff_out {
    float jitter_x;
    float jitter_y;
} p_fsr_rpc_joff_out_t;
_Static_assert(sizeof(p_fsr_rpc_joff_out_t) == 8u, "p_fsr_rpc_joff_out_t ABI size");

typedef struct p_fsr_rpc_handle {
    uint32_t handle;
} p_fsr_rpc_handle_t;
_Static_assert(sizeof(p_fsr_rpc_handle_t) == 4u, "p_fsr_rpc_handle_t ABI size");

typedef struct p_fsr_rpc_create {
    uint32_t is_fg;
    uint32_t max_render_w;
    uint32_t max_render_h;
    uint32_t max_upscale_w;
    uint32_t max_upscale_h;
    uint32_t flags;
    uint32_t color_mtl_fmt;
    uint32_t output_mtl_fmt;
    uint32_t depth_mtl_fmt;
    uint32_t motion_mtl_fmt;
} p_fsr_rpc_create_t;
_Static_assert(sizeof(p_fsr_rpc_create_t) == 40u, "p_fsr_rpc_create_t ABI size");

typedef struct p_fsr_rpc_dispatch {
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
} p_fsr_rpc_dispatch_t;
_Static_assert(sizeof(p_fsr_rpc_dispatch_t) == 96u, "p_fsr_rpc_dispatch_t ABI size");

#ifdef __cplusplus
}
#endif

#endif /* P_FSR_RPC_H */
