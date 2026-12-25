# Blacksmith AMD FSR Patron (`frumplethrall/Blacksmith.fsr.patron`)

[![Latest Release](https://img.shields.io/github/v/release/frumplethrall/Blacksmith.fsr.patron?display_name=tag&label=Release)](https://github.com/frumplethrall/Blacksmith.fsr.patron/releases/latest)

**Blacksmith AMD FSR Patron (`fsr.patron`)** translates AMD FidelityFX Super Resolution (`amd_fidelityfx_vk.dll`) upscaling calls directly onto Apple Silicon **MetalFX** temporal upscaling and Post-FX CAS sharpening through [Blacksmith Forge](https://github.com/frumplethrall/Blacksmith.forge).

Built strictly against the [Blacksmith SDK](https://github.com/frumplethrall/Blacksmith.sdk) as a clean-room ABI translation layer, `fsr.patron` bundles ARM64EC and x64 `amd_fidelityfx_vk.dll` Wine guest shims that stage atomically into a game prefix at launch and unwind cleanly on exit.

- **Capabilities Provided:** `polish.fsr`, `guest.rpc.fsr`
- **Dependencies:** Standalone (requires no other Patron)
- **License:** [MIT License](LICENSE)

---

## How It Works

```mermaid
flowchart LR
    Game["Windows Game with AMD FSR\n(amd_fidelityfx_vk.dll)"]
    Ing["Shopkeep Ingress\n(Guest FSR Channel & Vulkan Interop)"]
    FSR["fsr.patron (MH_BUNDLE)\nQuality / Jitter Mapping & CAS Control"]
    Forge["Blacksmith Forge\nCore Polish Config & Anvil GPU Timeline"]
    MFX["Apple Silicon MetalFX + Post-FX CAS\n(Temporal Upscaling)"]

    Game --> Ing
    Ing --> FSR
    FSR --> Forge
    Forge --> MFX
```

- **Timeline-Locked Execution:** Configures MetalFX temporal scalers through Forge's polish doorway and schedules every upscale pass onto Anvil's GPU timeline so resource barriers remain locked to surrounding render passes.
- **Priority-Safe Sharpening:** Integrates with Core Polish's owner-scoped CAS arbitration so in-game FSR sharpening sliders apply without overriding explicit user Post-FX settings or leaking state on shutdown.
- **Clean-Room Implementation:** Contains zero AMD FidelityFX SDK source code or binaries—implementing only the public guest C ABI boundary over Blacksmith's Wine Patron bridge.

---

## Installation & Build

- **Blacksmith App:** Install and update `fsr.patron` from the **Patrons** tab in [Blacksmith.app](https://github.com/frumplethrall/Blacksmith). Blacksmith verifies the release archive against [`blacksmith-source.json`](blacksmith-source.json) before installing into `~/Library/Application Support/Blacksmith/Patrons/`.
- **Building from Source:** Requires Apple Silicon macOS, an installed [Blacksmith SDK](https://github.com/frumplethrall/Blacksmith.sdk), and `llvm-mingw` for the guest PE shims:
  ```sh
  make          # Build signed fsr.patron (MH_BUNDLE + Wine PE shims)
  make audit    # Verify bundle structure, single export, PE shims, and codesign
  make test     # Run FSR to MetalFX GPU tests (MTL_DEBUG_LAYER=1)
  make install  # Install into ~/Library/Application Support/Blacksmith/Patrons/
  ```

---

## Licensing

- **Blacksmith AMD FSR Patron (`frumplethrall/Blacksmith.fsr.patron`):** [MIT License](LICENSE). Clean-room ABI translation shim bundling zero AMD FidelityFX SDK code or binaries (public FidelityFX C ABI conventions follow the MIT-licensed FidelityFX SDK). AMD, FidelityFX, and FSR are trademarks of Advanced Micro Devices, Inc.; this project is independent and unaffiliated.
