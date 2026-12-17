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

#include "bs_abi_patron_services.h"
#include "bs_forge_services_contract.h"

#ifdef __cplusplus
extern "C" {
#endif

const bs_forge_services_contract_v1_t *p_fsr_get_contract_v1(void);

#ifdef __cplusplus
}
#endif

#endif /* P_FSR_CONTRACT_H */
