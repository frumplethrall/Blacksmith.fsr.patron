# Blacksmith AMD FSR Patron (`frumplethrall/Blacksmith.fsr.patron`)

The **AMD FSR Patron (`fsr.patron`)** translates **AMD FidelityFX Super Resolution (`amd_fidelityfx_vk.dll`)** upscaling calls directly onto Apple Silicon **MetalFX** temporal upscaling — giving games with native FSR menus hardware-accelerated MetalFX upscaling and integrated Post-FX CAS sharpening.

- **Patron Version:** `0.2.1.0` (Minimum Blacksmith SDK: `0.4.1.0`, `sdk_abi = 1`)
- **Provides:** `polish.fsr`, `guest.rpc.fsr`
- **Requires:** None (Blacksmith Forge Runtime only)
- **Bundled Wine Payload:** `amd_fidelityfx_vk.dll` (`wine_override = native`)
- **Category:** Upscaling & FrameGen *(Optional)*

---

## How `fsr.patron` Works

```mermaid
flowchart LR
    GAME["Windows Game with AMD FSR\n(amd_fidelityfx_vk.dll)"]
    ING["Shopkeep Ingress\n(guest.rpc.fsr + Vulkan Interop)"]
    FSR["fsr.patron (MH_BUNDLE)\nFSR Quality/Jitter Mapping · Owner CAS Control"]
    FG["Blacksmith Forge Doorways\nforge.polish.v1 (Setup) · forge.frame.v1 (Anvil Execute)"]
    MFX["Apple Silicon MetalFX + Post-FX CAS\n(Temporal Upscaling)"]

    GAME --> ING
    ING --> FSR
    FSR --> FG
    FG --> MFX
```

- **Priority-Safe CAS Sharpening:** Integrates with Core Polish's owner-scoped CAS arbitration so FSR's sharpening slider works automatically without overriding explicit user Post-FX overrides or leaking state on shutdown.

---

## Installing (Players)

- **Recommended (1-Click):** Open [Blacksmith](https://github.com/frumplethrall/Blacksmith) → **03 PATRONS** → install **AMD FSR Upscaler Patron**.
- **Manual:** Download `fsr.patron.zip` from [Releases](https://github.com/frumplethrall/Blacksmith.fsr.patron/releases), unzip `fsr.patron`, and drop it into `~/Library/Application Support/Blacksmith/Patrons/`.

---

## Building, Auditing & Testing (Developers)

Built strictly against an installed **[Blacksmith SDK](https://github.com/frumplethrall/Blacksmith.sdk)** (`BLACKSMITH_SDK`, default `~/Library/Application Support/Blacksmith/SDK`) + `llvm-mingw`:

```sh
make          # build signed build/fsr.patron (MH_BUNDLE + Wine PE DLL)
make audit    # verify MH_BUNDLE, 1 export, 0 frameworks, 0 globals, PE DLL, deep codesign
make test     # run FSR -> MetalFX GPU tests (MTL_DEBUG_LAYER=1)
make release  # stage verified Release Build/Patrons/fsr.patron
make install  # install into ~/Library/Application Support/Blacksmith/Patrons/
```

---

## Valid Source & Releases

Ships a verified `blacksmith-source.json` (`kind = "patron"`) stamped with live SHA-256 checksums on every GitHub Release for one-click updates in Blacksmith.
