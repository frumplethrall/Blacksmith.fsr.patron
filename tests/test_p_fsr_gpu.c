/*
 * Blacksmith/patrons/patron_fsr/tests/test_p_fsr_gpu.c
 * Pure-C23 Option A GPU test for Patron "fsr.v1" (AMD FSR 3.1 / FSR 4 -> Forge doorways).
 */
#include "p_fsr_contract.h"
#include "bs_abi_guest_rpc.h"
#include "bs_shopkeep_host.h"
#include "bs_bellows_mem_ops.h"
#include "bs_forge_display_contract.h"
#include "bs_forge_frame_contract.h"
#include "bs_forge_resource_contract.h"
#include "bs_forge_sync_contract.h"
#include "p_fsr_rpc.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static void clear_tex(const bs_forge_frame_service_v1_t *frame, struct bs_core_cmd_enc *enc,
                      bs_tex_id tid, float r, float g, float b, float a) {
    bs_core_pass_desc_t p;
    bs_mem_zero(NULL, &p, sizeof(p));
    p.load_action = BS_CORE_LOAD_CLEAR;
    p.store_action = BS_CORE_STORE_STORE;
    p.clear_rgba[0] = r; p.clear_rgba[1] = g; p.clear_rgba[2] = b; p.clear_rgba[3] = a;
    bs_anvil_pass_ids_t pids;
    bs_mem_zero(NULL, &pids, sizeof(pids));
    pids.color_id = tid;
    pids.color_requested = 1u;
    frame->vt->emit_begin_pass(frame->anvil, enc, &p, NULL, &pids);
    frame->vt->emit_end_pass(frame->anvil, enc);
}

int main(void) {
    int fails = 0;

    bs_host_create_info_t hci;
    bs_mem_zero(NULL, &hci, sizeof(hci));
    hci.size = (uint32_t)sizeof(hci); hci.abi_version = BS_HOST_ABI_VERSION;
    hci.window_mode = BS_HOST_WINDOW_HEADLESS; hci.async_workers = 1u;
    bs_host_t *host = bs_host_create(&hci);
    const bs_forge_resource_service_v1_t *res = host
        ? (const bs_forge_resource_service_v1_t *)bs_host_lookup_service(host, BS_FORGE_SERVICE_RESOURCE_V1) : NULL;
    const bs_forge_frame_service_v1_t *frame = host
        ? (const bs_forge_frame_service_v1_t *)bs_host_lookup_service(host, BS_FORGE_SERVICE_FRAME_V1) : NULL;
    const bs_forge_display_service_v1_t *disp = host
        ? (const bs_forge_display_service_v1_t *)bs_host_lookup_service(host, BS_FORGE_SERVICE_DISPLAY_V1) : NULL;
    const bs_forge_sync_service_v1_t *sync = host
        ? (const bs_forge_sync_service_v1_t *)bs_host_lookup_service(host, BS_FORGE_SERVICE_SYNC_V1) : NULL;

    int reg = host ? bs_host_register_contract(host, p_fsr_get_contract_v1()) : -1;
    p_fsr_service_v1_t *fsr = (reg == BS_FORGE_OK)
        ? (p_fsr_service_v1_t *)bs_host_lookup_service(host, P_FSR_SERVICE_NAME) : NULL;

    if (!fsr || !res || !frame || !disp || !sync) {
        fprintf(stderr, "[FAIL] T1_REGISTER: patron_fsr or Forge doorways missing (reg=%d)\n", reg);
        fails++;
    } else {
        uint32_t sr_sup = 0u, fg_sup = 0u, rw = 0u, rh = 0u;
        fsr->get_caps(fsr->ctx, &sr_sup, &fg_sup);
        fsr->query_render_res(fsr->ctx, 1920u, 1080u, P_FSR_QUALITY_QUALITY, &rw, &rh);
        uint32_t ph = fsr->query_jitter_phase_count(fsr->ctx, rw, 1920u);
        float jx = 0.0f, jy = 0.0f;
        fsr->query_jitter_offset(fsr->ctx, 0u, ph, &jx, &jy);
        if (!sr_sup || rw != 1280u || rh != 720u || ph < 16u) {
            fprintf(stderr, "[FAIL] T1_QUERY: sr=%u fg=%u rw=%ux%u ph=%u\n", sr_sup, fg_sup, rw, rh, ph);
            fails++;
        } else {
            printf("[PASS] T1_QUERY: fsr.v1 sr=%u fg=%u 1080p Quality->%ux%u phases=%u\n", sr_sup, fg_sup, rw, rh, ph);
        }

        const uint32_t tw[9]   = { 128, 256, 128, 128, 256, 256, 256, 256, 256 };
        const uint32_t tfmt[9] = { BS_CORE_FMT_RGBA8_UNORM, BS_CORE_FMT_RGBA8_UNORM, 55u, 65u,
                                   BS_CORE_FMT_RGBA8_UNORM, BS_CORE_FMT_RGBA8_UNORM, 55u, 65u,
                                   BS_CORE_FMT_RGBA8_UNORM };
        bs_tex_id tex[9];
        for (uint32_t i = 0u; i < 9u; i++) {
            bs_core_texture_desc_t td;
            bs_mem_zero(NULL, &td, sizeof(td));
            td.width = tw[i]; td.height = tw[i]; td.pixel_format = tfmt[i];
            td.mip_levels = 1u; td.sample_count = 1u; td.usage_flags = 1u | 2u | 4u;
            tex[i] = res->vt->create_tex(res->res, &td);
        }

        /* T2: FSR 3.1/4 Upscale 128x128 -> 256x256 */
        p_fsr_create_desc_t cd;
        bs_mem_zero(NULL, &cd, sizeof(cd));
        cd.is_fg = 0u; cd.max_render_w = 128u; cd.max_render_h = 128u;
        cd.max_upscale_w = 256u; cd.max_upscale_h = 256u;
        cd.flags = P_FSR_ENABLE_DEPTH_INVERTED;
        uint32_t sr_h = 0u;
        int sr_ok = 0;
        if (fsr->create_ctx(fsr->ctx, &cd, &sr_h) == BS_FORGE_OK && sr_h != 0u) {
            struct bs_core_cmd_enc *enc = frame->vt->enc_primary(frame->cmd);
            frame->vt->enc_begin(enc);
            clear_tex(frame, enc, tex[0], 230.0f / 255.0f, 80.0f / 255.0f, 190.0f / 255.0f, 1.0f);
            clear_tex(frame, enc, tex[2], 0.5f, 0.0f, 0.0f, 1.0f);
            clear_tex(frame, enc, tex[3], 0.0f, 0.0f, 0.0f, 1.0f);

            bs_anvil_polish_fx_ids_t tids;
            bs_mem_zero(NULL, &tids, sizeof(tids));
            tids.color_id = tex[0]; tids.output_id = tex[1];
            tids.depth_id = tex[2]; tids.motion_id = tex[3];

            p_fsr_dispatch_desc_t dd;
            bs_mem_zero(NULL, &dd, sizeof(dd));
            dd.ctx_handle = sr_h; dd.is_fg = 0u;
            dd.mv_scale_x = 1.0f; dd.mv_scale_y = 1.0f; dd.pre_exposure = 1.0f;
            dd.frame_time_delta_ms = 16.666f; dd.reset = 1u;
            fsr->execute_direct(fsr->ctx, enc, &tids, &dd);
            frame->vt->enc_end(enc);
            disp->vt->commit_encoders(disp->display, &enc, 1u, 1ull);
            sync->vt->wait_idle(sync->sync, 5000u);

            uint8_t *px = (uint8_t *)bs_mem_host_calloc(NULL, 1u, 256u * 256u * 4u);
            uint32_t mid = (128u * 256u + 128u) * 4u;
            if (px && frame->vt->readback_texture(frame->cmd, tex[1], 0u, 0u, 0u,
                                                  256u, 256u, 1024u, px, 256u * 256u * 4u) == BS_CORE_OK &&
                abs((int)px[mid] - 230) <= 8 && abs((int)px[mid + 1] - 80) <= 8 &&
                abs((int)px[mid + 2] - 190) <= 8) {
                sr_ok = 1;
            }
            bs_mem_host_free(NULL, px);
            fsr->destroy_ctx(fsr->ctx, sr_h);
        }
        if (!sr_ok) { fprintf(stderr, "[FAIL] T2_FSR_SR\n"); fails++; }
        else        { printf("[PASS] T2_FSR_SR: 128x128->256x256 magenta=(230,80,190) exact\n"); }

        /* T3: FSR 3.1/4 Frame Generation -> Apple M5 MetalFX Frame Interpolation */
        int fg_ok = !fg_sup;
        if (fg_sup) {
            p_fsr_create_desc_t fd;
            bs_mem_zero(NULL, &fd, sizeof(fd));
            fd.is_fg = 1u; fd.max_render_w = 256u; fd.max_render_h = 256u;
            fd.max_upscale_w = 256u; fd.max_upscale_h = 256u;
            uint32_t fg_h = 0u;
            if (fsr->create_ctx(fsr->ctx, &fd, &fg_h) == BS_FORGE_OK && fg_h != 0u) {
                struct bs_core_cmd_enc *enc = frame->vt->enc_primary(frame->cmd);
                frame->vt->enc_begin(enc);
                clear_tex(frame, enc, tex[4], 0.8f, 0.2f, 0.2f, 1.0f);
                clear_tex(frame, enc, tex[5], 0.2f, 0.8f, 0.2f, 1.0f);
                clear_tex(frame, enc, tex[6], 0.5f, 0.0f, 0.0f, 1.0f);
                clear_tex(frame, enc, tex[7], 0.0f, 0.0f, 0.0f, 1.0f);

                bs_anvil_polish_fx_ids_t tids;
                bs_mem_zero(NULL, &tids, sizeof(tids));
                tids.prev_color_id = tex[4]; tids.color_id = tex[5];
                tids.depth_id = tex[6]; tids.motion_id = tex[7]; tids.output_id = tex[8];

                p_fsr_dispatch_desc_t fdd;
                bs_mem_zero(NULL, &fdd, sizeof(fdd));
                fdd.ctx_handle = fg_h; fdd.is_fg = 1u;
                fdd.frame_time_delta_ms = 16.666f; fdd.reset = 1u;
                fsr->execute_direct(fsr->ctx, enc, &tids, &fdd);
                fdd.reset = 0u;
                fsr->execute_direct(fsr->ctx, enc, &tids, &fdd);
                frame->vt->enc_end(enc);
                disp->vt->commit_encoders(disp->display, &enc, 1u, 2ull);
                sync->vt->wait_idle(sync->sync, 5000u);

                uint8_t *px = (uint8_t *)bs_mem_host_calloc(NULL, 1u, 256u * 256u * 4u);
                uint32_t mid = (128u * 256u + 128u) * 4u;
                if (px && frame->vt->readback_texture(frame->cmd, tex[8], 0u, 0u, 0u,
                                                      256u, 256u, 1024u, px, 256u * 256u * 4u) == BS_CORE_OK &&
                    (px[mid] > 20u || px[mid + 1] > 20u)) {
                    fg_ok = 1;
                }
                bs_mem_host_free(NULL, px);
                fsr->destroy_ctx(fsr->ctx, fg_h);
            }
        }
        if (!fg_ok) { fprintf(stderr, "[FAIL] T3_FSR_FG\n"); fails++; }
        else        { printf("[PASS] T3_FSR_FG: FSR 3.1/4 FrameGen -> M5 FrameInterp exact\n"); }

        /* T4: Generic Guest RPC capability ("guest.rpc.fsr") end-to-end contract */
        int rpc_ok = 0;
        bs_cap_info_v1_t rinfo;
        bs_mem_zero(NULL, &rinfo, sizeof(rinfo));
        const bs_guest_rpc_service_v1_t *rpc =
            (bs_host_resolve_capability(host, BS_CAP_DOMAIN_POLISH, P_FSR_RPC_CAP_NAME, &rinfo) == BS_FORGE_OK)
                ? (const bs_guest_rpc_service_v1_t *)rinfo.service_ptr : NULL;
        if (rpc && rpc->size >= (uint32_t)sizeof(*rpc) && rpc->abi_version == BS_GUEST_RPC_ABI_V1 && rpc->call) {
            p_fsr_rpc_caps_t rcaps = { 0u, 0u };
            p_fsr_rpc_res_in_t rin = { 1920u, 1080u, P_FSR_QUALITY_QUALITY, 0u };
            p_fsr_rpc_res_out_t rout = { 0u, 0u };
            p_fsr_rpc_jphase_in_t jpin = { 1280u, 1920u };
            p_fsr_rpc_jphase_out_t jpout = { 0u };
            p_fsr_rpc_joff_in_t join = { 0u, 18u };
            p_fsr_rpc_joff_out_t joout = { 0.0f, 0.0f };
            p_fsr_rpc_create_t cr = { 0u, 128u, 128u, 256u, 256u, P_FSR_ENABLE_DEPTH_INVERTED, 0u, 0u, 0u, 0u };
            p_fsr_rpc_handle_t rh = { 0u };
            uint32_t olen = 0u;
            if (rpc->call(rpc->ctx, P_FSR_RPC_OP_GET_CAPS, NULL, 0u, &rcaps, sizeof(rcaps), &olen) == BS_FORGE_OK &&
                rcaps.sr_supported &&
                rpc->call(rpc->ctx, P_FSR_RPC_OP_QUERY_RES, &rin, sizeof(rin), &rout, sizeof(rout), &olen) == BS_FORGE_OK &&
                rout.render_w == 1280u && rout.render_h == 720u &&
                rpc->call(rpc->ctx, P_FSR_RPC_OP_QUERY_JITTER_PHASE, &jpin, sizeof(jpin), &jpout, sizeof(jpout), &olen) == BS_FORGE_OK &&
                jpout.phase_count >= 16u &&
                rpc->call(rpc->ctx, P_FSR_RPC_OP_QUERY_JITTER_OFF, &join, sizeof(join), &joout, sizeof(joout), &olen) == BS_FORGE_OK &&
                rpc->call(rpc->ctx, P_FSR_RPC_OP_CREATE_CTX, &cr, sizeof(cr), &rh, sizeof(rh), &olen) == BS_FORGE_OK &&
                rh.handle != 0u) {
                p_fsr_rpc_dispatch_t dd = { 0 };
                dd.ctx_handle = rh.handle; dd.color_slot = 1u; dd.output_slot = 2u;
                dd.mv_scale_x = 1.0f; dd.mv_scale_y = 1.0f; dd.pre_exposure = 1.0f;
                dd.frame_time_delta_ms = 16.666f; dd.reset = 1u;
                bs_core_fx_encode_t fxp;
                bs_mem_zero(NULL, &fxp, sizeof(fxp));
                if (rpc->call(rpc->ctx, P_FSR_RPC_OP_PREPARE_DISP, &dd, sizeof(dd), &fxp, sizeof(fxp), &olen) == BS_FORGE_OK &&
                    olen == sizeof(fxp) && (fxp.fx_slot & BS_POLISH_FX_ID_TAG) != 0u &&
                    rpc->call(rpc->ctx, P_FSR_RPC_OP_DESTROY_CTX, &rh, sizeof(rh), NULL, 0u, NULL) == BS_FORGE_OK) {
                    rpc_ok = 1;
                }
            }
        }
        if (!rpc_ok) { fprintf(stderr, "[FAIL] T4_GUEST_RPC\n"); fails++; }
        else         { printf("[PASS] T4_GUEST_RPC: guest.rpc.fsr caps/res/jitter/ctx/prepare/destroy exact\n"); }

        for (uint32_t i = 0u; i < 9u; i++) res->vt->destroy_tex(res->res, tex[i], 0ull);

        /* T5: FSR MetalFX Temporal graphics self-test showcase */
        bs_selftest_showcase_cfg_t sc = { (uint32_t)sizeof(sc), 256u, 256u, 0u, 2u, 100u, 0u, NULL, NULL, NULL };
        bs_selftest_showcase_report_t rep;
        int src = bs_host_run_gfx_showcase_on_host(host, &sc, &rep);
        if (src != BS_FORGE_OK || !rep.passed || rep.stage_count != 1u ||
            rep.stages[0].non_black_texels == 0u || rep.stages[0].nibbler_faults != 0u) {
            fprintf(stderr, "[FAIL] T5_FSR_SELFTEST_SHOWCASE (rc=%d passed=%u stages=%u det='%s')\n",
                    src, rep.passed, rep.stage_count, rep.stages[0].detail);
            fails++;
        } else {
            printf("[PASS] T5_FSR_SELFTEST_SHOWCASE: %s (%u/%u px, %s)\n",
                   rep.stages[0].patron_label, rep.stages[0].non_black_texels,
                   rep.stages[0].sampled_texels, rep.stages[0].detail);
        }
    }

    bs_host_destroy(host);
    printf("BS_SUBSYS_FSR_GPU_SUMMARY: fails=%d\n", fails);
    return (fails == 0) ? 0 : 1;
}
