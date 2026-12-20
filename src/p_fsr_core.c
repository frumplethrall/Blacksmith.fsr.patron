/*
 * Blacksmith/patrons/patron_fsr/src/p_fsr_core.c
 * Sealed Pure-C23 Tier-1 Forge Patron "fsr.v1" (AMD FidelityFX FSR 3.1 / FSR 4).
 *
 * Encapsulation: ZERO Metal, MetalFX, ObjC, AppKit, Vulkan, or Win32 headers.
 * Calls Forge doorways ONLY: "forge.polish.v1" (lifecycle, caps, math, normalize)
 * and "forge.frame.v1" (Anvil emit_polish_fx for direct execution [A1]).
 * Rule 6: ZERO mutable globals.
 */
#include "p_fsr_contract.h"
#include "bs_abi_guest_rpc.h"
#include "bs_forge_runtime_contract.h"
#include "bs_bellows_lock.h"
#include "bs_bellows_mem_ops.h"
#include "bs_forge_display_contract.h"
#include "bs_forge_frame_contract.h"
#include "bs_forge_polish_contract.h"
#include "bs_forge_resource_contract.h"
#include "bs_forge_sync_contract.h"
#include "bs_forge_temper_contract.h"
#include "bs_nibbler.h"
#include "p_fsr_rpc.h"
#include "p_fsr_selftest.h"

#include <string.h>

#define FSR_TAG_SR       1u
#define FSR_TAG_FG       2u
#define P_FSR_MAX_CTXS  16u

typedef struct fsr_ctx_slot {
    uint8_t               in_use;
    uint32_t              tag;
    bs_fx_id              fx_id;
    bs_core_polish_norm_t norm;
} fsr_ctx_slot_t;

typedef struct fsr_patron_ctx {
    bs_forge_services_v1_t                svc;
    const bs_forge_polish_service_v1_t   *polish;
    const bs_forge_frame_service_v1_t    *frame;
    const bs_forge_resource_service_v1_t *res;
    const bs_forge_display_service_v1_t  *disp;
    const bs_forge_sync_service_v1_t     *sync;
    const bs_forge_temper_service_v1_t   *temper;
    bs_nibbler_t                         *nib;
    bs_lock_t                             lock;
    fsr_ctx_slot_t                        ctxs[P_FSR_MAX_CTXS];
    p_fsr_service_v1_t                    service;
    bs_guest_rpc_service_v1_t             rpc_service;
    p_fsr_selftest_t                      selftest;
} fsr_patron_ctx_t;

static void fsr_set_cas(const fsr_patron_ctx_t *s, uint32_t enable, float sharpness) {
    if (!s || !s->polish || !s->polish->vt || !s->polish->vt->pfx_set_owner_cas) return;
    (void)s->polish->vt->pfx_set_owner_cas(s->polish->polish, P_FSR_PATRON_ID, enable, sharpness);
}

static uint32_t fsr_map_quality(uint32_t q) {
    switch (q) {
        case P_FSR_QUALITY_NATIVEAA:          return BS_POLISH_QUAL_NATIVE_AA;
        case P_FSR_QUALITY_QUALITY:           return BS_POLISH_QUAL_QUALITY;
        case P_FSR_QUALITY_BALANCED:          return BS_POLISH_QUAL_BALANCED;
        case P_FSR_QUALITY_PERFORMANCE:       return BS_POLISH_QUAL_PERFORMANCE;
        case P_FSR_QUALITY_ULTRA_PERFORMANCE: return BS_POLISH_QUAL_ULTRA_PERFORMANCE;
        default:                               return BS_POLISH_QUAL_QUALITY;
    }
}

static uint32_t fsr_map_flags(uint32_t ff) {
    uint32_t uf = 0u;
    if (ff & P_FSR_ENABLE_HIGH_DYNAMIC_RANGE) uf |= BS_POLISH_FLAG_HDR;
    if (ff & P_FSR_ENABLE_DEPTH_INVERTED)     uf |= BS_POLISH_FLAG_DEPTH_REVERSED;
    if (ff & P_FSR_ENABLE_AUTO_EXPOSURE)      uf |= BS_POLISH_FLAG_AUTO_EXPOSURE;
    return uf;
}

static int fsr_get_caps(void *ctx, uint32_t *out_sr, uint32_t *out_fg) {
    fsr_patron_ctx_t *s = (fsr_patron_ctx_t *)ctx;
    if (!s || !s->polish) return BS_FORGE_ERR_INVALID;
    uint32_t cf = s->polish->vt->fx_get_caps(s->polish->polish);
    if (out_sr) *out_sr = (cf & BS_CORE_CAP_METALFX_TEMPORAL) ? 1u : 0u;
    if (out_fg) *out_fg = (cf & BS_CORE_CAP_METALFX_FRAME_INTERP) ? 1u : 0u;
    return BS_FORGE_OK;
}

static int fsr_query_render_res(void *ctx, uint32_t disp_w, uint32_t disp_h, uint32_t quality,
                                uint32_t *out_rw, uint32_t *out_rh) {
    fsr_patron_ctx_t *s = (fsr_patron_ctx_t *)ctx;
    if (!s || !s->polish) return BS_FORGE_ERR_INVALID;
    return (s->polish->vt->calc_render_size(disp_w, disp_h, fsr_map_quality(quality),
                                            out_rw, out_rh) == BS_CORE_OK)
               ? BS_FORGE_OK : BS_FORGE_ERR_INVALID;
}

static uint32_t fsr_query_jitter_phase_count(void *ctx, uint32_t render_w, uint32_t disp_w) {
    fsr_patron_ctx_t *s = (fsr_patron_ctx_t *)ctx;
    return (s && s->polish) ? s->polish->vt->jitter_phase_count(render_w, disp_w) : 8u;
}

static void fsr_query_jitter_offset(void *ctx, uint32_t index, uint32_t phase_count,
                                    float *out_x, float *out_y) {
    fsr_patron_ctx_t *s = (fsr_patron_ctx_t *)ctx;
    if (s && s->polish) s->polish->vt->halton_jitter(index, phase_count, out_x, out_y);
}

static int fsr_create_ctx(void *ctx, const p_fsr_create_desc_t *desc, uint32_t *out_handle) {
    fsr_patron_ctx_t *s = (fsr_patron_ctx_t *)ctx;
    if (!s || !s->polish || !desc || !out_handle ||
        desc->max_render_w == 0u || desc->max_render_h == 0u ||
        desc->max_upscale_w == 0u || desc->max_upscale_h == 0u) {
        return BS_FORGE_ERR_INVALID;
    }
    if (s->temper && s->temper->vt && s->temper->vt->validate_tex_dims &&
        !s->temper->vt->validate_tex_dims(s->temper->temper, BS_TEMPER_TEX_DIM_2D,
                                          desc->max_upscale_w, desc->max_upscale_h, 1u)) {
        if (s->nib) bs_nibbler_fault(s->nib, "patron.fsr", BS_NIB_LEVEL_ERROR, "temper_dim_oob",
                                     "fsr_create_ctx", desc->max_upscale_w, desc->max_upscale_h, 0u, NULL, 0u);
        return BS_FORGE_ERR_INVALID;
    }
    *out_handle = 0u;

    uint32_t pf = fsr_map_flags(desc->flags);
    bs_core_fx_desc_t fxd;
    (void)bs_mem_zero(NULL, &fxd, sizeof(fxd));
    fxd.kind                  = desc->is_fg ? BS_CORE_FX_FRAME_INTERP : BS_CORE_FX_TEMPORAL;
    fxd.input_w               = desc->max_render_w;
    fxd.input_h               = desc->max_render_h;
    fxd.output_w              = desc->max_upscale_w;
    fxd.output_h              = desc->max_upscale_h;
    fxd.color_format          = desc->color_mtl_fmt;
    fxd.output_format         = desc->output_mtl_fmt;
    fxd.depth_format          = desc->depth_mtl_fmt;
    fxd.motion_format         = desc->motion_mtl_fmt;
    fxd.color_processing_mode = (pf & BS_POLISH_FLAG_HDR) ? 2u : 0u;
    fxd.auto_exposure         = (pf & BS_POLISH_FLAG_AUTO_EXPOSURE) ? 1u : 0u;
    fxd.sync_init             = 1u;

    bs_lock_lock(&s->lock);
    uint32_t idx = P_FSR_MAX_CTXS;
    for (uint32_t i = 0u; i < P_FSR_MAX_CTXS; i++) {
        if (!s->ctxs[i].in_use) { idx = i; break; }
    }
    if (idx >= P_FSR_MAX_CTXS) {
        bs_lock_unlock(&s->lock);
        return BS_FORGE_ERR_FULL;
    }
    bs_fx_id fid = s->polish->vt->fx_create(s->polish->polish, &fxd);
    if (!BS_FX_ID_IS_VALID(fid)) {
        bs_lock_unlock(&s->lock);
        if (s->nib) bs_nibbler_fault(s->nib, "patron.fsr", BS_NIB_LEVEL_ERROR, "fx_create_failed",
                                     "fsr_create_ctx", fxd.output_w, fxd.output_h, 0u, NULL, desc->is_fg);
        return BS_FORGE_ERR_INVALID;
    }
    s->ctxs[idx].in_use        = 1u;
    s->ctxs[idx].tag           = desc->is_fg ? FSR_TAG_FG : FSR_TAG_SR;
    s->ctxs[idx].fx_id         = fid;
    s->ctxs[idx].norm.input_w  = fxd.input_w;
    s->ctxs[idx].norm.input_h  = fxd.input_h;
    s->ctxs[idx].norm.output_w = fxd.output_w;
    s->ctxs[idx].norm.output_h = fxd.output_h;
    s->ctxs[idx].norm.flags    = pf;
    s->ctxs[idx].norm.reserved = 0u;
    *out_handle                = idx + 1u;
    bs_lock_unlock(&s->lock);
    return BS_FORGE_OK;
}

static void fsr_destroy_ctx(void *ctx, uint32_t h) {
    fsr_patron_ctx_t *s = (fsr_patron_ctx_t *)ctx;
    if (!s || !s->polish || h == 0u || h > P_FSR_MAX_CTXS) return;
    bs_fx_id fid = { 0ull };
    uint32_t sr_left = 0u;
    bs_lock_lock(&s->lock);
    fsr_ctx_slot_t *c = &s->ctxs[h - 1u];
    if (c->in_use) {
        fid = c->fx_id;
        (void)bs_mem_zero(NULL, c, sizeof(*c));
    }
    for (uint32_t i = 0u; i < P_FSR_MAX_CTXS; i++) {
        if (s->ctxs[i].in_use && s->ctxs[i].tag == FSR_TAG_SR) sr_left++;
    }
    bs_lock_unlock(&s->lock);
    if (BS_FX_ID_IS_VALID(fid)) {
        s->polish->vt->fx_destroy(s->polish->polish, fid, 0ull);
    }
    if (sr_left == 0u) fsr_set_cas(s, 0u, 0.0f);
}

static int fsr_prepare_dispatch(void *ctx, const p_fsr_dispatch_desc_t *desc,
                                bs_core_fx_encode_t *out_fx_params) {
    fsr_patron_ctx_t *s = (fsr_patron_ctx_t *)ctx;
    if (!s || !s->polish || !desc || !out_fx_params ||
        desc->ctx_handle == 0u || desc->ctx_handle > P_FSR_MAX_CTXS) {
        return BS_FORGE_ERR_INVALID;
    }
    bs_lock_lock(&s->lock);
    fsr_ctx_slot_t snap = s->ctxs[desc->ctx_handle - 1u];
    bs_lock_unlock(&s->lock);
    if (!snap.in_use || !BS_FX_ID_IS_VALID(snap.fx_id)) return BS_FORGE_ERR_INVALID;

    if (snap.tag == FSR_TAG_SR && !desc->is_fg) {
        fsr_set_cas(s, desc->enable_sharpening, desc->sharpness);
    }

    (void)bs_mem_zero(NULL, out_fx_params, sizeof(*out_fx_params));
    out_fx_params->fx_slot         = BS_POLISH_FX_ID_TAG | (uint32_t)(snap.fx_id.raw & 0xFFFFFFFFull);
    out_fx_params->fx_gen          = (uint32_t)(snap.fx_id.raw >> 32);
    out_fx_params->color_slot      = desc->color_slot;
    out_fx_params->color_gen       = desc->color_gen;
    out_fx_params->prev_color_slot = desc->prev_color_slot;
    out_fx_params->prev_color_gen  = desc->prev_color_gen;
    out_fx_params->output_slot     = desc->output_slot;
    out_fx_params->output_gen      = desc->output_gen;
    out_fx_params->depth_slot      = desc->depth_slot;
    out_fx_params->depth_gen       = desc->depth_gen;
    out_fx_params->motion_slot     = desc->motion_slot;
    out_fx_params->motion_gen      = desc->motion_gen;
    out_fx_params->jitter_x        = desc->jitter_x;
    out_fx_params->jitter_y        = desc->jitter_y;
    out_fx_params->motion_scale_x  = (desc->mv_scale_x != 0.0f) ? desc->mv_scale_x : 1.0f;
    out_fx_params->motion_scale_y  = (desc->mv_scale_y != 0.0f) ? desc->mv_scale_y : 1.0f;
    out_fx_params->pre_exposure    = (desc->pre_exposure > 0.0f) ? desc->pre_exposure : 1.0f;
    out_fx_params->delta_time      = (desc->frame_time_delta_ms > 0.0f) ? (desc->frame_time_delta_ms * 0.001f) : (1.0f / 60.0f);
    out_fx_params->near_plane      = desc->camera_near;
    out_fx_params->far_plane       = desc->camera_far;
    out_fx_params->fov_rad         = desc->camera_fov_y;
    out_fx_params->reset_history   = desc->reset ? 1u : 0u;

    return (s->polish->vt->normalize_fx_encode(&snap.norm, out_fx_params) == BS_CORE_OK)
               ? BS_FORGE_OK : BS_FORGE_ERR_INVALID;
}

static int fsr_execute_direct(void *ctx, struct bs_core_cmd_enc *enc_or_null,
                              const bs_anvil_polish_fx_ids_t *tex_ids,
                              const p_fsr_dispatch_desc_t *desc) {
    fsr_patron_ctx_t *s = (fsr_patron_ctx_t *)ctx;
    if (!s || !s->polish || !s->frame || !s->frame->vt->emit_polish_fx || !s->frame->vt->enc_primary ||
        !tex_ids || !desc) {
        return BS_FORGE_ERR_INVALID;
    }
    const bs_forge_frame_service_v1_t *fs = s->frame;

    bs_core_fx_encode_t fxp;
    int rc = fsr_prepare_dispatch(ctx, desc, &fxp);
    if (rc != BS_FORGE_OK) return rc;

    struct bs_core_cmd_enc *cenc = enc_or_null ? enc_or_null : fs->vt->enc_primary(fs->cmd);
    if (!cenc) return BS_FORGE_ERR_INVALID;

    bs_fx_id fid = { ((uint64_t)fxp.fx_gen << 32) | (uint64_t)(fxp.fx_slot & ~BS_POLISH_FX_ID_TAG) };
    return (fs->vt->emit_polish_fx(fs->anvil, cenc, fid, tex_ids, &fxp) == BS_ANVIL_OK)
               ? BS_FORGE_OK : BS_FORGE_ERR_INVALID;
}

typedef int (*fsr_rpc_fn_t)(fsr_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                            void *out_buf, uint32_t out_cap, uint32_t *out_len);

static int fsr_rpc_get_caps(fsr_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                            void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    (void)in_buf; (void)in_len;
    if (!out_buf || out_cap < (uint32_t)sizeof(p_fsr_rpc_caps_t)) return BS_FORGE_ERR_INVALID;
    p_fsr_rpc_caps_t caps = { 0u, 0u };
    int rc = fsr_get_caps(s, &caps.sr_supported, &caps.fg_supported);
    if (rc != BS_FORGE_OK) return rc;
    (void)bs_mem_copy(NULL, out_buf, out_cap, &caps, sizeof(caps));
    if (out_len) *out_len = (uint32_t)sizeof(caps);
    return BS_FORGE_OK;
}

static int fsr_rpc_query_res(fsr_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                             void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    if (!in_buf || in_len < (uint32_t)sizeof(p_fsr_rpc_res_in_t) ||
        !out_buf || out_cap < (uint32_t)sizeof(p_fsr_rpc_res_out_t)) {
        return BS_FORGE_ERR_INVALID;
    }
    p_fsr_rpc_res_in_t req;
    (void)bs_mem_copy(NULL, &req, sizeof(req), in_buf, sizeof(req));
    p_fsr_rpc_res_out_t rep = { 0u, 0u };
    int rc = fsr_query_render_res(s, req.disp_w, req.disp_h, req.quality,
                                  &rep.render_w, &rep.render_h);
    if (rc != BS_FORGE_OK) return rc;
    (void)bs_mem_copy(NULL, out_buf, out_cap, &rep, sizeof(rep));
    if (out_len) *out_len = (uint32_t)sizeof(rep);
    return BS_FORGE_OK;
}

static int fsr_rpc_query_jphase(fsr_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                                void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    if (!in_buf || in_len < (uint32_t)sizeof(p_fsr_rpc_jphase_in_t) ||
        !out_buf || out_cap < (uint32_t)sizeof(p_fsr_rpc_jphase_out_t)) {
        return BS_FORGE_ERR_INVALID;
    }
    p_fsr_rpc_jphase_in_t req;
    (void)bs_mem_copy(NULL, &req, sizeof(req), in_buf, sizeof(req));
    p_fsr_rpc_jphase_out_t rep = { fsr_query_jitter_phase_count(s, req.render_w, req.disp_w) };
    (void)bs_mem_copy(NULL, out_buf, out_cap, &rep, sizeof(rep));
    if (out_len) *out_len = (uint32_t)sizeof(rep);
    return BS_FORGE_OK;
}

static int fsr_rpc_query_joff(fsr_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                              void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    if (!in_buf || in_len < (uint32_t)sizeof(p_fsr_rpc_joff_in_t) ||
        !out_buf || out_cap < (uint32_t)sizeof(p_fsr_rpc_joff_out_t)) {
        return BS_FORGE_ERR_INVALID;
    }
    p_fsr_rpc_joff_in_t req;
    (void)bs_mem_copy(NULL, &req, sizeof(req), in_buf, sizeof(req));
    p_fsr_rpc_joff_out_t rep = { 0.0f, 0.0f };
    fsr_query_jitter_offset(s, req.index, req.phase_count, &rep.jitter_x, &rep.jitter_y);
    (void)bs_mem_copy(NULL, out_buf, out_cap, &rep, sizeof(rep));
    if (out_len) *out_len = (uint32_t)sizeof(rep);
    return BS_FORGE_OK;
}

static int fsr_rpc_create_ctx(fsr_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                              void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    if (!in_buf || in_len < (uint32_t)sizeof(p_fsr_rpc_create_t) ||
        !out_buf || out_cap < (uint32_t)sizeof(p_fsr_rpc_handle_t)) {
        return BS_FORGE_ERR_INVALID;
    }
    p_fsr_rpc_create_t req;
    (void)bs_mem_copy(NULL, &req, sizeof(req), in_buf, sizeof(req));
    p_fsr_create_desc_t cd = {
        req.is_fg, req.max_render_w, req.max_render_h, req.max_upscale_w, req.max_upscale_h,
        req.flags, req.color_mtl_fmt, req.output_mtl_fmt, req.depth_mtl_fmt, req.motion_mtl_fmt
    };
    p_fsr_rpc_handle_t rep = { 0u };
    int rc = fsr_create_ctx(s, &cd, &rep.handle);
    if (rc != BS_FORGE_OK) return rc;
    (void)bs_mem_copy(NULL, out_buf, out_cap, &rep, sizeof(rep));
    if (out_len) *out_len = (uint32_t)sizeof(rep);
    return BS_FORGE_OK;
}

static int fsr_rpc_destroy_ctx(fsr_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                               void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    (void)out_buf; (void)out_cap; (void)out_len;
    if (!in_buf || in_len < (uint32_t)sizeof(p_fsr_rpc_handle_t)) return BS_FORGE_ERR_INVALID;
    p_fsr_rpc_handle_t req;
    (void)bs_mem_copy(NULL, &req, sizeof(req), in_buf, sizeof(req));
    fsr_destroy_ctx(s, req.handle);
    return BS_FORGE_OK;
}

static int fsr_rpc_prepare_disp(fsr_patron_ctx_t *s, const void *in_buf, uint32_t in_len,
                                void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    if (!in_buf || in_len < (uint32_t)sizeof(p_fsr_rpc_dispatch_t) ||
        !out_buf || out_cap < (uint32_t)sizeof(bs_core_fx_encode_t)) {
        return BS_FORGE_ERR_INVALID;
    }
    p_fsr_rpc_dispatch_t req;
    (void)bs_mem_copy(NULL, &req, sizeof(req), in_buf, sizeof(req));
    p_fsr_dispatch_desc_t dd = {
        req.ctx_handle, req.is_fg, req.color_slot, req.color_gen,
        req.prev_color_slot, req.prev_color_gen, req.output_slot, req.output_gen,
        req.depth_slot, req.depth_gen, req.motion_slot, req.motion_gen,
        req.jitter_x, req.jitter_y, req.mv_scale_x, req.mv_scale_y,
        req.pre_exposure, req.frame_time_delta_ms, req.camera_near, req.camera_far,
        req.camera_fov_y, req.reset, req.enable_sharpening, req.sharpness
    };
    bs_core_fx_encode_t fxp;
    int rc = fsr_prepare_dispatch(s, &dd, &fxp);
    if (rc != BS_FORGE_OK) return rc;
    (void)bs_mem_copy(NULL, out_buf, out_cap, &fxp, sizeof(fxp));
    if (out_len) *out_len = (uint32_t)sizeof(fxp);
    return BS_FORGE_OK;
}

static const fsr_rpc_fn_t kFsrRpcOps[P_FSR_RPC_OP_COUNT] = {
    [P_FSR_RPC_OP_GET_CAPS]           = fsr_rpc_get_caps,
    [P_FSR_RPC_OP_QUERY_RES]          = fsr_rpc_query_res,
    [P_FSR_RPC_OP_QUERY_JITTER_PHASE] = fsr_rpc_query_jphase,
    [P_FSR_RPC_OP_QUERY_JITTER_OFF]   = fsr_rpc_query_joff,
    [P_FSR_RPC_OP_CREATE_CTX]         = fsr_rpc_create_ctx,
    [P_FSR_RPC_OP_DESTROY_CTX]        = fsr_rpc_destroy_ctx,
    [P_FSR_RPC_OP_PREPARE_DISP]       = fsr_rpc_prepare_disp,
};

static int fsr_rpc_call(void *ctx, uint32_t sub_op, const void *in_buf, uint32_t in_len,
                        void *out_buf, uint32_t out_cap, uint32_t *out_len) {
    fsr_patron_ctx_t *s = (fsr_patron_ctx_t *)ctx;
    if (out_len) *out_len = 0u;
    if (!s || sub_op >= P_FSR_RPC_OP_COUNT || !kFsrRpcOps[sub_op]) return BS_FORGE_ERR_INVALID;
    return kFsrRpcOps[sub_op](s, in_buf, in_len, out_buf, out_cap, out_len);
}

static int fsr_patron_init(const bs_forge_services_v1_t *svc, void **out_ctx) {
    if (!svc || !out_ctx || !svc->lookup_service) return BS_FORGE_ERR_INVALID;
    const bs_forge_polish_service_v1_t *ps = bs_forge_lookup_polish_v1(svc);
    if (!ps || !ps->vt->fx_create || !ps->vt->fx_destroy || !ps->vt->fx_get_caps ||
        !ps->vt->calc_render_size || !ps->vt->jitter_phase_count ||
        !ps->vt->halton_jitter || !ps->vt->normalize_fx_encode) {
        return BS_FORGE_ERR_NOENT;
    }

    fsr_patron_ctx_t *s = (fsr_patron_ctx_t *)bs_mem_host_calloc(NULL, 1u, sizeof(*s));
    if (!s) return BS_FORGE_ERR_NOMEM;
    s->svc    = *svc;
    s->polish = ps;
    s->frame  = bs_forge_lookup_frame_v1(svc);
    s->res    = bs_forge_lookup_resource_v1(svc);
    s->disp   = bs_forge_lookup_display_v1(svc);
    s->sync   = bs_forge_lookup_sync_v1(svc);
    s->temper = bs_forge_lookup_temper_v1(svc);
    s->nib    = bs_forge_lookup_nibbler_v1(svc);
    s->lock   = (bs_lock_t)BS_LOCK_INIT;

    s->service.size                     = (uint32_t)sizeof(s->service);
    s->service.abi_version              = BS_FORGE_ABI_VERSION;
    s->service.ctx                      = s;
    s->service.get_caps                 = fsr_get_caps;
    s->service.query_render_res         = fsr_query_render_res;
    s->service.query_jitter_phase_count = fsr_query_jitter_phase_count;
    s->service.query_jitter_offset      = fsr_query_jitter_offset;
    s->service.create_ctx               = fsr_create_ctx;
    s->service.destroy_ctx              = fsr_destroy_ctx;
    s->service.prepare_dispatch         = fsr_prepare_dispatch;
    s->service.execute_direct           = fsr_execute_direct;

    s->rpc_service.size        = (uint32_t)sizeof(s->rpc_service);
    s->rpc_service.abi_version = BS_GUEST_RPC_ABI_V1;
    s->rpc_service.ctx         = s;
    s->rpc_service.call        = fsr_rpc_call;
    s->rpc_service.exec_batch  = NULL;

    if (svc->size >= (uint32_t)sizeof(bs_forge_services_v1_t) && svc->register_capability) {
        bs_cap_desc_v1_t cap = {
            (uint32_t)sizeof(bs_cap_desc_v1_t), BS_CAP_DOMAIN_POLISH,
            "polish.fsr", "fsr.patron.3.1", BS_CAP_VERSION(3u, 1u, 0u),
            BS_CAP_PRIO_DROPIN, BS_FORGE_ABI_VERSION, 0u, &s->service
        };
        (void)svc->register_capability(svc->host_ctx, svc->self_service_id, &cap);
        bs_cap_desc_v1_t rpc_cap = {
            (uint32_t)sizeof(bs_cap_desc_v1_t), BS_CAP_DOMAIN_POLISH,
            P_FSR_RPC_CAP_NAME, "fsr.rpc.3.1", BS_CAP_VERSION(3u, 1u, 0u),
            BS_CAP_PRIO_DROPIN, BS_GUEST_RPC_ABI_V1, 0u, &s->rpc_service
        };
        (void)svc->register_capability(svc->host_ctx, svc->self_service_id, &rpc_cap);
        p_fsr_selftest_register(&s->selftest, svc, &s->service, s->frame, s->res, s->disp, s->sync);
    }

    *out_ctx = s;
    return BS_FORGE_OK;
}

static void fsr_patron_shutdown(void *ctx) {
    fsr_patron_ctx_t *s = (fsr_patron_ctx_t *)ctx;
    if (!s) return;
    p_fsr_selftest_cleanup(&s->selftest);
    fsr_set_cas(s, 0u, 0.0f);
    if (s->polish) {
        bs_lock_lock(&s->lock);
        for (uint32_t i = 0u; i < P_FSR_MAX_CTXS; i++) {
            if (s->ctxs[i].in_use && BS_FX_ID_IS_VALID(s->ctxs[i].fx_id)) {
                s->polish->vt->fx_destroy(s->polish->polish, s->ctxs[i].fx_id, 0ull);
                s->ctxs[i].in_use = 0u;
            }
        }
        bs_lock_unlock(&s->lock);
    }
    bs_mem_host_free(NULL, s);
}

static void *fsr_patron_query_service(void *ctx, const char *service_name) {
    fsr_patron_ctx_t *s = (fsr_patron_ctx_t *)ctx;
    if (!s || !service_name) return NULL;
    if (strcmp(service_name, P_FSR_SERVICE_NAME) == 0) return &s->service;
    if (strcmp(service_name, P_FSR_RPC_CAP_NAME) == 0) return &s->rpc_service;
    return NULL;
}

const bs_forge_services_contract_v1_t *p_fsr_get_contract_v1(void) {
    static const bs_forge_services_contract_v1_t kAbi = {
        (uint32_t)sizeof(bs_forge_services_contract_v1_t),
        BS_FORGE_ABI_VERSION,
        P_FSR_PATRON_ID,
        P_FSR_SERVICE_NAME,
        fsr_patron_init,
        fsr_patron_shutdown,
        NULL,
        NULL,
        fsr_patron_query_service,
        BS_FORGE_PRIO_NORMAL,
        0u,
        "AMD FSR Upscaler Patron"
    };
    return &kAbi;
}
