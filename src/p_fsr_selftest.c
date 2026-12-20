/* fsr.patron/src/p_fsr_selftest.c — Half-res triangle -> real FSR MetalFX upscale. */
#include "p_fsr_selftest.h"
#include "bs_bellows_mem_ops.h"
#include <math.h>
#include <stdio.h>

static float fsr_edge(float ax, float ay, float bx, float by, float px, float py) { return (px - ax) * (by - ay) - (py - ay) * (bx - ax); }

static void fsr_draw_tri(uint8_t *bgra, uint32_t w, uint32_t h, float phase) {
    float cx = (float)w * 0.5f, cy = (float)h * 0.5f, r = ((w < h) ? (float)w : (float)h) * 0.36f, vx[3], vy[3];
    for (int i = 0; i < 3; i++) { float a = phase + (float)i * 2.0943951f - 1.5707963f; vx[i] = cx + cosf(a) * r; vy[i] = cy + sinf(a) * r; }
    float area = fsr_edge(vx[0], vy[0], vx[1], vy[1], vx[2], vy[2]);
    if (area == 0.0f) return;
    float inv = 1.0f / area;
    for (uint32_t y = 0u; y < h; y++) {
        uint8_t *row = bgra + (size_t)y * (size_t)w * 4u;
        for (uint32_t x = 0u; x < w; x++) {
            float px = (float)x + 0.5f, py = (float)y + 0.5f;
            float w0 = fsr_edge(vx[1], vy[1], vx[2], vy[2], px, py) * inv;
            float w1 = fsr_edge(vx[2], vy[2], vx[0], vy[0], px, py) * inv;
            float w2 = fsr_edge(vx[0], vy[0], vx[1], vy[1], px, py) * inv;
            uint8_t *p = row + (size_t)x * 4u;
            if (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f) { p[0] = (uint8_t)(w2 * 255.0f); p[1] = (uint8_t)(w1 * 255.0f); p[2] = (uint8_t)(w0 * 255.0f); p[3] = 0xFFu; }
            else { p[0] = 22u; p[1] = 18u; p[2] = 44u; p[3] = 0xFFu; }
        }
    }
}

static void fsr_clr(const bs_forge_frame_service_v1_t *f, struct bs_core_cmd_enc *enc, bs_tex_id tid, float r) {
    bs_core_pass_desc_t p = { .load_action = BS_CORE_LOAD_CLEAR, .store_action = BS_CORE_STORE_STORE, .clear_rgba = { r, 0.0f, 0.0f, 1.0f } };
    bs_anvil_pass_ids_t pids = { .color_id = tid, .color_requested = 1u };
    f->vt->emit_begin_pass(f->anvil, enc, &p, NULL, &pids); f->vt->emit_end_pass(f->anvil, enc);
}

static bs_tex_id fsr_mk_tex(const bs_forge_resource_service_v1_t *r, uint32_t w, uint32_t h, uint32_t fmt, uint32_t use) {
    bs_core_texture_desc_t td = { .width = w, .height = h, .pixel_format = fmt, .mip_levels = 1u, .sample_count = 1u, .usage_flags = use };
    return r->vt->create_tex(r->res, &td);
}

void p_fsr_selftest_cleanup(void *vctx) {
    p_fsr_selftest_t *st = (p_fsr_selftest_t *)vctx;
    if (!st) return;
    if (st->ctx_h && st->fsr && st->fsr->destroy_ctx) st->fsr->destroy_ctx(st->fsr->ctx, st->ctx_h);
    if (st->res && st->res->vt && st->res->vt->destroy_tex) {
        bs_tex_id ts[4] = { st->in_tex, st->out_tex, st->depth_tex, st->mv_tex };
        for (uint32_t i = 0u; i < 4u; i++) if (BS_TEX_ID_IS_VALID(ts[i])) st->res->vt->destroy_tex(st->res->res, ts[i], 0ull);
    }
    bs_mem_host_free(NULL, st->bgra);
    st->ctx_h = st->in_w = st->in_h = st->out_w = st->out_h = 0u; st->bgra = NULL;
    st->in_tex = st->out_tex = st->depth_tex = st->mv_tex = (bs_tex_id){ 0ull };
}

static int fsr_st_render(void *vctx, const bs_selftest_gfx_frame_req_t *req, bs_tex_id *out_tex,
                         char *label, uint32_t lcap, char *detail, uint32_t dcap) {
    p_fsr_selftest_t *st = (p_fsr_selftest_t *)vctx;
    if (!st || !st->fsr || !st->frame || !st->res || !st->disp || !st->sync || !req || !out_tex || !req->width || !req->height) return -1;
    if (label && lcap) (void)snprintf(label, lcap, "AMD FSR 3.1 Patron (MetalFX)");
    if (st->out_w != req->width || st->out_h != req->height || !st->ctx_h) {
        p_fsr_selftest_cleanup(st);
        uint32_t iw = (req->width / 2u >= 64u) ? (req->width / 2u) : req->width, ih = (req->height / 2u >= 64u) ? (req->height / 2u) : req->height;
        st->in_tex = fsr_mk_tex(st->res, iw, ih, BS_CORE_FMT_BGRA8_UNORM, 1u | 2u | 4u | 8u);
        st->out_tex = fsr_mk_tex(st->res, req->width, req->height, BS_CORE_FMT_BGRA8_UNORM, 1u | 2u | 4u);
        st->depth_tex = fsr_mk_tex(st->res, iw, ih, 55u, 1u | 2u | 4u); st->mv_tex = fsr_mk_tex(st->res, iw, ih, 65u, 1u | 2u | 4u);
        st->bgra = (uint8_t *)bs_mem_host_calloc(NULL, (uint64_t)iw * ih, 4u);
        p_fsr_create_desc_t cd = { 0u, iw, ih, req->width, req->height, P_FSR_ENABLE_DEPTH_INVERTED, BS_CORE_FMT_BGRA8_UNORM, BS_CORE_FMT_BGRA8_UNORM, 55u, 65u };
        if (!BS_TEX_ID_IS_VALID(st->in_tex) || !BS_TEX_ID_IS_VALID(st->out_tex) || !st->bgra || st->fsr->create_ctx(st->fsr->ctx, &cd, &st->ctx_h) != BS_FORGE_OK) { p_fsr_selftest_cleanup(st); if (detail && dcap) (void)snprintf(detail, dcap, "FSR MetalFX temporal scaler creation failed"); return -2; }
        st->in_w = iw; st->in_h = ih; st->out_w = req->width; st->out_h = req->height;
    }
    fsr_draw_tri(st->bgra, st->in_w, st->in_h, req->phase_rad);
    bs_core_upload_tex_desc_t ud = { .width = st->in_w, .height = st->in_h, .bytes_per_row = st->in_w * 4u };
    if (st->res->vt->update_tex(st->res->res, st->in_tex, &ud, st->bgra, st->in_w * st->in_h * 4u) != BS_CORE_OK) return -3;
    struct bs_core_cmd_enc *enc = st->frame->vt->enc_primary(st->frame->cmd);
    st->frame->vt->enc_begin(enc); fsr_clr(st->frame, enc, st->depth_tex, 0.5f); fsr_clr(st->frame, enc, st->mv_tex, 0.0f);
    bs_anvil_polish_fx_ids_t tids = { .color_id = st->in_tex, .output_id = st->out_tex, .depth_id = st->depth_tex, .motion_id = st->mv_tex };
    p_fsr_dispatch_desc_t dd = { .ctx_handle = st->ctx_h, .mv_scale_x = 1.0f, .mv_scale_y = 1.0f, .pre_exposure = 1.0f, .frame_time_delta_ms = 16.666f, .reset = (req->frame_index == 0u) ? 1u : 0u };
    int erc = st->fsr->execute_direct(st->fsr->ctx, enc, &tids, &dd); st->frame->vt->enc_end(enc);
    if (erc != BS_FORGE_OK) { if (detail && dcap) (void)snprintf(detail, dcap, "FSR execute_direct failed (%d)", erc); return -4; }
    uint64_t sub = st->sync->vt->submitted_serial ? st->sync->vt->submitted_serial(st->sync->sync) : 0ull;
    uint64_t s = (sub >= st->seq) ? (sub + 1ull) : (st->seq + 1ull); st->seq = s;
    st->disp->vt->commit_encoders(st->disp->display, &enc, 1u, s);
    *out_tex = st->out_tex;
    if (detail && dcap) (void)snprintf(detail, dcap, "FSR %ux%u -> %ux%u MetalFX Temporal OK", st->in_w, st->in_h, st->out_w, st->out_h);
    return 0;
}

void p_fsr_selftest_register(p_fsr_selftest_t *st, const bs_forge_services_v1_t *svc,
                             const p_fsr_service_v1_t *fsr, const bs_forge_frame_service_v1_t *frame,
                             const bs_forge_resource_service_v1_t *res, const bs_forge_display_service_v1_t *disp,
                             const bs_forge_sync_service_v1_t *sync) {
    if (!st || !svc || !svc->register_capability || !fsr || !frame || !res || !disp || !sync) return;
    st->fsr = fsr; st->frame = frame; st->res = res; st->disp = disp; st->sync = sync;
    st->svc = (bs_selftest_gfx_service_v1_t){ (uint32_t)sizeof(st->svc), BS_SELFTEST_GFX_ABI_V1, st, fsr_st_render, p_fsr_selftest_cleanup };
    bs_cap_desc_v1_t cap = { (uint32_t)sizeof(cap), BS_CAP_DOMAIN_POLISH, "selftest.gfx.fsr", "fsr.selftest.1.0", BS_CAP_VERSION(1u, 0u, 0u), BS_CAP_PRIO_DROPIN, BS_SELFTEST_GFX_ABI_V1, 0u, &st->svc };
    (void)svc->register_capability(svc->host_ctx, svc->self_service_id, &cap);
}
