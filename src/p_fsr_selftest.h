/* fsr.patron/src/p_fsr_selftest.h — Real FSR MetalFX Temporal self-test. */
#ifndef P_FSR_SELFTEST_H
#define P_FSR_SELFTEST_H
#include "bs_abi_selftest.h"
#include "bs_forge_display_contract.h"
#include "bs_forge_frame_contract.h"
#include "bs_forge_resource_contract.h"
#include "bs_forge_services_contract.h"
#include "bs_forge_sync_contract.h"
#include "p_fsr_contract.h"

typedef struct p_fsr_selftest {
    const p_fsr_service_v1_t *fsr; const bs_forge_frame_service_v1_t *frame;
    const bs_forge_resource_service_v1_t *res; const bs_forge_display_service_v1_t *disp;
    const bs_forge_sync_service_v1_t *sync; bs_selftest_gfx_service_v1_t svc;
    uint32_t ctx_h, in_w, in_h, out_w, out_h; uint64_t seq;
    bs_tex_id in_tex, out_tex, depth_tex, mv_tex; uint8_t *bgra;
} p_fsr_selftest_t;

void p_fsr_selftest_register(p_fsr_selftest_t *st, const bs_forge_services_v1_t *svc,
                             const p_fsr_service_v1_t *fsr, const bs_forge_frame_service_v1_t *frame,
                             const bs_forge_resource_service_v1_t *res, const bs_forge_display_service_v1_t *disp,
                             const bs_forge_sync_service_v1_t *sync);
void p_fsr_selftest_cleanup(void *vctx);
#endif
