/*
 * fsr.patron/wine/p_fsr_pe.c
 * Thin Windows PE (ARM64EC / x64) AMD FidelityFX SDK 5-function C ABI shim
 * (amd_fidelityfx_vk.dll).
 *
 * Clean-room pure-C23 implementation matching MIT AMD FidelityFX API
 * (ffxCreateContext, ffxDestroyContext, ffxConfigure, ffxQuery, ffxDispatch).
 * Bridges into fsr.patron via Blacksmith SDK bs_wine_patron_bridge ("guest.rpc.fsr")
 * and splices MetalFX commands via vulkan-1.dll interop. ZERO CRT mem/heap relocs.
 */
#include "bs_wine_patron_bridge.h"
#include "bs_abi_gpu_wire.h"
#include "p_fsr_rpc.h"

#include <stdint.h>

#define FFX_API_RETURN_OK              0u
#define FFX_API_RETURN_ERROR           1u
#define FFX_API_RETURN_ERROR_PARAMETER 3u

#define FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE                          0x00010000ull
#define FFX_API_DISPATCH_DESC_TYPE_UPSCALE                                0x00010001ull
#define FFX_API_QUERY_DESC_TYPE_UPSCALE_GETRENDERRESOLUTIONFROMQUALITYMODE 0x00010003ull
#define FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTERPHASECOUNT               0x00010004ull
#define FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTEROFFSET                   0x00010005ull
#define FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION                  0x00020001ull
#define FFX_API_QUERY_DESC_TYPE_GET_VERSIONS                              4ull

typedef uint32_t ffxReturnCode_t;
typedef void    *ffxContext;

typedef struct ffxApiHeader {
    uint64_t             type;
    struct ffxApiHeader *pNext;
} ffxApiHeader;

typedef struct ffxApiDimensions2D {
    uint32_t width;
    uint32_t height;
} ffxApiDimensions2D;

typedef struct ffxApiFloatCoords2D {
    float x;
    float y;
} ffxApiFloatCoords2D;

typedef struct ffxApiResourceDescription {
    uint32_t type;
    uint32_t format;
    uint32_t width;
    uint32_t height;
    uint32_t depth;
    uint32_t mipCount;
    uint32_t flags;
    uint32_t usage;
} ffxApiResourceDescription;

typedef struct ffxApiResource {
    void                     *resource;
    ffxApiResourceDescription description;
    uint32_t                  state;
} ffxApiResource;

typedef struct ffxCreateContextDescUpscale {
    ffxApiHeader       header;
    uint32_t           flags;
    ffxApiDimensions2D maxRenderSize;
    ffxApiDimensions2D maxUpscaleSize;
    void              *fpMessage;
} ffxCreateContextDescUpscale;

typedef struct ffxCreateContextDescFrameGeneration {
    ffxApiHeader       header;
    uint32_t           flags;
    ffxApiDimensions2D displaySize;
    ffxApiDimensions2D maxRenderSize;
    uint32_t           backBufferFormat;
} ffxCreateContextDescFrameGeneration;

typedef struct ffxDispatchDescUpscale {
    ffxApiHeader        header;
    void               *commandList;
    ffxApiResource      color;
    ffxApiResource      depth;
    ffxApiResource      motionVectors;
    ffxApiResource      exposure;
    ffxApiResource      reactive;
    ffxApiResource      transparencyAndComposition;
    ffxApiResource      output;
    ffxApiFloatCoords2D jitterOffset;
    ffxApiFloatCoords2D motionVectorScale;
    ffxApiDimensions2D  renderSize;
    ffxApiDimensions2D  upscaleSize;
    uint8_t             enableSharpening;
    float               sharpness;
    float               frameTimeDelta;
    float               preExposure;
    uint8_t             reset;
    float               cameraNear;
    float               cameraFar;
    float               cameraFovAngleVertical;
    float               viewSpaceToMetersFactor;
    uint32_t            flags;
} ffxDispatchDescUpscale;

typedef struct ffxQueryDescUpscaleGetRenderResolutionFromQualityMode {
    ffxApiHeader header;
    uint32_t     displayWidth;
    uint32_t     displayHeight;
    uint32_t     qualityMode;
    uint32_t    *pOutRenderWidth;
    uint32_t    *pOutRenderHeight;
} ffxQueryDescUpscaleGetRenderResolutionFromQualityMode;

typedef struct ffxQueryDescUpscaleGetJitterPhaseCount {
    ffxApiHeader header;
    uint32_t     renderWidth;
    uint32_t     displayWidth;
    int32_t     *pOutPhaseCount;
} ffxQueryDescUpscaleGetJitterPhaseCount;

typedef struct ffxQueryDescUpscaleGetJitterOffset {
    ffxApiHeader header;
    int32_t      index;
    int32_t      phaseCount;
    float       *pOutX;
    float       *pOutY;
} ffxQueryDescUpscaleGetJitterOffset;

typedef struct ffxQueryDescGetVersions {
    ffxApiHeader header;
    uint64_t     createDescType;
    void        *device;
    uint64_t    *outputCount;
    uint64_t    *versionIds;
    const char **versionNames;
} ffxQueryDescGetVersions;

typedef struct p_fsr_pe_ctx {
    uint32_t forge_handle;
    uint32_t is_fg;
} p_fsr_pe_ctx_t;

static bs_wine_patron_client_t g_client;

static int fsr_ensure_bound(int need_vk) {
    if (bs_wine_patron_bind(&g_client, P_FSR_RPC_CAP_NAME) != BS_WPB_OK) return 0;
    if (need_vk && (!g_client.p_vk_resolve_image || !g_client.p_vk_record_fx)) {
        if (bs_wine_patron_bind_vk_interop(&g_client) != BS_WPB_OK) return 0;
    }
    return 1;
}

ffxReturnCode_t ffxCreateContext(ffxContext *context, ffxApiHeader *desc, const void *memCb) {
    (void)memCb;
    if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
    *context = NULL;
    if (!fsr_ensure_bound(1)) return FFX_API_RETURN_ERROR;

    p_fsr_rpc_create_t cd;
    bs_wine_patron_zero(&cd, sizeof(cd));
    int found = 0;
    for (const ffxApiHeader *h = desc; h; h = h->pNext) {
        if (h->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE) {
            const ffxCreateContextDescUpscale *u = (const ffxCreateContextDescUpscale *)h;
            cd.is_fg         = 0u;
            cd.max_render_w  = u->maxRenderSize.width;
            cd.max_render_h  = u->maxRenderSize.height;
            cd.max_upscale_w = u->maxUpscaleSize.width;
            cd.max_upscale_h = u->maxUpscaleSize.height;
            cd.flags         = u->flags;
            found            = 1;
            break;
        }
        if (h->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION) {
            const ffxCreateContextDescFrameGeneration *fg =
                (const ffxCreateContextDescFrameGeneration *)h;
            cd.is_fg         = 1u;
            cd.max_render_w  = fg->displaySize.width;
            cd.max_render_h  = fg->displaySize.height;
            cd.max_upscale_w = fg->displaySize.width;
            cd.max_upscale_h = fg->displaySize.height;
            cd.flags         = fg->flags;
            found            = 1;
            break;
        }
    }
    if (!found) return FFX_API_RETURN_ERROR_PARAMETER;

    p_fsr_pe_ctx_t *c = (p_fsr_pe_ctx_t *)bs_wine_patron_calloc(1u, sizeof(*c));
    if (!c) return FFX_API_RETURN_ERROR;

    p_fsr_rpc_handle_t out_h = { 0u };
    uint32_t out_len = 0u;
    if (bs_wine_patron_call(&g_client, P_FSR_RPC_OP_CREATE_CTX, &cd, (uint32_t)sizeof(cd),
                            &out_h, (uint32_t)sizeof(out_h), &out_len, 0u) != BS_WPB_OK ||
        out_len < (uint32_t)sizeof(out_h) || out_h.handle == 0u) {
        bs_wine_patron_free(c);
        return FFX_API_RETURN_ERROR;
    }
    c->forge_handle = out_h.handle;
    c->is_fg        = cd.is_fg;
    *context        = c;
    return FFX_API_RETURN_OK;
}

ffxReturnCode_t ffxDestroyContext(ffxContext *context, const void *memCb) {
    (void)memCb;
    if (!context || !*context) return FFX_API_RETURN_ERROR_PARAMETER;
    p_fsr_pe_ctx_t *c = (p_fsr_pe_ctx_t *)(*context);
    if (c->forge_handle && fsr_ensure_bound(0)) {
        p_fsr_rpc_handle_t in_h = { c->forge_handle };
        (void)bs_wine_patron_call(&g_client, P_FSR_RPC_OP_DESTROY_CTX,
                                  &in_h, (uint32_t)sizeof(in_h), NULL, 0u, NULL, 0u);
    }
    bs_wine_patron_free(c);
    *context = NULL;
    return FFX_API_RETURN_OK;
}

ffxReturnCode_t ffxConfigure(ffxContext *context, const ffxApiHeader *desc) {
    (void)context; (void)desc;
    return FFX_API_RETURN_OK;
}

ffxReturnCode_t ffxQuery(ffxContext *context, ffxApiHeader *desc) {
    (void)context;
    if (!desc) return FFX_API_RETURN_ERROR_PARAMETER;
    if (!fsr_ensure_bound(0)) return FFX_API_RETURN_ERROR;

    for (ffxApiHeader *h = desc; h; h = h->pNext) {
        if (h->type == FFX_API_QUERY_DESC_TYPE_GET_VERSIONS) {
            ffxQueryDescGetVersions *q = (ffxQueryDescGetVersions *)h;
            if (q->outputCount) {
                if (q->versionIds && *q->outputCount >= 1ull) q->versionIds[0] = 0x00030103ull;
                if (q->versionNames && *q->outputCount >= 1ull) q->versionNames[0] = "3.1.3-Blacksmith";
                *q->outputCount = 1ull;
            }
            return FFX_API_RETURN_OK;
        }
        if (h->type == FFX_API_QUERY_DESC_TYPE_UPSCALE_GETRENDERRESOLUTIONFROMQUALITYMODE) {
            ffxQueryDescUpscaleGetRenderResolutionFromQualityMode *q =
                (ffxQueryDescUpscaleGetRenderResolutionFromQualityMode *)h;
            p_fsr_rpc_res_in_t req = { q->displayWidth, q->displayHeight, q->qualityMode, 0u };
            p_fsr_rpc_res_out_t rep = { 0u, 0u };
            uint32_t out_len = 0u;
            if (bs_wine_patron_call(&g_client, P_FSR_RPC_OP_QUERY_RES, &req, (uint32_t)sizeof(req),
                                    &rep, (uint32_t)sizeof(rep), &out_len, 0u) != BS_WPB_OK ||
                out_len < (uint32_t)sizeof(rep)) {
                return FFX_API_RETURN_ERROR;
            }
            if (q->pOutRenderWidth)  *q->pOutRenderWidth  = rep.render_w;
            if (q->pOutRenderHeight) *q->pOutRenderHeight = rep.render_h;
            return FFX_API_RETURN_OK;
        }
        if (h->type == FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTERPHASECOUNT) {
            ffxQueryDescUpscaleGetJitterPhaseCount *q =
                (ffxQueryDescUpscaleGetJitterPhaseCount *)h;
            p_fsr_rpc_jphase_in_t req = { q->renderWidth, q->displayWidth };
            p_fsr_rpc_jphase_out_t rep = { 0u };
            uint32_t out_len = 0u;
            if (bs_wine_patron_call(&g_client, P_FSR_RPC_OP_QUERY_JITTER_PHASE,
                                    &req, (uint32_t)sizeof(req),
                                    &rep, (uint32_t)sizeof(rep), &out_len, 0u) != BS_WPB_OK ||
                out_len < (uint32_t)sizeof(rep)) {
                return FFX_API_RETURN_ERROR;
            }
            if (q->pOutPhaseCount) *q->pOutPhaseCount = (int32_t)rep.phase_count;
            return FFX_API_RETURN_OK;
        }
        if (h->type == FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTEROFFSET) {
            ffxQueryDescUpscaleGetJitterOffset *q = (ffxQueryDescUpscaleGetJitterOffset *)h;
            p_fsr_rpc_joff_in_t req = { (uint32_t)q->index, (uint32_t)q->phaseCount };
            p_fsr_rpc_joff_out_t rep = { 0.0f, 0.0f };
            uint32_t out_len = 0u;
            if (bs_wine_patron_call(&g_client, P_FSR_RPC_OP_QUERY_JITTER_OFF,
                                    &req, (uint32_t)sizeof(req),
                                    &rep, (uint32_t)sizeof(rep), &out_len, 0u) != BS_WPB_OK ||
                out_len < (uint32_t)sizeof(rep)) {
                return FFX_API_RETURN_ERROR;
            }
            if (q->pOutX) *q->pOutX = rep.jitter_x;
            if (q->pOutY) *q->pOutY = rep.jitter_y;
            return FFX_API_RETURN_OK;
        }
    }
    return FFX_API_RETURN_ERROR_PARAMETER;
}

ffxReturnCode_t ffxDispatch(ffxContext *context, const ffxApiHeader *desc) {
    if (!context || !*context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
    p_fsr_pe_ctx_t *c = (p_fsr_pe_ctx_t *)(*context);
    if (!fsr_ensure_bound(1)) return FFX_API_RETURN_ERROR;

    for (const ffxApiHeader *h = desc; h; h = h->pNext) {
        if (h->type == FFX_API_DISPATCH_DESC_TYPE_UPSCALE) {
            const ffxDispatchDescUpscale *u = (const ffxDispatchDescUpscale *)h;
            if (!u->commandList) return FFX_API_RETURN_ERROR_PARAMETER;
            p_fsr_rpc_dispatch_t dd;
            bs_wine_patron_zero(&dd, sizeof(dd));
            dd.ctx_handle = c->forge_handle;
            dd.is_fg      = 0u;
            g_client.p_vk_resolve_image((uint64_t)(uintptr_t)u->color.resource,
                                        &dd.color_slot, &dd.color_gen);
            g_client.p_vk_resolve_image((uint64_t)(uintptr_t)u->output.resource,
                                        &dd.output_slot, &dd.output_gen);
            if (u->depth.resource) {
                g_client.p_vk_resolve_image((uint64_t)(uintptr_t)u->depth.resource,
                                            &dd.depth_slot, &dd.depth_gen);
            }
            if (u->motionVectors.resource) {
                g_client.p_vk_resolve_image((uint64_t)(uintptr_t)u->motionVectors.resource,
                                            &dd.motion_slot, &dd.motion_gen);
            }
            dd.jitter_x            = u->jitterOffset.x;
            dd.jitter_y            = u->jitterOffset.y;
            dd.mv_scale_x          = u->motionVectorScale.x;
            dd.mv_scale_y          = u->motionVectorScale.y;
            dd.pre_exposure        = u->preExposure;
            dd.frame_time_delta_ms = u->frameTimeDelta;
            dd.camera_near         = u->cameraNear;
            dd.camera_far          = u->cameraFar;
            dd.camera_fov_y        = u->cameraFovAngleVertical;
            dd.reset               = u->reset ? 1u : 0u;
            dd.enable_sharpening   = u->enableSharpening ? 1u : 0u;
            dd.sharpness           = u->sharpness;

            bs_core_fx_encode_t fxp;
            bs_wine_patron_zero(&fxp, sizeof(fxp));
            uint32_t out_len = 0u;
            if (bs_wine_patron_call(&g_client, P_FSR_RPC_OP_PREPARE_DISP,
                                    &dd, (uint32_t)sizeof(dd),
                                    &fxp, (uint32_t)sizeof(fxp), &out_len, 0u) != BS_WPB_OK ||
                out_len < (uint32_t)sizeof(fxp)) {
                return FFX_API_RETURN_ERROR;
            }
            return (g_client.p_vk_record_fx(u->commandList, &fxp) == 0)
                       ? FFX_API_RETURN_OK : FFX_API_RETURN_ERROR;
        }
    }
    return FFX_API_RETURN_ERROR_PARAMETER;
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinst);
        bs_wine_patron_init(&g_client);
        return TRUE;
    }
    if (reason == DLL_PROCESS_DETACH) {
        bs_wine_patron_shutdown(&g_client, reserved != NULL ? 1 : 0);
    }
    return TRUE;
}
