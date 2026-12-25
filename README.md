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
