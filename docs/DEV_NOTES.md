> **About this file.** Working log of the project, in chronological order (2026-11-14 onward). It records what was measured, what was inferred and what is still wrong. Labels: **[V]** verified in the binary or data, **[I]** inferred, **[E]** estimate, **[?]** not checked.
> **Referenced files.** Paths in this log refer to the development workspace, not to this repository. Their situation differs:
> - **Not in the repository, still available elsewhere:** the original IPA, Ghidra output (`decomp_*.c`, `asm_*.asm`, function lists), part of the lifecycle logs and level screenshots, and the compiled APKs (published in Releases). The IPA and the Ghidra output are not distributed. The assets converted from the IPA are generated locally (in `personal/`) and are also published inside the APKs in Releases (see README); mentions of "not distributable" in this log refer to the locally generated files, not to the APKs. The scripts that lived under `work/tools/` and `work/ghidra_scripts/` are in `tools/analysis/` and `tools/analysis/ghidra_scripts/`.
> - **No longer available:** the `android/` folder (Gradle project, build script and the test scripts under `android/tests/`) was deleted during development to free disk space. The README describes how to recreate the Gradle project.
> - **Not located:** other screenshots and recordings (`personal/level_shots/`, `personal/spike_screens/`, `vid/`, `logic-ref-visual-notes/`), and the `work/` environment (venv, SDK, Gradle home). Some intermediate material was removed during development to free disk space, but which items is not tracked.
> - **Companion documents:** `docs/RE_NOTES.md` was a preliminary working document; the reverse-engineering findings kept here are in the milestone sections of the binary analysis part. `docs/ANDROID_TEST_REPORT.md`, `docs/COBERTURA_VS_IPA.md` and `docs/ENGINE_PATCHES.md` are not included; this log has sections on the same topics («Forlorn → Android - Test report», «Coverage of the Android version versus the IPA's logic» and «Local patches to the cocos2d-x 4.0 engine»). Whether those files held additional material was not checked.

# Forlorn 1.9c → Android / PC - Phase 0: inventory and feasibility

Date: 2026-11-14. Scope: read-only, on a copy of the IPA. Nothing was installed or downloaded.
Everything marked [V] was measured in this session with the scripts in `tools/analysis/`. Everything marked [E] is an estimate or prior knowledge and is NOT verified.

## 0. Verdict

**Feasible, with a dominant risk different from the one anticipated.**

> The assets and game data are complete and read without problems [V]. The texture risk (PVRTC) is much lower than assumed: only 5 of 104 textures are PVRTC.
> The real risk is the logic: the binary is a large game (≈300 own classes, ≈6,200 selectors) on top of a modified cocos2d-iPhone, and this machine has no usable disassembler for Mach-O ARM (see §5). Without one, the fine-grained numbers (physics, AI, timings) can only be inferred from the plists and the method names, not from the code.
> There is no legal/technical blocker for the chosen path (personal use, C++ rewrite on cocos2d-x).

## 1. What the IPA is [V]

| Item | Value |
|---|---|
| File | `Forlorn_1.9c.ipa`, 56,979,731 B, SHA-256 CDFB3D11…DF53D (copy in `original/` with identical hash) |
| Bundle | `com.robtop.magegame`, version `1.9c`, executable `Forlorn` |
| Platform | iPhone only (`UIDeviceFamily=[1]`), minimum iOS 4.1, iphoneos SDK 5.0, Xcode 4.2 |
| Capabilities | `armv7`, `opengles-1` |
| Binary | Mach-O 32-bit ARM (cputype 12, subtype 9), 2.07 MB, `__text` 1.10 MB |
| Encryption | `cryptid = 0`: no FairPlay encryption, the code is analyzable |
| Contents | 533 files, 63.2 MB uncompressed |
| Frameworks | StoreKit, CoreGraphics, Foundation, OpenGLES, QuartzCore, UIKit, AudioToolbox, OpenAL, AVFoundation, libz, libstdc++ |

## 2. Engine and code [V unless otherwise stated]

- It is a heavily modified cocos2d-iPhone 0.99.5/1.0, statically linked (paths `libs/cocos2d/*.m`, 242 `CC*` classes, 23 `CD*` classes from CocosDenshion). `CCSpriteBatchNode`, `CCDirectorFast` and `CCTexturePVR` with `.ccz` exist. The exact version could not be pinned down (there is no version string; a third-party comment mentions "0.99.5").
- `CC*` classes that do not exist in cocos2d (they must be reimplemented or replaced):
  `CCSpritePlus`, `CCSpriteSheetPlus`, `CCSpriteSolid`, `CCSpriteScale9`, `CCSpriteNoBlend`, `CCSpritePart`, `CCParticleSystemQuadExtra`, `CCParticleBatchNodeQuad`, `CCAnimateExtra`, `CCAnimatedSprite`, `CCAnimateFrameCache`, `CCStroke` / `CCStrokeBatch`, `CCMenuItemSpriteExtra`, `CCMenuItemFontWithStroke`, `CCScrollLayer`, `CCCounterLabel`, `CCLayerColorBlank`, `CCCircleWave/Alert`, `CCTexture2DMutable`, `GLFilter`, `FontLabel/ZFont/ZAttributedString` (TTF text via CoreText).
- ~301 own classes. Architecture readable from the names:
  - **Scenes:** `BootScene, LoadingScene, MenuScene, SaveSelectScene, CreateSaveScene, LevelScene, PlayScene, SettingsScene, AboutScene`.
  - **Core:** `PlayLayer, Player, PlayerAnimationManager, PlayerEffectsManager, GameManager, GameStatsManager, GameStoreManager, GameSoundManager, FileSaveManager, ItemManager, ParticleManager, WeatherManager, FLObjectManager`.
  - **Blocks (~25):** `Block, BlockBouncy, BlockSpring, BlockCheckpoint, BlockDestructable, BlockLaserExtender/Reciever, BlockTimer, BlockWave, MovableBlock, MovingBlock, RollingBlock, ShakyBlock, SwitchBlock, ElementalSwitch, TrapFalling/Laser…`
  - **Triggers (~30):** `TriggerEvent*` (camera, weather, shadow, sound, shake, lightning, player scale/tint…), `TriggerDialog/Shop/Tutorial/ExitLevel…`
  - **AI:** state machine (`StateMachine`, `NPC*State`) and ~35 NPC types (`NPCBat, NPCBomber, NPCBouncer, NPCBunnyBoss, NPCGolem, NPCLaser, NPCKnightChampion…`), plus `AIBrain/AICommand*`.
  - **Third-party libs:** `SWScrollView/SWTableView` (cocos2d-extensions), `MBProgressHUD`, `CJSON`, `TestFlight` (with its own `JSONKit`), `MKStoreKit`, `AES256/Base64`.
- There are no `.tmx` files [V]: `CCTMX*` is linked but with no evident use; the levels are custom plists (see §4). This corrects the assumption in the brief.

### External services

| Item | State [V] | Action |
|---|---|---|
| TestFlight | Full SDK embedded (`TF*`, ~19 classes) | Remove |
| StoreKit / MKStoreKit | Linked; `IAPHelper`, `GameStoreManager`, `BuyItemLayer`; verifies receipts against sandbox/buy.itunes.apple.com | Replace with local unlock (decision D3 pending) |
| Chartboost | No SDK: only an orphan method `logChartboostClick`. The assumption in the brief was incorrect. | Nothing to remove |
| cocoslive.net | Score URLs (`CLScoreServer*`) | Remove |
| Dropbox | 3 URLs `…/testLevel.plist` (remote loading of development levels) | Remove |
| Game Center / iAd / Facebook / Twitter / Flurry / OpenFeint | No matches | - |
| Save data | `GameManager.dat`, `GameSave_%03d.dat`, `CCGameStore.dat`, `CCGameStatistics.dat`, `CCData.dat`, with AES256 (`encryptedWithKey:`) | New format specific to the port; no compatibility needed |

## 3. Assets [V]

| Type | N | Notes |
|---|---|---|
| `.pvr.ccz` | 104 | CCZ + zlib → PVR v2 (none v3). 0 decompression errors, consistent lengths. |
| `.plist` | 265 | 98 spritesheets (format 2, 4,985 frames), 117 particles, 47 data/animation. All readable. Every `textureFileName` points to an existing file. |
| `.png` | 79 | Bitmap fonts, UI, tutorials, icons (no PVR dependency) |
| `.fnt` | 12 | BMFont |
| Audio | 63 `.caf` + 4 `.mp3` | see below |

Actual texture formats (104 `.ccz`):

| Format | N | Examples |
|---|---|---|
| RGBA4444 | 97 | Almost all sheets |
| RGBA8888 | 2 | `Witch_Sheet` (sd/hd, 128² and 256²) |
| PVRTC 4bpp | 5 | `cave_bg_01`, `forest_bg_01`, `village_bg_01`, `village_bg_02` (512²) and `lightSheet` (256²) |

Consequences:

1. ETC2/ASTC is not needed for 93% of the textures: RGBA4444 is native in OpenGL ES 2 and cocos2d-x loads it from PVR v2. Recompressing 4444 to ETC2 would only add loss.
2. The 5 PVRTC textures are small and have no plist: decode them to RGBA once (own decoder; PVRTC 4bpp is a documented format) and save them as RGBA8888 (≈1 MB each).
3. Many sheets are not power-of-two (e.g. 2047×2048, 2031×2035): valid in GLES2 without mipmaps; verify in Phase 1 that cocos2d-x does not reject them.
4. HD sheets up to 2048², `-hd` variants = 2×. Total without mips: SD ≈ 20.7 Mpx, HD ≈ 68.7 Mpx (≈ 41 MB / 137 MB if everything were loaded at 16 bits).

**Memory budget** (approximate, lower bound): loading only the sheets that each `LevelXXX.plist` declares, ≈ 8–14 MB in SD and ≈ 28–49 MB in HD per level at RGBA4444. The calculation could not resolve the layer entries (`B1…F4`, `NPC`, `mg`), so the real value will be somewhat higher. Provisional conclusion: memory does not look like the main risk; it will be actually measured in Phase 2.

**Audio [V]:** the 63 `.caf` files are not homogeneous and at least 8 are not CAF (they are AIFF/AIFC with a `.caf` extension). Detection must be by content, not by extension.

| Container/codec | N |
|---|---|
| CAF IMA4 mono | 38 |
| CAF IMA4 stereo | 2 (`loop_08` is one of them) |
| CAF PCM 16-bit stereo | 10 |
| CAF AAC stereo | 5 |
| AIFF (6) / AIFC (2) with `.caf` extension | 8 |
| MP3 | 4 (`loop_16/17/18`, `song_01_undergroundForge`) |

Sample rates: 44.1 kHz (40) and 22.05 kHz (15) among the pure CAF files. The ffmpeg 4.2.11 bundled with GNU Octave already decodes `adpcm_ima_qt`, `aac`, `pcm_s16be` and encodes `libvorbis`, so conversion to OGG is possible without installing anything (use of that binary pending authorization). The click-free loop must be verified in Phase 1 (IMA4 loops suffer from packet padding).

## 4. Game content (data-driven) [V]

- 6 level maps: `Level001–005.plist` and `LevelCave.plist`. Sizes: 13917×3704 px / 1,591 blocks (level 1), 21751×6896 / 3,869 blocks (level 2), 4276×1967, 8727×2444, 7428×2498, and a cave of 512×399. Each level has `npcContainer, blockContainer, triggerContainer, fireflyContainer, bgContainer, sheetContainer, weather, sounds, settings`.
- `mapDefinitions.plist` lists 7 map nodes (001–007) but only 5 levels + cave exist: nodes 006 and 007 have no plist in this version. The scope of "all the worlds" needs to be confirmed (this build seems to contain a subset of the final game). Worlds visible by sheet name: Village, Forest, Frost, FlameVillage.
- `enemyDefinitions.plist` (46 entries), `ShopItems` + `ShopItems2` (14+18), `playerItemSetup` (4), `objectAnimation` (27), `projectileAnimation` (6), 33 `*_AnimDesc.plist` of NPC/boss animation.

This is a big advantage: the rewrite can be an interpreter of these plists instead of rebuilding levels by hand. What does have to be inferred from the code is the behavior of each block/trigger/NPC type.

> **Honesty notice:** cross-checking `usedTextures` of the `*_AnimDesc` files against files produced "missing" entries (`texture_1`…), but that is a false positive: they are logical indices, not file names. No claim of gaps is made yet; the real gap report is a Phase 1 deliverable.

## 5. Code analysis with REA: important limitation [V]

REA opened the Mach-O, but no disassembly provider is available: Ghidra on Windows only accepts PE/MZ, Hopper is not supported on Windows, and IDA and Kuna are not configured. For that reason the metadata in §2 was extracted with a custom parser (header, load commands, `__objc_classname`, `__objc_methname`, `__cstring`).

Available: names of 596 classes, 6,229 selectors and 3,628 strings. Not available: function bodies, numeric constants for physics/AI, state tables. For that a provider is needed (see decision D1).

## 6. Tools on this machine [V]

Machine: i5-7200U (2 cores/4 threads), 15.9 GB RAM, Intel HD 620 + AMD R7 M440, C: drive 745 GB free. A hypervisor is active (VBS), so virtualization is enabled in firmware; it could not be checked whether the "Windows Hypervisor Platform" feature is active (requires administrator).

| Tool | State |
|---|---|
| JDK | java / javac 17.0.12 on PATH, jdk-17 and jdk-25 installed. JAVA_HOME points to JDK 25, incompatible with most Gradle/AGP: JDK 17 will be used per session, without installing anything. |
| Python | 3.14.3 (stdlib OK). No Pillow or numpy. |
| CMake | 4.0.2 (the msys2/devkitPro one) and another in Octave |
| Git, Node | 2.49.0 / v26.13.1 |
| winget | available |
| Android SDK / NDK / adb / emulator / Gradle | Not installed |
| C/C++ compiler | MinGW GCC 15.2 + SDL2 + cmake inside GNU Octave (good for PC tests, without GLFW). No Visual Studio / MSVC. |
| ffmpeg | 4.2.11 in Octave (also in ShareX and Recordly); not on PATH |
| Texture converters (PVRTexTool, astcenc, etcpack) | No |

## 7. Risks, from highest to lowest

1. **Logic without a disassembler (high).** Without D1 resolved, physics/AI/timings will be approximations validated only by plists and visual comparison. The 5 level scenes are enormous (up to 3,869 blocks).
2. **Size of the rewrite (high).** ~300 own classes, ~25 blocks, ~30 triggers, ~35 NPCs, weather, shadows/lights (`FLSpotLight`, `LightBatchNode`), cutscenes. The Phase 2 vertical slice must be chosen carefully.
3. **cocos2d fork (medium).** The `*Plus/*Extra/*Solid` classes change rendering and animation; cocos2d-x does not ship them. They must be rebuilt from names and visible behavior.
4. **ES1 → ES2 (medium).** Alpha blending and `CCSpriteNoBlend` / `GLFilter` may differ. Compare against the original in Phase 2, but the original cannot be run (no iOS device or emulator): the comparison would be against screenshots/video supplied by the project owner.
5. **Testing on modest hardware (medium).** An x86_64 emulator on a 2-core i5 will be slow; the 60+ min soak test and the monkey test get longer. A real phone over adb helps a lot.
6. **TTF text (`FontLabel/ZFont`, CoreText):** replace with FreeType / cocos2d-x `Label`.
7. **PVRTC textures (low).** Only 5 small ones; corrected relative to expectations.
8. **Texture memory (low, to be measured).** See §3.

## 8. Open decisions

**D1 - Disassembler.** Options (all involve installing/configuring something; sizes and requirements [E], to be confirmed):

- a) Ghidra (≈ 400–500 MB + JDK 17, which is already there) in a Linux/WSL2 environment, because REA only accepts it for Mach-O there.
- b) Use a `kuna` executable or an existing IDA license, and configure REA.
- c) Install nothing: reconstruction only from plists + names (low fidelity, not recommended).

**D2 - cocos2d-x version.** Recommendation [E, not verified against the repository]: 4.0 (CMake, GLFW for PC and Gradle for Android, in a single tree), with 3.17.1 as plan B if 4.0 does not fit the current NDK/AGP. Phase 1 must include a compilation spike to decide with data before committing.

**D3 - Purchases.** Proposal: unlock everything locally (`GameStoreManager` returns "purchased"). Pending confirmation.

**D4 - Scope.** Pending: whether "all the worlds" = what this 1.9c contains (5 levels + cave, nodes 006/007 with no content).

**D5 - Real device.** Requirement: an Android phone connected over adb. It greatly improves testing and replaces part of the emulator.

## 9. Proposed installations (nothing has been installed)

Sizes [E], from memory; they will be confirmed before downloading.

| # | What | Approx. size | Purpose | Phase |
|---|---|---|---|---|
| 1 | Android SDK command-line tools + platform-tools (adb) + `platforms;android-34` + build-tools | ≈ 1–1.5 GB | Build the APK, install and debug | 1–2 |
| 2 | Android NDK (recent LTS) | ≈ 1–2 GB | Build the C++ for Android; ASan | 1–2 |
| 3 | Gradle (via wrapper, downloaded by the build itself) | ≈ 150 MB | Package the Android project | 1–2 |
| 4 | cocos2d-x (D2) with externals | ≈ 0.5–1 GB | Runtime | 1 |
| 5 | Emulator + x86_64 system image | ≈ 2–3 GB | Testing without a phone. May require enabling "Windows Hypervisor Platform" (administrator) | 2+ |
| 6 | Pillow (`pip`, in a venv inside `work/`) | ≈ 10 MB | Validate textures/screenshots to PNG. Optional: without it PNG can be written with zlib | 1 |
| 7 | Disassembler (D1) | ≈ 0.5 GB+ | Logic reconstruction | 2+ |
| 8 | (Phase 5) Visual Studio Build Tools or validate MinGW; GLFW | ≈ 3–6 GB / small | PC build | 5 |

Without installing anything, pending authorization to use them: Octave's ffmpeg (audio → OGG), JDK 17 with JAVA_HOME per session, Python stdlib.

## 10. What was done in this session (all inside `test-forlorn/base-ipa-ios/`)

- `original/Forlorn_1.9c.ipa`: copy, identical hash. The original IPA was not touched.
- `extraido/` ("extracted"): unzipped copy (533 files).
- `tools/analysis/inv_*.py`: inventory scripts (stdlib only, read-only) and `work/*.json|txt` with results (classes, selectors, strings, PVR headers; results not included).
- Phase 0 feasibility report: this section.
- Nothing outside the folder was touched (the Crossy Road folder, its venv and its memory were left intact).

## 11. What was NOT verified

Exact cocos2d version; semantic content of `sheetContainer` / `usedTextures`; behavior of blocks/NPCs/triggers (no disassembler); IAP prices/product IDs; real compatibility of cocos2d-x 4.0/3.17 with the current NDK/AGP; state of Windows Hypervisor Platform; loading of NPOT/RGBA4444 textures in cocos2d-x; quality of the audio loops after conversion.

## 12. Phase 0 exit criterion

**Met:** IPA listed, real texture formats measured, classes/scenes/levels/audio inventoried, machine tools reviewed, report + installation list delivered.
**Pending:** D1–D5 and authorization for installations.

---

# Forlorn → Android/PC - Phase 1 plan and toolchain (pending approval)

Date: 2026-11-14. None of this has been executed: it is the plan. [V] = measured today. [E] = estimate/memory, not verified.

## 1. Decisions already made (owner's answers)

| # | Decision |
|---|---|
| D1 | Ghidra in WSL2 (see §6: WSL is not installed and there is an integration warning) |
| D2 | cocos2d-x: proceed with the proposed choice; plan approval required before anything is downloaded |
| D3 | Purchases unlocked locally, on Android and on PC (personal use) |
| D4 | "All the worlds" = what 1.9c contains: 5 levels + cave |
| D5 | Real phone over adb |
| Textures | No `.pvr.ccz` in any build. Everything is converted to PNG and mapped in another folder |
| NDK | Already installed: `C:\Android NDK` = r30 (30.0.16248370), 2.0 GB, `ANDROID_NDK_ROOT` defined [V] |

## 2. Interpretation of the packaging (to be confirmed)

- **PC:** loose `Resources/` folder with the same skeleton as the reference `steam_depot-gd22091_tree.txt` [V]: flat files `name.png/.plist`, `name-hd.*`, `name-uhd.*`, plus subfolders `levels/ sfx/ songs/`, and the `.exe` in the root. This makes texture replacement easy.
- **Android:** the textures do not go loose in the APK. They go inside a single custom package file (`forlorn_tex.pak`: index + PNG), read by a custom cocos2d-x `FileUtils`.
  **Honesty:** this is obfuscation against casual extraction, not security - anything the device can load can be extracted. The audio does remain as loose OGG/MP3 files, because Android's audio engine reads them by path.
- **Quality levels:** `name` = sd (1×), `name-hd` = hd (2×, the original's), `name-uhd` = 4×, reserved for a custom texture pack (reference convention). The original only ships sd and hd.

## 3. Outputs (all inside `test-forlorn/base-ipa-ios/`)

```
assets_pipeline/build_assets.py   one reproducible script: IPA -> everything below
personal/                         NOT distributable (original assets)
  textures_png/Resources/         mirror of the reference tree (PC)
    name.png/.plist, name-hd.png/.plist, levels/, sfx/, songs/, *.fnt
  mapping/texture_map.json        original *.pvr.ccz -> png: dims, format, alpha, tier
  android_assets/forlorn_tex.pak  Android only
docs/                             validator gap report
```

## 4. Phase 1 - steps

**F1.1 Extract and convert textures** (ccz → zlib → PVR v2). RGBA4444 and RGBA8888 are expanded to RGBA8888 (nibble×17, which re-quantizes exactly to the original).

**F1.2 Alpha decision, with evidence [V].** Measured on 8 sheets: the RGBA4444 ones are premultiplied (no pixel with R, G or B > A; channel order confirmed, A = low nibble). cocos2d-x premultiplies PNGs when loading them, so PNGs are saved in straight alpha (un-premultiplied). This way custom HD textures, made the normal way, go in without conversion. Risk: un-premultiplying 4-bit data amplifies the quantization; it is checked with a round-trip test (`premult(unpremult(x)) ≈ x`) and the maximum error is reported before the step is accepted. Even so, the original's blend mode has to be confirmed once the disassembly is available (`PVRImagesHavePremultipliedAlpha`).

**F1.3 PVRTC → PNG** (5 textures: 4 backgrounds 512² and `lightSheet` 256²): own PVRTC 4bpp decoder. It is verified by inspecting the resulting PNGs; anomalies are reported rather than assumed fine.

**F1.4 Audio.** Detection by content (63 "`.caf`" files: CAF IMA4/PCM/AAC and 8 AIFF/AIFC). → high-quality OGG Vorbis, with Octave's ffmpeg. The 4 MP3s stay as MP3 (no second lossy recompression). Loop verification: comparison of the start/end splice and a report; "Click-free" is not claimed without measurement.

**F1.5 Plists and fonts.** Normalized copy into the reference structure; `.fnt` and levels into `levels/`.

**F1.6 Validator and gap report.** Every frame inside its texture; every plist points to an existing PNG; missing `-hd` variants (there are sd-only sheets: `cave_bg_01`, `*_bg_*`, `lightSheet`…); NPOT sheets; sounds referenced by the levels that exist; real resolution of `usedTextures` (today there are only false positives).

**F1.7 Android package** (`forlorn_tex.pak`) + read/CRC test of all files.

**Exit criterion:** `build_assets.py` regenerates everything from the IPA with a single command; 0 errors in the validator (or documented gaps); alpha round-trip test with measured error; sample PNGs reviewed by eye; report in `docs/`.

## 5. Quality screen (gear) already fitted to this

Low = sd + RGBA4444 on GPU · Medium = hd + RGBA4444 · High = hd + RGBA8888 · Custom (PC) = `-uhd` from a user folder with per-file fallback to the original. In cocos2d-x, the GPU format is fixed at load time (`Texture2D::setDefaultAlphaPixelFormat`); changing it implies a controlled cache reload, as requested.

## 6. Toolchain

Already available without installing: NDK r30, JDK 17 (with JAVA_HOME per session; today it points to JDK 25), Python 3.14, Octave's ffmpeg (4.2.11), CMake.

**Note on NDK r30 [E]:** it is very recent and cocos2d-x is old; it is likely that clang warnings-as-errors and the Gradle build will need patching. That is why Phase 1 includes a compilation spike before committing to 4.0 or 3.17.1.

### To start Phase 1 now (approval required)

| What | Size [E] | Purpose |
|---|---|---|
| numpy + Pillow in a venv inside `work/venv` | ≈ 40 MB | Convert 68 Mpx of HD in seconds (in pure Python it would take minutes) and write PNG |
| Use Octave's `ffmpeg.exe` (no install) | 0 | Audio → OGG |

### Before Phase 2 (approval required again, with confirmed sizes)

| What | Size [E] | Purpose |
|---|---|---|
| Android SDK: cmdline-tools + platform-tools (adb) + 1 platform + build-tools | ≈ 1–1.5 GB | Build/install the APK |
| Gradle (wrapper, downloaded by the build itself) | ≈ 150 MB | Packaging |
| cocos2d-x (spike; version to be decided with data) | ≈ 0.5–1 GB with externals | Runtime |
| Emulator + x86_64 image | ≈ 2–3 GB | Optional: there is a real phone now |

### Ghidra (D1) - notes

- WSL is not installed [V]. Enabling it changes Windows features (administrator and probable reboot): that is system configuration, to be done by the host administrator in PowerShell: `wsl --install -d Ubuntu-24.04`. Then, with authorization, installation inside WSL of JDK 21 (≈ 200 MB [E]) and Ghidra (≈ 400–500 MB [E]).
- **Warning:** REA rejected Mach-O on Windows, but that only limits its Ghidra provider. It is not verified that the Windows REA can use a Ghidra inside WSL. Plan B: drive Ghidra directly in headless mode (`analyzeHeadless`), export the decompilation and name functions with the ObjC selectors already extracted.
- **Simpler alternative:** native Ghidra on Windows in headless mode, without WSL, without administrator or reboot [E: requires JDK 21+, to be verified]. If WSL is preferred, as previously decided, it is kept.

## 7. What has NOT been verified

That the original's blend mode is the premultiplied one; the quality of the PVRTC decoder; cocos2d-x/NDK r30 compatibility; REA-WSL integration; that `-uhd` = 4× meets the need; the limit of the `.pak` obfuscation (it is a deterrent, not security).

---

# Android toolchain + cocos2d-x spike - plan pending approval

Date: 2026-11-15. None of this has been downloaded. Sizes [V] = read today from the official manifests; [E] = estimate.

Everything is installed inside the project folder, with environment variables per session only (global variables and the registry are not modified).

## 1. What gets downloaded (confirmed)

| # | What | Download | Source | Purpose |
|---|---|---|---|---|
| 1 | Android SDK command-line tools 23.0 | 147.8 MB [V] | dl.google.com | `sdkmanager` |
| 2 | platform-tools 37.0.3 (adb) | 7.8 MB [V] | dl.google.com | Install/debug on the phone |
| 3 | `platforms;android-35` r2 | 61.3 MB [V] | dl.google.com | Compile against Android 15 |
| 4 | `build-tools;35.0.1` | 57.1 MB [V] | dl.google.com | aapt2, apksigner, zipalign |
| 5 | Gradle 8.14.3 (`-bin`) | 131.0 MB [V] | services.gradle.org | Package the APK |
| 6 | Android Gradle Plugin 8.13.2 and dependencies | 100–250 MB [E] | Google Maven / Maven Central | Gradle downloads it itself |
| 7 | cocos2d-x 4.0 (tag `cocos2d-x-4.0`), only `cocos/ cmake/ extensions/ templates/` | ≈ 30 MB [V] (the full tree is 98 MB; 69 MB are tests, not needed) | github.com/cocos2d | Runtime |
| 8 | Precompiled third-party libraries (`cocos2d-x-3rd-party-libs-bin`, `metal-support-22`) | 139.5 MB [V] (146,254,799 B according to `external/config.json`) | github.com/cocos2d | libpng, freetype, curl, etc. |

Total ≈ 0.7–0.9 GB of download, ≈ 2–3 GB on disk [E] (C: has 745 GB free). It is no longer necessary to download the NDK (r30 is already available, saving 694 MB) nor the emulator (435 MB; a real phone is available). This replaces the earlier estimate of 1–1.5 GB for the SDK, which was too high.

**Where:** `work/android-sdk/`, `work/gradle-home/` (as `GRADLE_USER_HOME`), `game/third_party/cocos2d-x/`.

**Session:** `JAVA_HOME = C:\Program Files\Java\jdk-17` (JDK 17.0.12, already installed), `ANDROID_HOME`, `GRADLE_USER_HOME`; `ANDROID_NDK_ROOT` already exists.

**Verification:** the SHA-1 checksums from Google's manifest and the size of the libraries zip are compared.

**Licenses:** the Android SDK requires accepting its license (`sdkmanager --licenses`). The license is accepted only with express authorization. Gradle/AGP do not ask for acceptance.

## 2. Expected issues (real risks, before starting)

- **cocos2d-x is practically inactive [V]:** the last code commit on v4 is from 2023-08; those from 2024-11 are typo fixes. Do not expect patches.
- **The 4.0 Android template is very old [V]:** AGP 3.1.0, Gradle 5.1.1, compileSdk 28, `jcenter()` (shut down), only `armeabi-v7a`. Gradle 5.1.1 does not run on JDK 17. For that reason the template is not used: a modern Gradle project is created (AGP 8.13 + Gradle 8.14) with a rewrite of the engine's `libcocos2dx` Gradle module.
- **NDK r30 is very new and the engine is from 2021 [E]:** clang will probably raise new errors/warnings that need patching in the engine.
- **The NDK is in a path with a space (`C:\Android NDK`) [V]:** it may break some CMake script. It is tested as is; if it fails, the alternatives are a directory junction or NDK r27d (745 MB), with prior authorization.
- `download-deps.py` is not used (it may depend on Python modules removed in 3.14 [E]): the zip is downloaded by hand.
- **Version plan B:** tag `cocos2d-x-3.17.2` (it exists; better than 3.17.1), but it is from 2019 and even older.

## 3. What the spike is and its acceptance criteria

**Scope:** a minimal app, with no game logic, to prove the whole chain.

Success criteria (each verified, not assumed):

1. The APK builds in debug mode for `arm64-v8a` (and `armeabi-v7a` if the phone is 32-bit).
2. It installs and starts on the phone over adb, without crashing (logcat saved).
3. It loads a spritesheet from the project's pipeline (`UISheet-hd.png` + `.plist`) and draws real frames. On-screen results are captured via adb.
4. It loads an NPOT texture (e.g. 2047×2048) and confirms whether cocos2d-x accepts it.
5. It loads from `forlorn_tex.pak` with a custom `FileUtils` (C++ reader of the FLPK1 format) and the result matches reading from disk.
6. It measures texture memory in RGBA8888 versus RGBA4444 with `dumpsys meminfo`.

If something fails: it is reported with the log and an alternative is proposed; the phase is not declared complete.

## 4. Needed later (not now)

- **Test device setup:** enable Developer Options and USB debugging, connect the device and accept the RSA fingerprint. Record the device model and verify its ABI and Android version using ADB.
- **WSL/Ghidra setup:** installation and configuration require administrator privileges on the host system (`wsl --install` as administrator).

---

# Local patches to the cocos2d-x 4.0 engine (`game/third_party/cocos2d-x`)

The engine is MIT. A patched local copy is kept; every change is recorded here so it can be redone.

Origin: tag `cocos2d-x-4.0` + libraries `cocos2d-x-3rd-party-libs-bin` `metal-support-22`, extracted with `tools/analysis/extract_toolchain.py` (excludes `tests/` and `docs/`).

| ID | File | Reason | Change |
|---|---|---|---|
| FL-PATCH-01 | `external/json/document.h` (old RapidJSON) | clang 21 (NDK r30): `GenericStringRef::operator=` assigns to const members and returns no value → error in 54 compilation units | Declared private and without a definition (upstream RapidJSON fix) |

## Build changes outside the engine (they do not edit the engine)

- `android/libcocos2dx/`: a project-specific Gradle module that reuses `cocos/platform/android/java/src` (the engine's `build.gradle` is from AGP 3.1 / Gradle 5.1.1 and does not run on JDK 17). It needs `buildFeatures.aidl true` because of `IGameTuningService.aidl`.
- `android/app/build.gradle`: AGP 8.13.2, `ndkPath 'C:/Android NDK'` (the path with a space worked), `noCompress 'pak'`.

---

# Asset gap report (generated by `build_assets.py`)

Summary: 0 ERROR, 1 WARN, 39 INFO.

| item | value |
|---|---|
| PNG in Resources | 176 |
| spritesheets sd / hd | 52 / 46 |
| distinct frame names | 2526 |
| loose PNG without plist | 78 |

Frame references checked per level (checked, with error): Level001.plist 1631/0, Level002.plist 4009/0, Level003.plist 554/0, Level004.plist 524/0, Level005.plist 967/0, LevelCave.plist 15/0

**WARN reference-missing-in-the-original (1)**

- `enemyDefinitions.plist` -> `ZombieBunnyEffect.plist`

**INFO empty-frame-outside-texture (2)**

- `ImpNPCSheet.plist:FireImp_death_010.png`
- `ImpNPCSheet.plist:FrostImp_death_010.png`

**INFO hd-is-not-2x-of-sd (31)**

```
BK_Sheet sd=160x256 hd=334x510
BOWSpriteSheet sd=1024x1024 hd=2047x2045
BatSpriteSheet sd=254x256 hd=511x499
BubbleSheet sd=32x64 hd=64x64
BunnyBossSheet sd=512x703 hd=1021x1399
CommonSheet_01 sd=512x512 hd=1024x1019
FireSheet_01 sd=1023x1024 hd=1664x2048
Fire_Main_Character_spritesheet_01 sd=1024x612 hd=1024x2047
FlameVillageSheet01 sd=1022x1024 hd=2047x2048
FlameVillageSheet02 sd=1019x1024 hd=2031x2035
FlameVillageSheet03 sd=796x1024 hd=1456x2046
FlameVillageSheet04 sd=1024x1024 hd=1702x2045
ForestSheet_01 sd=1024x1013 hd=2047x2046
FrostLevel_Sheet01 sd=768x1023 hd=1317x2048
FrostLevel_Sheet02 sd=1024x1024 hd=2044x2048
Frost_Main_Character_spritesheet_01 sd=1024x612 hd=1024x2047
GateKeeper_Sheet sd=64x230 hd=123x453
Golem_Sheet sd=256x245 hd=512x512
ImpNPCSheet sd=256x1024 hd=1024x1024
Knight_Sheet sd=128x197 hd=217x512
LargeCreature_Sheet sd=115x214 hd=225x452
Ling_Sheet sd=128x203 hd=256x369
SkelChamp_Sheet sd=128x151 hd=128x512
Skeleling_Sheet sd=64x128 hd=127x250
Skull_Sheet sd=64x69 hd=128x127
TS_Sheet sd=122x126 hd=256x256
UISheet sd=512x898 hd=1024x1841
VillageSheet02 sd=1023x1022 hd=2031x2048
VillageSheet03 sd=1022x1024 hd=1414x2048
VillageSheet04 sd=1022x1022 hd=1539x2043
shopUI_frost sd=434x301 hd=867x599
```

**INFO sheet-sd-only (6)**

- `FlameVillageMG`
- `ForestSheet_MG`
- `FrostLevel_MGSheet`
- `VillageMG`
- `lightSheet`
- `particleImgSheet`

**Audio**

Converted to OGG: 63. Duration declared by the OGG (granulepos) different from the source: none. (ffmpeg adds padding to the last frame when decoding; it does not count.)

Loops/songs converted (splice jump ratio: ~1 = links like neighboring samples; >>1 = probable click):

- `loop_08.caf`: source 0.00, ogg 0.00, sample delta 0

MP3s copied without recompression (the encoder's MP3 loop gaps were NOT measured here): `loop_16.mp3`, `loop_17.mp3`, `loop_18.mp3`, `song_01_undergroundForge.mp3`

---

# Forlorn (Android) - game architecture and Milestone 1 status

Date: 2026-11-15. [V] = verified with data or on the phone. [S] = assumption, not confirmed against the original.

## 1. Principle

The game is almost entirely data-driven: each level is a plist exported from an editor (blocks, layers, triggers, NPCs, items, shop). The rewrite is an interpreter of those plists on cocos2d-x 4.0; only the behavior (player physics, AI, trigger effects, camera) has to be reconstructed from the binary.

Modules (`game/src/`):

| Module | Responsibility | Status |
|---|---|---|
| `FlPak` | `FileUtils` that serves textures/plists/fonts from `forlorn_tex.pak` | ✔ tested on phone |
| `LevelData` | Defensive loading of `LevelXXX.plist` → C++ structures (never throws; counts anomalies) | ✔ 6/6 levels, 0 anomalies |
| `LevelScene` | Static layered rendering, touch camera, collision/NPC/trigger overlay | ✔ Milestone 1 |
| `SpikeScene` | Technical test scene (`debug.fl.scene spike`) | ✔ |
| Player, physics, collision | - | ✘ pending (needs disassembly) |

| Enemies / AI / bosses | - | ✘ pending |
| Triggers (18 types), camera, weather, lights/shadows, particles | - | ✘ pending |
| Menus, shop, saving, graphics settings (gear) | - | ✘ pending |

## 2. Level format (known so far)

**Draw order [V]:** the `sheet_N` number in `sheetContainer` is the Z order of each batch (sheet + layer). It turns out identical in the 6 levels: `mg > B4 > B3 > B2 > B1 > NPC > F4 > F3 > F2 > F1` (the `+` / `-` variants are sublayers with their own index). One node per batch with Z = index; within the batch, the block's `zValue`. The `light` and `particle` layers are special.

**Block:** `texture` (frame name), `spriteSheet`, `position` (center, sd points), `scale`, `rotation` (degrees, clockwise), `flipped {x,y}`, `zValue`, `sheetType`, `type`, `mType`, and optional ones (`red/green/blue/opacity`, `isLight`, `darken`, `passable`, `invisible`, `points`, `lockedTo`, …).

**Block types [V present]:** `disabled` (decorative, 85% of level 1), `solid`, `curved` (with `points`), `damaging`, `trap`, `bouncy`, `shaky`, `checkpoint`, `BlockSpring`, `moving`, `light`, `particle`.

**Collision [V visual]:** in the overlay, the `curved` polylines follow the artwork's surface exactly (ground, ramps, root bridge) and the `solid` rectangles fit the rotated pieces. Still to confirm: the physical behavior (friction, normals, `ignoreEdges`).

**Triggers [V present]:** `cameraTrigger`, `TriggerOnOff`, `TriggerEventSafeSpot`, `TriggerEventToggleShadow`, `TriggerEventSound`, `TETutorialPopup`, `TriggerEventCameraLimit`, `TriggerEventFallDeath`, `TriggerEventWeather`, `TriggerEventLightning`, `teleportTrigger`, `TriggerDialog`, `TriggerShop`, `TriggerExitLevel`, `spawnTrigger`, `TriggerCameraMove` (cutscene), etc., with chained `groupID` / `spawnGroupID`. The real sizes of the trigger zones are not known (`scale` × base size from the code): they are drawn as markers.

**Sprites from sd-only sheets [V]:** the original engine did not scale them; with `contentScaleFactor=2` it is compensated ×2.

## 3. Milestone 1: results measured on a POCO M5s (Mali-G76, Android 12)

| Level | Size (pt) | Sprites | Missing frames/sheets | Crash |
|---|---|---|---|---|
| Level001 | 13917×3704 | 1,622 | 0/0 | no |
| Level002 | 21751×6896 | 3,924 | 0/0 | no |
| Level003 | 4276×1967 | 517 | 0/0 | no |
| Level004 | 8727×2444 | 524 | 0/0 | no |
| Level005 | 7428×2498 | 967 | 0/0 | no |
| LevelCave | 512×399 | 9 | 0/0 | no |

Level001: synchronous load 1.67 s, RSS 222.5 MB with RGBA4444, 60 FPS in the start area with 9 draw calls (the engine's auto-batching works) and also at maximum zoom (62–78 calls). Levels 1, 2 and 4 were reviewed by eye: coherent layers, no alpha halos. Screenshots in `personal/level_shots/` (not distributable; not included in this repository).

## 4. Assumptions and gaps (not verified)

- **Background [S]:** the `bgImage` image (512², decoded PVRTC) is scaled with cover and stays fixed; the original may have stretched it or given it parallax.
- **Parallax [S]:** the `mg` elements carry `relativePosition`/`relativeGroup`; no parallax is applied. The `B*`/`F*` layers are drawn without parallax.
- **Lights [S]:** `isLight` and the `light` blocks use additive blending `ONE,ONE`; the godrays are perhaps too bright.
- `darken` (318 blocks in level 1) and `mType` are not applied / their meaning is unknown.
- Particles (9 blocks in level 1, 85 in level 2) and weather (`weather`) are not rendered yet; `sin_hoja` ("no sheet", 3 blocks) have no associated drawing.
- **Gameplay zoom/camera [S]:** 1.0 = 960×640 points; the original has zoom triggers (`zoomTarget`) whose unit is unknown.
- Shadows/lighting (`enableShadowMode`, `TriggerEventToggleShadow`): not implemented; they may explain why some areas look more "flat".

## 5. Debug tools (debuggable builds only)

`adb shell setprop` (MIUI blocks `input`, so they are controlled through properties): `debug.fl.scene` (`spike` | `LevelXXX`), `debug.fl.cam "x,y,zoom"` (`none` for the default value), `debug.fl.col 1` (collision/NPC/triggers), `debug.fl.fmt` (`4444` the game's default; `8888` for comparison). Automatic captures: `android/tests/level_shots.py`. Touch: drag = scroll, pinch = zoom, tap the top-left corner = collision overlay.

---

# Original HUD and the witch's shop: verification (2026-11-15)

> **Update (Milestone 14):** points 1, 2 and 3 of section 6 are already implemented and tested on the phone (faithful HUD, free-touch stance, ActionButton + shop, minimal pause). What follows in this document is the earlier analysis; the new data (grid positions, purchase flow, behavior with inherited objects) were first collected in separate working notes (`docs/RE_NOTES.md` and `docs/ANDROID_TEST_REPORT.md`, Milestone 14; neither is included in this repository). This log records them in the section «Milestone 14: the witch's shop (FLShopLayer, ShopMenuItem, ItemInstance, GameStoreManager)» (grid positions, purchase flow, behavior with inherited objects) and in section 4 below. Correction to section 5: the original does show the inherited objects of Level001/002 (in white, price 0); `inStock` is not read.

**Origin:** the reference screenshot supplied (HUD with a portrait at the top left, 3 hearts, "1039" + a gem at the top right, and an item slot with a backpack) is not the HUD of the current Android version: it is the original game's HUD. It was cross-checked against the binary (decompilation of `ControlLayer`, `PlayLayer`, `TriggerShop`, `ShopLayer` / `FLShopLayer`, `ItemInstance`, `GameStoreManager`) and against the level data. Everything below is marked as verified (read from the binary or the data), measured (taken from the screenshot) or to be verified.

## 1. How that HUD is built (`ControlLayer::initWithColor:`)

All the elements come from `UISheet` (it loads `UISheet.plist` / `UISheet.pvr.ccz`; pixel format RGBA4444 while loading). Verified (frame names resolved from the binary):

| Element in the screenshot | Frame / resource | Size | Notes |
|---|---|---|---|
| Wizard portrait, top left | `menuIcon.png` | 46×46 | `button3`, anchor (0, 1), position (2, height − 3). It is the pause button: when tapped, `PauseMenu_Open.caf` plays and it calls `pauseGame` |
| Hearts | `HeartSprite` with `FLHeart_00..04_001.png` | 26×20 | `playerHealth` / 4 hearts (12 → 3), scale 0.8, in rows of 5 (`index % 5`); the last one pulses with a scale action. `FLHeart_00` is the empty black heart in the screenshot |
| Gold counter | `goldFont.fnt` (`CCLabelBMFont`) + `gem_green.png` | gem 18×26 | label anchored right (1, 0.5), scale 0.8, to the left of the gem; top right |
| Item slot with backpack | `FLItemButton` (`interface_item_slot.png`, `Item_Button*.png`) | - | tap = use the quick-slot item; hold (`startItemTimer`) opens `showItemSelectMenu` |
| D-pad | `Dpad_Btn.png` / `Dpad_Btn_Dwn.png` | 138×56 | a single red piece with arrows and a center bar |
| Attack / jump | `Attack_Btn.png`, `Jump_Btn.png` (+ `_Dwn`) | 55×56 | |
| Cutscene black bars, "Skip" label | `topBar`, `bottomBar`, `skipLabel` (Georgia) | - | not visible in the screenshot |

Each of those frames exists in the packaged `UISheet` (118 frames, also `shopUI_forest/frost/village`, `goldFont.fnt`), so no asset is missing.

## 2. Original touch scheme (`ControlLayer::ccTouchBegan:`) - verified

Order of checks: item menu open -> ignore; UI disabled -> ignore; `menuIcon` (pause); cutscene skip button; D-pad (`joypadRect`); jump (`pushButton:4`); attack (`pushButton:5`); item slot; world action button (if active and its box is tapped -> `pushActionButton`); any other touch -> `pushButton:7`, which is the stance switch (Fire/Ice).

**Consequence:** the original has no stance button. The stance is switched by tapping anywhere free on the screen (and only if the player already has the Heart of Fire; `showFireShield` shows the shield when it is unlocked). The blue/orange circle at the top right of the port is an invention (it was already listed as an "assumption" in the coverage table) and does not exist in the original.

## 3. Differences between the port's HUD and the original

| Topic | Original (verified/measured) | Our version |
|---|---|---|
| Portrait / pause | `menuIcon` at the top left, opens the pause | does not exist (no pause or menu) |
| Hearts | to the right of the portrait (x≈60), scale 0.8, empty ones in black | on the left, scale 0.6, no portrait |
| Gold | top right, `goldFont` font (orange) + gem | system text below the hearts |
| Item slot | top right (backpack), quick use and menu | does not exist |
| Stance | tap on a free area | invented circular button |
| Text when picking up a unique item | it is not a notice: the item calls its group (`itemG1`), which fires a `TriggerDialog` (`passGroup = itemText`) -> `DialogLayer` with tap to continue and then `endCall = tut1` | a 3 s notice that was improvised |
| Pause / inventory | `PauseLayer` with tabs (`interface_tab_*`, `interface_item_slot`, Play/Replay/Menu/Sound buttons) | does not exist |

**Concrete positions** (measured from the screenshot, 939×636 ≈ 480×320 × 1.96): hearts centered around x≈61, y≈18 from the top; gold with its right edge around x≈397 and the gem around x≈411; item slot around x≈428–475. The exact constants of `init` have not all been recovered (they are in floating-point literals spread around); what is exact from the binary: portrait at (2, height − 3) with anchor (0,1), hearts starting at x = 60 with step `width·0.8 + 2`, gem on the right and gold label 6 points to its left.

## 4. The witch and her shop - how it really works (verified)

1. The witch (`Witch`, `Cinematic`) is only animated decoration. She has no collision or shop logic: the player does not "talk to her".
2. The shop is a separate trigger, `TriggerShop` (block type `0x13`, an `ActionTrigger`), placed over the witch (Level001, Level002 and Level003 have one each: box of 57·scale, e.g. 2.5×1.8 -> 142×103 points). Fields: `shopItems` (`shopItem_N`), `shopKeepMessage` (the shopkeeper's phrase), `shopImg` (`forest`, `frost` or `village`; default `frost`) and `buttonPosition` (button position in the world).
3. When the player's box touches an `ActionTrigger` (types `0x10`/`0x11`/`0x13`), `PlayLayer::registerActionTrigger` shows the `ActionButton` at `buttonPosition` (46×46 sprite): `ActionButton_Shop.png` (coin bag) for shop, `ActionButton_Chat.png` for dialogue, `ActionButton_Teleport.png` for teleport, and one for tutorial. It is hidden when leaving the box.
4. Tapping the button (box in world coordinates) -> `pushActionButton` -> `showShop:` -> `FLShopLayer` (with the `shopUI_<shopImg>.png` background), pauses the game (`onExit`) and on closing `resumeGame`.
5. `FLShopLayer`: creates a `ShopMenuItem` for each object (`itemPositionForNumber:`), shows the description when selected, `Button_Buy` / `Button_Exit` buttons, gold counter (`goldFont` + `gem_green`).
6. Purchase (`onBuy`): without enough gold -> alert "Poverty: You don't have enough gems to purchase that item!"; if the player already carries the maximum (`maxCount`) -> "Maxed Out: You cannot carry more of that item!"; if the price is ≥ 50 it asks for confirmation ("Do you want to buy X for N gold coins?", buttons Buy / Cancel); `purchaseItem:` -> `withdrawGold` + `addToInventory` + sound `unlock004.caf`; unique items already bought are marked with `soldout_image.png`.

## 5. Critical finding: what the shops sell is not complete in the data

The price, title, icon and `maxCount` of each object come from `ShopItems.plist` (key = `itemType`, sub-dictionary by rank `01`, `02`…), not from the level's `price` (`ItemInstance::price` reads `setupDict`, which asks `GameStoreManager::getSetupDictForItem:`). Only custom objects (the key `kItemKey01`) use the level's own dictionary (price 50 and the level's description).

`ShopItems.plist` contains: `kItemHealthPotion` (250), `kItemTimeWarp` (250), `kItemWings`, `kItemQuickBoots`, `kItemBag`, `kItemMeleeUp`, `kItemElementalBomb`, `kItemHeartPiece`, coins, `kItemFireStance`, `kItemMelee`, `kItemHealth`.

But Level001 and Level002 sell `kItemUsable_HealthPotion`, `kItemManaShard`, `kItemUsable_TimeWarp01`, `kItemBag01/02`, and those identifiers exist neither in `ShopItems.plist` nor as a string in the binary (they are leftovers from an earlier version of the game). Only Level003's shop uses identifiers that are present (`kItemHealthPotion`, `kItemTimeWarp`, `kItemWings`, `kItemQuickBoots` + the key).

**Probable effect in the original 1.9c:** in Level001/Level002 the unknown objects are created anyway (`ItemInstance::createItem:` never returns null) but with price 0, no title or icon; a decision is pending on how to handle them (show them like that, hide them, or map them to the current equivalents). To verify: exactly how an object with a null dictionary looks in `ShopMenuItem::setupItem` (decompiled but not all its constants resolved).

**Security note:** `GameStoreManager::setup` contains a tamper-detection check (it looks for "cracking" tool files for purchases). It is not reproduced and not needed: paid purchases stay unlocked locally, per the owner's decision.

## 6. What is missing to implement all this (proposal, in order)

1. **Faithful HUD:** `menuIcon` + hearts on the right + gold with `goldFont` and gem at the top right + item slot (initially only drawn); remove the invented stance button and move the stance switch to the free-area tap.
2. **ActionTrigger:** detect the box of `TriggerShop` / `TriggerDialog`, show the `ActionButton` at `buttonPosition` and capture its tap.
3. **Minimal FLShopLayer:** `shopUI_*` background, object grid, description, Buy / Exit, alerts (poverty, maximum, confirmation ≥ 50), gold and purchase; basic inventory (`ItemManager`) and the decision on the unknown identifiers of Level001/002.
4. **DialogLayer** for the text of unique objects (replaces the improvised notice) and `PauseLayer` (pause cover).
5. Afterwards, sound and music.

## 7. Not verified (stated explicitly)

- Exact position constants of the HUD `init` (only measured from the screenshot except those indicated as verified).
- Internal design of `FLShopLayer` (grid positions in `itemPositionForNumber:`, shopkeeper text) and of `DialogLayer`.
- How shop objects with a null dictionary behave (Level001/002).
- That the screenshot corresponds exactly to 1.9c: assumed from the total match of frames and structure.

---

# Forlorn - binary analysis with Ghidra (REA) - notes

Date: 2026-11-15. Only a copy of the binary is analyzed (`~/work/Forlorn` in WSL); its SHA-256 is checked before importing: `bec38202e8a1c9276279deea03bbda221e2e8639d1c6642384ff542f47082b81` (the IPA's, Phase 0). No proprietary code is copied: the behavior is rewritten from what is observed (rule 5).

## Environment (all verified)

| Piece | Detail |
|---|---|
| WSL | 3.0.5, Ubuntu 24.04.5 (WSL2), user `guest` created manually, 4 CPUs, 7.9 GB visible |
| JDK | Temurin 25.0.5+8 in `~/tools` (SHA-256 checked). Ghidra 12.2 requires JDK ≥ 25 (`application.java.min=25`); the initial JDK 21 was incorrect and was removed |
| Ghidra | 12.2 PUBLIC_20261016 in `~/tools` (SHA-256 matches the published one). No sudo in any installation |
| Project | `~/ghidra_projects/Forlorn`, Mach-O ARMv7 detected on its own; analysis 469 s (includes Objective-C Message 297 s and Type Metadata 39 s) |

Reproducible scripts in `tools/analysis/` and `tools/analysis/ghidra_scripts/`:

- `wsl_install_ghidra.sh`, `wsl_install_jdk25.sh` - installation without sudo, resumable, with checksums.
- `wsl_ghidra_import.sh` - imports and analyzes (aborts if the hash does not match).
- `wsl_ghidra_run.sh <Script.java> args…` - runs a read-only script on the already analyzed project.
- `FL_ListFunctions.java` (CSV of functions) and `FL_Decompile.java <output> <regex|@file> [max]` (decompiles by regex of `Class::selector`).

**Pitfalls found:** Ghidra ships its own `ListFunctions.java` that shadowed the project's own (hence the `FL_` prefix); regexes with parentheses break in `wsl.exe -- bash` (pass them with `@file`); `wsl -- bash -c '…'` from PowerShell fails because of quoting (use scripts in a file).

## Analysis result

- 7,536 functions, 98.5% with a real name (`Class::selector`) thanks to the ObjC metadata; 636 classes; 1.06 MB of code in functions. List in `work/ghidra/functions.csv`.
- Methods per class of interest: `PlayLayer` 195, `BaseGameEntity` 148, `NPC` 125, `GameManager` 104, `Player` 99, `Block` 71, `Actor` 67, `Projectile` 54, `ControlLayer` 48, `NPCBunnyBoss` 40, `ItemManager` 38, `PlayerAnimationManager` 31, `MovableBlock` 31, `StateMachine` 9, `TriggerEvent` 3, `NPCManager` 9.
- `Player` includes: `update:`, `mainJump:`, `dodge:`, `airDashFinished`, `pushButton:`, `performMeleeAttack`, `handleMeleeCombo`, `performSwingAttack`, `fireProjectile:data:`, `switchStance`, `takeDamage::::::`, `playerDeath`, `fallAndRespawnAtPosition:`, `activateFireAura` / `FrostAura`, `bounceOnEnemy:`.
- Test dump: 11/11 movement functions decompiled without failure (`work/ghidra/decomp_movement.c`, 1,475 lines): `Actor::{applyGravity:, updateMovement:, propellActor:::, applyGravityModifer:forDuration:}` and `Player::{update:, mainJump:, offsetPlayerX::, pushButton:, dodge:, airDashFinished, storeDirection}`.

## First findings (from `Actor::applyGravity:`)

Direct reading of the decompilation (the `FloatVectorMult/Add` are VFP instructions on 2 floats; the constants come from the code):

- If `yVelocity > -7.0` → `yVelocity += gravity * -0.5 * dt` (terminal velocity −7.0).
- If there is no vertical lock (`lockedToY` false): `position.y += yVelocity * dt`; if there is, `applySticky`.
- If `!falling && yVelocity < -1.0` → `falling = true` and `beganFalling` is called.
- Not confirmed: the unit of `dt` (whether the caller scales it to 60 fps) and the value of `gravity` (a per-actor property).

## Limitations

- It is decompiled C from ARMv7 with VFP: readable but noisy (`extraout_*`, `unaff_*`); each constant must be checked against observable behavior before using it.
- There is no original running to compare against: validation will be against screenshots/video supplied by the project owner and against coherence with the levels (jump heights versus platform geometry).
- REA (MCP) has no disassembly provider on Windows for Mach-O; Ghidra is used directly through headless. The REA-WSL integration was not attempted.

---

# Particles, weather and lightning (milestone 3)

Source: `work/ghidra/decomp_pw.c`, `decomp_we.c`, `decomp_wf.c`, `decomp_z.c`, `decomp_tr.c`.

- **Z by type** (`PlayLayer::getZValueForType:`): `mg` 0, `B4` 20, `B3` 30, `B2` 40, `B1` 50, `NPC` 90, `P1` 120, `F4` 130, `F3` 140, `F2` 150, `F1` 160 (+1 if the name has a `+` suffix). Particle batches go at z+2 of their type.
- **ParticleBlock:** `sheetType == "particle"` is translated to ZType `P2`, which `addParticleSystem:Type:` redirects to the `B1` batch; `P1` is the weather one. `freeMode` → position type 1 (relative), otherwise 2 (grouped). `customXVar`/`customYVar` copy `customVar` to `posVar`; `startColor` is "r g b". The block is born stopped and hidden; `activateObject:0` = `resetSystem`, `deactivateObject:0` / `pauseObject:` = `stopSystem` (they are activated by section).
- **WeatherManager:** types 1 snow, 2 gentleSnow, 3 windySnow, 4 rain, 5 emberRain. `loadWeather:` (at level start, with the `weather` key of the plist) only creates the effect; `TriggerEventWeather` turns it on/off with `toggleON` / `fade`. Without fade (`fade=0`) `quickUpdateSystem` is done (20 × 0.1 s; side 4 s).
- **WeatherEffectFalling:** 1 main emitter (plist X) + 4 fillers (plist X + "Filler"). View = 480×320 (+20 in height): main at (center-x, top edge+20) with posVar (width/2, 0); left/right fillers at ±1.25·width/2 with posVar (width/8, height/2); top (+0.125·height) and bottom (−1.125·height) with posVar (width/2, height/8). It only emits the filler on the side toward which the camera is moving. Relative position.
- **WeatherEffectSide (wind):** a single emitter at the right edge (+10), posVar y = height/1.5.
- **Rain:** plus 30 `raindropHit.plist` emitters; each frame places a free one where a drop would hit the ground within the view (downward sweep in steps of 50 with `willCollide:`).
- **Lightning:** `TriggerEventLightning` `strike` (one flash, only once) or `storm` (`delay`, `delayVar`; the next bolt at rand(delay, delay+var)). `lightningFlash`: `Lightning` stroke (displacement 160, minimum 8, 3 px line, white, additive blend) at z −9 and a white additive layer with alpha 150 at z 997 for ≈0.08–0.13 s (the `CCBlink` with 0 blinks hides it afterwards).
- **Triggers:** a Trigger is an invisible Block with a texture rectangle; it executes in `activateObject:0` (when its section is activated) and `callOnlyOnce` / `calledByEvent` decide whether it repeats; the cooldown runs via actions. `TriggerEvent` adds `onCooldown`. Pending: active section and groups (`activateGroupID:`).

# Triggers and groups (milestone 4)

Source: `work/ghidra/decomp_tr.c`, `decomp_sec.c`, `decomp_ti.c`, `asm_ti.asm`.

- **Sections:** `sectionForPos:` = `floor(x/200) + countSectionsX·floor(y/200)`. Each section stores its objects (`sections`, `inactiveBlocks` for `addToDisabled`, `npcContainer`). `updateVisibility` activates (`activateObject:1`) the sections within ± `sectionViewSpanX/Y` of the one containing the camera center and deactivates (`deactivateObject:1`) those that leave; X = `ceil((screenWidth/2 / scale)/200)+1`.
- **Trigger** (Block type 8): `init` does `setTextureRect(0,0,57,57)` (base rect 57×57, scaled by `scale`); `Trigger::activateObject:` only executes with `callType==0` (group call); the player executes it by collision (`collisionCheckObject::`, type 8 → `executeTrigger`). `executeTrigger`: if not sleeping and (`!hasBeenExecuted` or `!callOnlyOnce`): marks it executed; if `callOnlyOnce` and not `calledByEvent` it goes to sleep; with `triggerDelay` ≠ 0 it waits that time before `activateTrigger`. `Trigger::activateTrigger` → `activateGroupID(callGroupID, 0, wake 1, sleep 0, callType 0)`. `Trigger::init` creates the 1.0 s cooldown (`activationCooldown`).
- `createTrigger::` reads `groupID`, `globalGroupID`, `calledByEvent`, `triggerDelay`, `sleep`, `skipReset`; the `calledByEvent` ones are NOT added to any section (only to their group); the rest are.
- **Types:** `spawnTrigger` (`Trigger.initWithID` with `spawnGroupID`, `callOnlyOnce=true`), `TriggerOnOff`, `TriggerGroupController`, `TriggerDeactivate`, `TriggerAICommand`, `TriggerEvent*` (Weather, Lightning, Sound, Shake, CameraLimit, FallDeath, SafeSpot, ToggleBG/Shadow, Tint/ScalePlayer, StopCameraMove, PassCheckpoint, propellActor), `cameraTrigger`, `TriggerCameraMove`, `teleportTrigger`, `checkpointTrigger`, `buttonTrigger`, `TriggerDialog/Shop/Tutorial/InfoText/ExitLevel`, `TriggerRandomSpawn`, `TriggerAdvancedRandomSpawn`.
- `activateGroupID:Activate:Wake:Sleep:CallType:`: for each object in the group: if Wake → `sleeping=NO`; otherwise if Sleep → `sleeping=YES`; then mode 0 `activateObject:callType`, 1 `deactivateObject:`, 2 `resumeObject:` (if it was already activated, otherwise `activateObject:`), 3 `pauseObject:`, 4 nothing. `TriggerOnOff`: mode = `activateTarget`?0 : `deactivateTarget`?1 : `resumeTarget`?2 : `pauseTarget`?3 : 4; `switchStateOnly` forces 4.
- `TriggerGroupController`: `controlGroupID` (all with `ONState`) decides `passGroupID` / `failGroupID` and activates/deactivates `callGroupID` when the state changes.

# Enemies and combat (milestone 6)

Source: `work/ghidra/decomp_ai.c`, `decomp_ns.c`, `decomp_cb.c`, `decomp_hv.c`, `decomp_cam.c`.

- **Health:** the player uses health in quarter hearts (`ControlLayer::updateHeartView:` paints one heart per 4). New game = 12 (`loadSaveNumber`), the "Admin" account 40. `Player::takeDamage` subtracts `max(1, damage)`; in ethereal mode (after taking damage) only hits with damage ≥ 10 get through; death at health 0. `Player::playerFell`: locks the camera and, if health − 2 < 1, dies; otherwise fades for 1 s and respawns at `GameManager::lastSafeSpot`.
- `NPC::setupNPC`: speed -1/-2/-3 → 1/2/3 (+up to 20% random), `aggroRange` 0 → 200, `kickBack` (-1,-1) → (4,?), `immunity` default 7, `health = startHealth`.
- **AI** (state machine with global state): `NPCGlobalState` every 20 frames → `reactToPlayer` if |dx| < `aggroRange` and |dy| < 50; `NPCPatrolState` (no ground → stop and turn; beyond `maxPatrolDistance` → return); `NPCChaseState` (no ground → `abortChase`; every 20 frames `facePlayer`; `runCustomChaseBehaviour`); `NPCMelee`: every 10 frames, if |dx| < `swingWidth` → `swingAttack` (anim `attack`, `checkForHit` after `swingDelay`, box `swingWidth`×`swingHeight` adjacent in the facing direction, `takeDamage(pos, kickBack, damage, 5)`), `attackFinished` with `attackCooldown`.
- **Player combat:** `performMeleeAttack` (combo 1-3, `melee3_unlocked` forced to YES, air = combo 0), hit delay 0.13 s (ground) / 0.06 s (air), `performSwingAttack` → `PlayLayer::swingAttack::::::::::::` with the box `getControlRect:1` (100 wide in front). The float arguments (damage, exact type) were not recovered from the decompilation.
- **Camera:** see milestone 5.
- **Piece-based animation (PA):** `<Type>_AnimDesc.plist` → `animationContainer[<frame>]` with `sprite_N {texture, tag, position, rotation, scale, flipped, zValue}`; `enemyDefinitions.animations.<anim>` gives delay, frames (or list), `looped`, `usesParts`, `animFrameName`.

# Milestone 8 - Player combat, NPCBunnyBoss and NPCKnightChampion (decompiled with Ghidra in WSL2)

**Damage types** (`PlayLayer::getDamageTypeFromString:`): Fire 0, Frost 1, Magic 4, other 5. In hits: projectile Fire 0 / Ice 1, melee Fire 2 / Ice 3 (`Player::performSwingAttack`: Ice 3, Fire 2), physical 5. `NPC::takeDamage:`: immunity 0 rejects types 0 and 2, immunity 1 rejects types 1 and 3, `immuneToRanged` rejects <2, `immuneToMelee` rejects 2 and 3.

**Player** (`Player::pushButton:5`): with no enemy within reach (`lookForEnemy` -> `willHitEnemy::`: any active object `myType 1`, including the boss's entire box) it fires; with an enemy it strikes. Melee: damage 1 / 1 / 2 in the combo (air 1), delay 0.13 s ground / 0.06 s air. Projectile: `maxBulletDuration` 0.6 s, `bulletCooldown` 0.4 s (3 projectiles in reserve), speed 10 per frame, size from the plist 15×22, origin at (spriteWidth/2 + 20, −5). `Projectile::collisionReact:` -> `deactivateObject:5` (animation `hit`); `PlayLayer::handleProjectileCollision:` -> mode 3 (bounce) if the target is `immuneToRanged`, 4 (absorb) if it rejects. `collisionCheckObject:` ignores `playerExclusive` blocks for everything that is not the player.

**NPCBunnyBoss:** health 180 (`specificReset`); tummy `DummyHitRect` 100×150 at pos+(−20,−60) (`immuneToRanged`), head 50×120 at pos+(0,60); the `DummyHitRect` boxes are centered. `takeDamageFromPart:` (0 tummy / 1 head): the head uses the light (`bbLight_` 1 blue = immune to types 1 and 3), rejects melee (2,3); the tummy rejects projectiles (0,1); head ×10 damage; health −= damage; tummy −= damage (15) -> `deactivateTummy`, `activateHead`, `sleepBB` (random light); head: 3 hits -> `startPhaseTwo` (1–2 s -> `spawnAdds` if health < 131 with `BBSpawn01/02/03` at random; 6 s -> `endPhaseTwo`). Head exposed 10 s (`CCDelayTime`), groups `icePlat`, `hintArrow`, `arrowIce`.

Attack: `NPCBBAttackState::enter` -> `round(2u) == 0` or phase 2 = spit, otherwise strike; `initiateMeleeAttack`: dx = registered_player_x − boss_x, ≥ −140 -> `attack3`, ≥ −280 -> `attack2`, otherwise `attack1`; indicator at (registered_x, base of the boss box + 3), `checkForHit` at 1.2 s with the 150×400 box (`getControlRect:1`), knockback 5 (20 in `attack3`) × 10, NPC damage, shake 0.3 s. Cooldown = 2× `attackCooldown` ±50% (0 after the spit). Spit: 0.6 s -> group `BBA1` / `BBA2` alternating (20% `BBA3`) activate and then deactivate. Death: `BBlock` deactivate, shake (0.8 s), `'death'` -> `spawnSBT`, `callTriggerID` (`'BBDeath'`). Bar: `updateBossHealthBar:` health/180.

**NPCKnightChampion** (BK's class): inherits from `NPCMelee`; `dmgPerPhase` 10, `immuneToRanged` always except when tired, `NPCKnightChampion::takeDamage` ignores type 5 and updates the bar (health/maxHealth). `runCustomChaseBehaviour`: every 10 frames with `readyToAttack`: |dx| ≥ `swingWidth` -> if |dx| < 500 and u > 0.8 chain; otherwise: 2 hammer strikes in a row -> chain, <2 chains -> u ≤ 0.3 chain else hammer strike, otherwise hammer strike. Hammer strike/chain: damage 2, `freezeActor`, anim `attackBig` (`checkForHit` at `swingDelay`) / `attackChain` (`fireChain`). `ChainTip` = Projectile type 5 (damage 1, knockback 4,4, `spikeBall_001` / `chain001`): `MoveTo` ease-out to pos + dir·(min(400,|dx|)+[100,200]) and return ease-in, duration 2·d/(r+400). `tookDamage`: accumulates the damage; ≥ `dmgPerPhase` -> `angry`, immune to everything, shake 1 s, after 1 s `beginChargeAttack` -> `angryToRun` -> `NPCChargeState` (speed `chaseSpeed`) until `!groundExists || wallExists` -> `roadIsBlocked` -> `tired`: both immunities off, `runToTired`, 4 s `tired`, `tiredToNormal`, `wakeUp` (ranged-immune, counter to 0).

**Pending decompilation:** `ChainTip` / `FLChain` (drawing), trap (damage of the `BBA*` spit), `NPCChargeState::runCustomChargeBehaviour:`, missing delays (ice reset, spit group duration).

# Milestone 9 - Trap, TrapArea and NPCCaster (decompiled with Ghidra in WSL2)

**Trap** (`BlockWithAction`): `commonSetup` stores `fireInterval` (bInt) and `bulletMaxDuration` (bDur); `maxProjectiles = ceil(bDur/bInt)+1` projectiles in reserve (`createProjectiles::`, `projTarget` 0 = against the player). `runActionStartup` -> after delay `startAction`: `showLight` + `fireProjectile`; if `fireInterval != 0` it repeats every `fireInterval`. `fireProjectile`: rotation 0 -> velocity (bSpeed, 0); otherwise heading (sin(a), cos(a)) * bSpeed with a = (rotation [+180 with flipX]) · π/180 applied with `bulletDirection = -getDirection` (the art faces left: rotation −90 = downward). `setupCooldownWithAction:`: bDur == -1 = permanent; otherwise `CCDelayTime(bDur)` + action.

**TrapArea:** `fireProjectile` = `activateChildren` (each child `setSleeping:NO` + `activateObject:`) and the cooldown action `deactivateChildren` after bDur s. The children are linked when the level loads (`readPlist` -> `addToConnectedChildren:`) with `lockedTo` = the parent's ID.

**Damage to the player** (`Player::takeDamage::::::`): Fire stance ignores types 0 and 2 (`activateFireAura`), Ice stance ignores 1 and 3 (`activateFrostAura`); the rest subtracts `max(1, damage)`. Contact with `damaging` blocks: `takeDamage(pos, kick 4, block damage, type)` from `collisionCheckObject:`.

**Dot projectile:** `projectileAnimation.plist` defines only `hit` (5 frames at 0.06 s) and 10×10; frames `kProjFire_Dot_start_001`, `kProjFire_Dot_hit_001..005`. Name -> type (`Projectile::getProjTypeFromName:`): contains `kProjFire` 0, `kProjFrost` 1, other 4.

**NPCCaster:** `setupNPC:` reads bSpeed, bDur, bInt, bScale, bType, projectileOffset, useArrow and creates `ceil(bDur/bInt)+1` projectiles; `commonCasterSetup:` reads attackDelay, attackCooldown, attackDistance (distance ×(1 + 0.1·u)). `runCustomChaseBehaviour`: every 10 frames, with `readyToAttack` and |dx| < `attackDistance`: `facePlayer` + `initiateAttack` (freezes, anim `attack`, `executeAttack` at `attackDelay`): the projectile leaves from pos + (offset.x·direction, offset.y) with `xVelMod = yVelMod = 4`.

**Pending decompilation:** `TrapLaser` / `BlockLaserExtender` / `BlockLaserReciever`, `TrapFalling`, `Arrow`, `ProjectileAnimationManager` (impact effects).

# Milestone 10 - TrapLaser, LaserBeam, TrapFalling (Ghidra in WSL2)

**TrapLaser** (subclass of `Trap`): `initTrap` = `Trap::commonSetup` + `setupCooldownWithAction(deactivateLaser)`. `createLaser:MaxLen:` creates the beam with `PlayLayer::createLaserBeamWithTexture` (texture `frostLaser_01.png` if `laserType == Frost`, otherwise `fireLaser_01.png`; `projType` 1 Ice / 0 Fire; color blending with `setBlendFunc`; added to `tempEffectsSheet`) and links it as a child (`addToConnectedChildren`, `m_pID`). `updateLaserDirection`: rotation (+180 if `flipX`, `fmodf` 360): −90 -> direction 4, 90 -> 2, 180 -> 1, other -> 3. `fireProjectile` = `activateLaser` (+ cooldown action if not permanent); `resumeObject`/`pauseObject` activate/deactivate and show/hide the light (`showLight`/`hideLight`).

**LaserBeam** (subclass of `Projectile`): anchor (0, 0.5); `maxLength = maxLaserLength`; damage 1; `myType 3`. `update:`: width += 10 × `speedMod` per frame (capped at `maxLength`) and `scaleX` = length / texture width; if `hitShowing`, places the impact particle at pos ± (length − 10) according to the direction and, after 2 frames without collision, stops it. `setDirection:` 1 right (rot 0), 2 up (rot −90), 3 left (rot −180), 4 down (rot 90) with gravity/angle of the impact particle in the opposite direction. `rect`: box aligned to the beam with height = `spriteHeight × 0.8`. `doGroundCheck:`: against type 1 blocks it uses `checkCurveCollision(Side)`; the others, `collisionReact:` (shortens the beam to the object's edge; ignores objects with the same `m_pID` / `m_ID`; type `0x19` = pressure plate `isPressedDown`). `updateLaserLength`: width = max(0, distance), brightness `updateShineEffect` (particle `laserBeamParticle.plist`, `posVar.x` = length / 2.2, color `0xffb2b2` fire / `0xb2b2ff` ice).

**TrapFalling** (subclass of `InteractiveBlock`): `boxHeight` = height of the trigger zone; `dmgType` physical (5). Action (`createShakyAction:3`): `CCRepeat(Sequence(MoveBy(0.05,(5,0)), MoveBy(0.05,(-5,0))), 3)` -> `EaseIn(MoveBy(0.7, (0,-300)), 2)` -> `DelayTime(0.2)` -> `sleepAndDeactivate` (asleep + invisible). `changeBoundingBox(0)`: type `0x17` and `boxModified` (rect = zone under the icicle: x = pos − width, double width, y = pos.y − height/2 − `boxHeight`, height `boxHeight`); `changeBoundingBox(1)`: type 6 and normal rect (damage). `PlayLayer::collisionCheckObject:` with the player: type `0x17` -> `activateShaky` (only if not sleeping or already running), types 4 and 6 -> `takeDamage(pos, kick (4,4), damage, dmgType)`. `resetObject` restores opacity, box and `runningShaky`.

**Level data:** only Level002 has `trapLaser` (8) and `trapFalling` (3); there are no `laserExtender` / `laserReciever`. The `damaging` blocks with `lockedTo` = the ID of a `moving` block (Level001 spears, Level002 runes, Level005 flame platform) are connected children that travel with it.

**Pending:** `BlockLaserExtender/Reciever` (not used), `ProjectileAnimationManager` (impact effects), `Arrow`.

# Milestone 11 - NPCHopper, NPCBouncer, NPCCharger, NPCBomber, NPCFlamer, NPCJumper (Ghidra in WSL2)

**NPC base:** `setupNPC:` reads `speed` (-1 -> 1, -2 -> 2, -3 -> 3, 0 -> 1, + up to 20% random), `chaseSpeed`, `aggroRange` (0 -> 200; the level instance's value rules), `attackCooldown`, `health`, `kickBack` ((-1,-1) -> 4), `jumpable`, `ignoreJumpDamage`, `ignorePlayer`, `immunity`, `immuneToRanged`. `NPCGlobalState::execute`: every 20 frames, if it is not aware, not dead, not `ignorePlayer`, and (|dx| < `aggroRange` or `canSeePlayer`: on screen and in front) and |dy| < 50 -> `reactToPlayer`. `NPC::reactToPlayer` = only `setAwareOfPlayer`. `hitLeft`/`hitRight`: `xVelocity` 0, `abortChase`, flip. Contact damage from blocks/enemies type 4/6: `takeDamage(pos, (4,4), damage, dmgType)`.

**NPCHopper** (SBT, SBT2): only `reactToPlayer` -> `NPCChaseState`, `abortChase` (returns to patrol if it was chasing) and `hitLeft`/`hitRight` -> `abortChase`: it is a walker without an attack (no jump logic of its own). SBT2 carries `ignorePlayer`.

**NPCBouncer:** `setupNPC:` sets modified gravity and a `DummyHitRect` of width × height (× 0.66 on Fireling/Frostling) type 1 with the enemy's immunity; `myType 4`. `liftOff`: anim `up`, `yVelocity = random(4, 6)`, looks at the player if chasing. `hitGround` (falling): anim `bounce` and `xVelocity` 0; when `bounce` ends -> `liftOff`; `beganFalling` -> `down`. `groundExists`: always YES. `reactToPlayer` -> `ChaseState`.

**NPCCharger / NPCBomber** (same code): `reactToPlayer` -> `turnTowardsPosition` + `NPCChargeState` + anim `run` + `xMaxVel = chaseSpeed`. `NPCChargeState::execute`: if `!groundExists` or `wallExists` -> `roadIsBlocked`, otherwise `runCustomChargeBehaviour:`; `NPC::groundExists:` always returns YES in state 3 (charge), so only walls count. `roadIsBlocked` (charge only): `idleTimer = -1`, Idle state and `DelayTime(2.0)` -> `restoreFromCharge` (Patrol, `xMaxVel = speed`). `runCustomChargeBehaviour:` every 5 frames: if it has already passed the player (dir 1 and x > player.x, or dir -1 and x < player.x) and distance > 50: if 0.9 - chanceMod < random[0,1) -> `chanceMod = 0`, `roadIsBlocked` and `propellActor(dir·5, ?)`; otherwise `chanceMod += 0.01`.

**Bomber:** `blastRadius` (0 -> 100); `takeDamage` with type 5 -> `detonateBomb`; `tookDamage` if it died -> `detonateBomb`; `handleActorCollision:` -> `detonateBomb`. `detonateBomb`: only once; if distance to the player <= `blastRadius` -> `takeDamage(pos, (0,0), 1, 6)` and `propellActor(±12, 12)` (+12 if the player is to the right); `CCCircleAlert::circleWaveWithStartR:EndR:Duration:`, `playEffect Explosion_01`, `explodeEffect` (`fireExplosion.plist`); `NPCDeath` and `deactivateObject`. Effects: `fuseBurnEffect.plist` on the bomb.

**NPCFlamer:** `fireOffset = (103, -8)`; starts `readyToAttack`. Flame: Block with texture `FireTrap_r_looped_001.png` (if `immunity == Fire`) or `FireTrap_b_...`, rotation 90, type 6, damage 1, `dmgType` = immunity, scale (0.8, 1.2), animated, z `0x33`; particles `flamethrowerFire/Frost.plist` at the nozzle (offset (-20, 0)) and `smokeEffect003.plist` on the backpack. `runCustomChaseBehaviour:`: counter +1 per frame; with `readyToAttack` and counter > 10: counter 0 and if |dx| < 150 -> `facePlayer` + `fireFlamer` (freezes, `readyToAttack = NO`, `dontReactToDamage`, anim `toFire`). `animationFinished(toFire)` -> `executeFire` (anim `fire`, places the flame, `fireTimer`: `DelayTime(3 + (random·2 - 1))` = 2..4 s) -> `fireFinished` (flame off, anim `fromFire`) -> `animationFinished(fromFire)` -> `attackFinished`: without `attackCooldown` -> `resetAttack`; with it, Idle for `attackCooldown` s and `revertToPreviousState`.

**NPCJumper** (StoneFish and blobs): `setupSpecial:` reads from the instance `jumpForce` (point), `jumpForceVar`, `jumpForceXMin`, `jumpDelay`, `jumpDelayVar`, `gravityMod` and `gravityModVar` (absolute values); `ignoreGravity = YES`. `startJumpDelay`: invisible, position = spawn + (random·2 - 1)·`maxPatrolDistance`, Idle and `DelayTime(jumpDelay + random·jumpDelayVar)` -> `performJump`: visible; xVel = (random·2 - 1)·var.x + force.x with |xVel| >= xMin; yVel = random·var.y + force.y; `gravityModifier = gravityMod + random·gravityModVar`; `scaleY = ±1` according to the sign of xVel; state `NPCJumperJumpState`: each frame yVel -= gravity·`gravityModifier` (down to -7), xVel *= 0.99 if |xVel| > 0.01, position += velocity, `updateRotation` (atan2 of the displacement) and if y < spawn.y - 50 -> `startJumpDelay`.

**NPCArcher** (BOW): `executeAttack` = `NPCCaster::executeAttack` and, if the active projectile is an `Arrow`, `fireAtPos:` the player's position; **NPCLaser** (FirelingLaser): like the Flamer but with a `LaserBeam` of length 400 (it does not appear in the levels).

# Milestone 12 - AIBrain, AI commands and NPCCinematic (Ghidra in WSL2)

**Commands** (`AICommand`, `commandType`): 0 Idle (`duration`), 1 Goto (`target`), 2 RunAnimation (`animName`), 3 Deactivate, 4 ResetAnim, 5 Dialog (`textGroupID`, `duration`), 6 SpawnGroup (`groupID`), 7 PowerOffBrain, 8 PlaySound (`soundName`, `volume`). In the level they live in `commandContainer` (`groupID` + `commands` -> `command_N`, in order of N).

**TriggerAICommand** (`initWithTarget:AndCommandGroup:`: `callGroupID = targetGroupID`, `commandGroup = commandGroupID`, `callOnlyOnce = YES`, type 8): `activateTrigger` takes the target group (or the player if it is "player"), and for each object does `purgeBrain`, `queueCommand:` for each command in the group and `activateBrain`; then `playTriggeredSound`.

**AIBrain::runNextCommand:** takes the first from the queue and: Idle -> `idleTimer = duration` + `NPCIdleState`; Goto -> `setTargetPosition` + `NPCGotoState`; RunAnimation -> `resetAnimState` + `runAnimation:`; Deactivate -> `setSleeping:YES` + `deactivateObject`; ResetAnim; Dialog -> first element of the text group: `activateObject`, `fadeIn(0.4)`, and after `duration` `fadeOut(0.3)` (the bubble is a text block of the level); SpawnGroup -> `activateGroupID:Activate:Wake:...` `(group, 0, 1, 0, 0)`; PowerOffBrain -> executes the next one and `brainOverride = NO`, `brainShuttingDown`; PlaySound -> `GameSoundManager::playEffect`.

`NPCCommanderState` (state 5): each frame, if the brain has commands -> `runNextCommand`; otherwise -> `brainOverride = NO`, `idleTimer = -1`, returns to the previous state and `brainShuttingDown`. `NPCGotoState` (state 4, anim `walk`): turns toward the point (`turnTowardsPosition`), advances `speed * delta * direction` in X limited to the remaining distance (no collisions; only if not `locked`) and at < 1 point of distance `revertToPreviousState`; on exit `leftState:`.

**NPCCinematic:** `setupNPC:` reads `ignoreGravity`, `myType = 5`; `setIgnoreDamage:` always YES; `reactToPlayer` empty; initial state Idle with no global state (does not look at the player); `collisionReact` / `collideWithGround` only if it does not ignore gravity; `animationFinished:` from `idle` -> `resetAnimState` and, with probability 0.8 yes / 0.2 no according to `random`, `idle` or `idle2` again (the TS); `idle2` -> `idle`. The witches (Witch) use `idle` in a loop with `startled` / `scream` available for commands.

`NPC::runFirstSpawn`: calls the group `spawnCallTriggerID` the first time the NPC enters play (Level004's BK calls `BKStart`).

**Level data:** only Level004 has commands: groups `BKG` (RunAnimation `idle`, Dialog `BKTXT01` 2 s, Idle 2 s, Goto (8613, 1804), Deactivate) and `BKG1` (RunAnimation `idle`), and two `TriggerAICommand` on the group `BK` (the one at (8146, 1815) is touched by the player; the `BKStart` one is called by the BK itself). Text `BKTXT01` at (8135.9, 1923.8), `chat`, `flipBubble`, width 190.4.

**Pending decompilation:** `DialogLayer` (bubble and `TriggerDialog`), floating/tutorial texts.

# Milestone 13 - BlockItem, ItemDropper, ItemManager, BlockDestructable (Ghidra in WSL2)

**Data:** level `itemContainer` (`itemType`, `position`, `chance`, `isDropped`, `activationGroup`, `defaultGroup`, `uniqueID`, `dontReset`) and NPC/block `dropItem` (`dropType` single or multiple; multiple: `itemsToPickMin/Max`, `evenCountChance`, `items` -> `item_N`, each single or multiple with its `chance` as weight). `ShopItems.plist` gives per `itemID`: `iconName`, `animationType` (`kitemAnimStatic` 1, `kItemAnimHover` 2, `kItemAnimSink` 3, `kItemAnimBounce` 4; other 0), `instant`, `scale`, `unique`, `title`. Icons: `gem_green` (Coin1), `gem_blue` (Coin2), `gem_red` (Coin5), `FLHeart_04_001` (Health, sink, scale 0.8), `item_heart_of_fire`, `item_elemental_sword` (all in `UISheet`).

`PlayLayer::createItem:`: key = `uniqueID` or `itemType`; if `ItemManager::isItemPickedUp:` -> it is not created; otherwise, `BlockItem` at the position and, if not `isDropped`, it is added to its section. **BlockItem:** `myType 0`, block type `0xf` (pickable), `gravityMod 0.8`, `xVelVar 2`, `xVelDefault 1`, `yVelVar 3`, `yVelDefault 5`. `updateStartVelocity`: xVel = ±(`xVelDefault` + random·`xVelVar`) (random sign), yVel = `yVelDefault` + random·`yVelVar`. `update:` per frame: if yVel > -7 and not Sink: yVel += gravity·`gravityMod`·(-0.5)·delta; xVel *= 0.98 if |xVel| > 0.05 (otherwise 0); position += velocity·delta. Sink: yVel = -0.2. `collisionReact:` after `MovableBlock`: ground (3) -> yVel = 0; walls (1, 2) -> xVel *= constant. `pickup`: `instantUse` -> `ItemManager::instantUse:`; otherwise `addToInventory:` (and if it has `uniqueID` it is marked `skipReset` / `uniquePickedUp`); for ids containing `kItemCoin` or `kItemHealth` -> `PlayLayer::pickupCoinAtPosition:Type:`; always `activateGroupID(activationGroup, 0, 0, 0, 0)`.

`ItemManager::instantUse:`: `kItemHealth`: if health >= `playerHealth` it does nothing, otherwise `updatePlayerHealth(health + 2)`; `kItemLife` -> true; `kItemCoin1/2/5/10/20` -> `addGoldToPlayer(1/2/5/10/20)`. `addGoldToPlayer:` adds (ignores negatives). `itemSpecificEvent:` (unique objects): `kItemFireStance` -> `setFirestance_unlocked`, `showFireShield`, `setFireStance_unlocked`; `kItemMelee` -> `setMelee_unlocked`; `kItemMelee3` -> `setMelee3_unlocked`; `kItemHeartPiece` -> `ControlLayer::pickupHeartpiece:(count)` (with 4 pieces `consumeHeartpieces` -> `addHeart`); then `checkForItemSensitiveActivation:`. `pickupUniqueItem:` saves `uniqueID` in `uniqueItems`. `pickupCoinAtPosition:Type:`: `coinEffect` particle with color (Coin1 green (0.25,1,0.25), Coin2 blue (0,0.5,1), Coin5 orange (1,0.5,0)), sound `gem01.caf`, `ControlLayer::incremenGoldByOne` (the counter goes up one by one until `playerCoins`).

**ItemDropper:** single: random[0,1) <= `chance` -> drops; multiple: n = `itemsToPickMax` (or random between min and max; with `evenCountChance` rounded); roulette: r = random, accumulates chance_i / (1 - sum of those already chosen) and picks the first non-repeated one with r <= accumulated; repeats until n. `spawnItemsAtPosition:` places each non-picked-unique object at the position, adds it to its section and activates it; nested `ItemDropper`s are expanded.

**BlockDestructable:** block type `0x1b`, `myType 10`; `health` / `startHealth`, `damageType` -> immunity (`getDamageTypeFromString:`), `immuneToRanged`, `hitParticle` / `destroyParticle` ("0" = none), `switchGroupID` (called on destroying it), `dropItem`. If the texture name contains `_0.png` it uses frames `_1` / `_2` according to health (> 0.66, > 0.33, rest). `takeDamage:::`: ignores the immune type (`immunity` 0 ignores 0/2, 1 ignores 1/3) and ranged ones if `immuneToRanged`; subtracts health, blinks; at <= 0 -> `destroyBlock`: sound, `activateGroupID(switchGroupID, 0, 1, 0, 0)`, stops colliding, `FadeOut`, and `ItemDropper::spawnItemsAtPosition:`. `resetObject` restores health.

**Gold on screen:** `ControlLayer::updateGoldCounter` / `fastUpdateGoldCounter` / `incremenGoldByOne` show `playerCoins` with `goldLabel_` and `coinSprite_`.

**Pending:** `superContainer`, `BlockObjectSpawner`, `ItemSelectLayer` / inventory, usable objects (`activateItemEffect:`: potions, `kItemTimeWarp`, `kItemElementalBomb`), shop.

# Milestone 14: the witch's shop (FLShopLayer, ShopMenuItem, ItemInstance, GameStoreManager)

`FLShopLayer::initShopLayerWithSetup:BGImg:` (0x84830): black `CCLayerColor` with alpha 150; captures touches with forced priority; inner layer at (0,-5); background = frame `shopUI_<img>.png` (sheet `shopUI_<img>.plist`) in the center; `Button_Exit` button (`closeShop`); `Button_Buy/_Dwn` button (`onBuy`) with the menu at (365, 66); `TextArea` with `shopKeepMessage` (font `chatFont.fnt`, width 200, anchor (0,1)) at (58, 96); `gem_green` gem rotated 45° with anchor (0; 0.5) and `CCCounterLabel` (`goldFont.fnt`, anchor (1; 0.5), scale 0.9, yellow color) at (270, 282) (+6 in x for the gem).

`itemPositionForNumber:`: x = width/2 + {−135, 0, +135}[n % 3]; y = 203 for n < 3 and 122 for n ≥ 3 (constants at 0x85220/0x85224).

`ShopMenuItem::setupItem`: normal icon = `iconName`; selected = `iconName` with `.png` → `_on.png` if it exists; sold out = `_off.png`. The icon goes at (0, +30) from the object's origin; the `PriceLabel` (anchor (0.5; 1), position (0, −2), scale 0.8) hangs below.

`selectItem:`: format `"<cg>%@</c>\n%@"` with title and `saleDescription`; `showDescription:` changes the text and shows it with a 0.4 s fade. `onBuy`: without gold → sound `OOT_Error.caf` + Poverty alert; if `getItemCount(itemID) < maxCount` or `maxCount == 0` → direct purchase if the price < 50 (0x32) or `askPurchaseItem:` (Buy Item alert, buttons Cancel/Buy); otherwise → Maxed Out. `FLAlert:Clicked:` purchases only if the confirmation's second button is pressed. `purchaseItem:`: `withdrawGold`, `addToInventory`, updates the gold, `checkDeactivateItem:` (sold out if `isItemPickedUp(uniqueID)`) and sound `unlock004.caf`. `closeShop`: `resumeGame` and `fastUpdateGoldCounter`.

**ItemInstance:** `createItem:` = (`itemID`, null `uniqueID`, quantity 1, null dictionary); a unique object without `uniqueID` uses its `itemID`. Title, description, `saleDescription` (otherwise `description`), `iconName` (empty or null → `icon_none.png`), `price` and `maxCount` come from `setupDict`; `GameStoreManager::getSetupDictForItem:` looks up `ShopItems.plist[itemID]` and, if it has `ranks`, the rank `"%02d"` from `ItemManager::getRankForItem:` (unresolved). An unknown identifier gives a null dictionary → everything blank and price 0.

**ActionButton / PlayLayer:** `registerActionTrigger:` chooses the type (dialogue 2, shop 3, tutorial 4, otherwise teleport 1) and calls `showActionButton:`, which uses the trigger's `buttonPosition` and launches three actions (fade, scale and sway). `pushActionButton` → `showShop:` → `FLShopLayer` and `PlayLayer`'s `onExit`.

**Unresolved:** position of `Button_Exit` (ambiguous vector sum in the disassembly), `PriceLabel`, `ItemManager::getRankForItem:`, the `FLAlertLayer` function (uses the frame `square01_001`, which is not in any sheet).

# Milestone 15: sound (GameSoundManager, PlayLayer, PlayerEffectsManager)

Original engine: `SimpleAudioEngine` / `CDAudioManager` (CocosDenshion) with `GameSoundManager` (preloaded effects, background music, loops with identifier).

- **Music:** `PlayLayer::initLevel` rewinds, sets volume to 0, `playBackgroundMusic:`, pauses it and calls `resumeBGMusic:` (`fadeInMusic:` up to `BGMusicVolume`).
- `PlayLayer::playSound:forObject:`: volume = `getSoundVolumeForObject:` (distance from the view center to the object: 1 − d/r with r = zoom·0.9 + 300, 0 otherwise); if > 0, `playEffect:pitch:pan:gain:` (1, 0, volume).
- **PlayerEffectsManager:** `footstepsActive_`, `stepTimer_` initial 0.22 and threshold 0.32; `typeToSound:`: 1 dirt, 2 wood, 3 and 5 grass, 4 snow, other dirt, file `%@_%02d.caf` with `round(random·2)+1` different from the previous one; `touchedGround:` receives the `mType` of the block stepped on.
- **Others:** `Player::hitGround` alternates `Land1`/`Land2`; `performMeleeAttack` uses `frostblade06` / `fireblade01`; `pushButton:` `Frostbolt_cast` / `Fireball_cast`; `switchStance` `FL_Froststance` / `FL_Firestance`; `pickupCoinAtPosition:Type:` `gem01` with gain 0.7; `BlockDestructable` `pot_shatter`; `Projectile::deactivateObject:` `hitSound` (only `kProjFire_Fireball_hit` and `kProjFrost_Frostbolt_hit` in `projectileAnimation.plist`); `pauseGame` pauses the music and the loops; `FLShopLayer::purchaseItem:` `unlock004`; `AIBrain::runPlaySoundCommand:` `playEffect` with `soundName` / `soundVolume`.

# Milestone 16: checkpoints (BlockCheckpoint, CheckpointTrigger, GameManager)

`BlockCheckpoint::activateCheckpoint`: first collision → `activateGroupID:` with `callGroupID_`; if it was not active: `Player::setSpawnPosition:(x, y − height/2 + playerHeight/2 + 5)`, `setLastStance:` (1 if not Ice), `setSkipReset:`, and if visible `runCheckpointAnimation`, `showCheckpointText` (`CCLabelBMFont` «Checkpoint» with `goldFont.fnt`, rises with `EaseExponentialInOut` and fades), `saveObject` (→ `GameManager::passedCheckpoint:` saves `kLastCheckpoint = p_uID`), bolt and particles (`shineMedium.plist`, `checkpointSparkle.plist`). `loadObject`: leaves it activated and, if it is `isLastCheckpoint:`, the player's `setStartPosition:` at the same point. `setupStones`: five stones `checkpoint_stone_0N(_off).png`; position (33,41), (19,30), (15,27), (38,25), (46,28) in the block.

`CheckpointTrigger` (trigger variant): `setSpawnPosition:` with its position and a group that does not reset. `PlayLayer::willHitEnemy:`: enemies (`myType 1`) and the special registry (`myType 9` and 10: switches and destructibles).

# Milestone 17: restart on death and DialogLayer

`Player::playerDeath`: disables the interface, `dead`, and after a delay calls `resetLevel`. `PlayLayer::playerDied:`: `stopAllLoopedSounds`, `fastUpdateGoldCounter`, `stopCameraMove`, `fadeOutInfoText`, `toggleBackground`; with the parameter at 1 (full restart) it sets the spawn position and lives; `resetLevel:` iterates over `refereceContainer` and sends each object `resetObject` (or `fullResetObject`) and `deactivateObject:1`; then `player.resetObject`, `refreshView`, `setLastSafeSpot:` and the music returns.

`resetObject` by type: `BaseGameEntity` (spawn position, default sleep, original `spawnedByTrigger`, default `skipReset`, ON state to 0, deactivates), `NPC` (initial health, alive, empty order, initial state, `deactivateObject:1`), `MovingBlock` (`fullReset`), `BlockDestructable` (initial health), `BlockItem` (falls asleep again and `firstRun` to 0 except `uniquePickedUp`), `Trigger` (`hasBeenExecuted = 0`, default sleep). All are skipped if `skipReset`: it is set by `BlockCheckpoint` (on itself), `CheckpointTrigger` (its group), `TriggerDialog` when activated and unique objects when picked up (and their activation group).

**DialogLayer** (0x44d2c): layer with its own touches (priority −1, swallows); pages of the text group ordered by `order`; black bar (sprite colored black, opacity 150, scaled to 420×100); `bluearrow.png` and `bluesquare.png` at (240, 20); the page's `TextArea` at (240, 110), 0.5 s fade; `ccTouchBegan:`: without the fade finished → `showAll`; finished → next page (`fadeOut` 0.3 s, `FL_Dialog_Next.caf`) or, on the last one, `OOT_Dialogue_Done.caf` and resume → `removeMe` (activates `endCall` and `callGroup`). `PlayLayer::startDialog::::` sets `dialogActive` (the action button does not work meanwhile). `TriggerDialog::requestActivation`: with `requiresItem` it checks the inventory (`itemContol`); if it passes, it puts the trigger to sleep and opens `passGroup`; otherwise `failGroup`. `GameManager::showItemTut`: window `tutorial_item.png` only once (called when closing the shop).

Real notice texts of the pause: Quit Game / Quit and return to the menu? (Cancel, Yes), Restart Level / Restart the level?, BG Music Volume: %i%%, Effects Volume: %i%%.

# Milestone 18: tutorials and objects (TutorialPopup, ItemManager, FLItemButton)

`TETutorialPopup::runEvent`: creates `TutorialPopup` with `tutorialImage`, registers `doFinishCall` and shows it; `doFinishCall` calls `callGroupID` with activate+wake.

`TutorialPopup::initWithFile:`: black `CCLayerColor` alpha 150, inner layer, image loaded in RGBA8888 in the center, `Button_Exit` button (`closeTutorial`) at (−190, height/2 − 35) relative to the image. `FLAlertLayer::show`: inner layer at scale 0.1 with `ScaleTo` + `EaseElasticOut`, background with fade, `addChild` to the running scene (without pausing the game). `PlayLayer::showTutorial:` (`TriggerTutorial`, action-button type 4): pauses the music and creates a `TutorialLayer` with the trigger's dictionary; pauses the world with `onExit`.

**ItemManager:** `addToInventory:` → `instantUse:` (coins, `kItemHealth` +2, `kItemLife`); otherwise `pickupUniqueItem:` (saves `uniqueID`), inventory by `itemID`, `pickedUpNewItem:` (a usable goes to the first free slot of 3 and the first one is the active one) and `itemSpecificEvent:` (`kItemFireStance`, `kItemMelee`, `kItemMelee3`, `kItemHeartPiece`; then `checkForItemSensitiveActivation:`).

`useItem:` = `canUseItem:` (the potion only with health < maximum) + `consume:1` (consumables) + `activateItemEffect:`: potion → `updatePlayerHealth(playerHealth)`; `kItemElementalBomb` → to each active NPC at ≤ 200: `takeDamage` with type 2 (Fire) or 3 (Ice) and `playMeleeHit`, plus a red or blue `CCCircleWave`; `kItemTimeWarp` (and `ManaPotion` / `OrbOfShadow`) → ghost trail, the player immune to time, `updateGlobalTimeWarp:(0.5)`, `Player::updateTimeWarp:(1.0)`, an 8 s action that restores it and `lightningFlash`. `getRankForItem:`: 1 if there is no other value.

**Interface:** `ControlLayer::startItemTimer` (hold) → `showItemSelectMenu` (`ItemSelectLayer`: pages, three slots, drag and drop); releasing earlier → `FLItemButton::activateItem`. `FLItemButton`: `icon_none` + background `icon_bg.png` + unit count.

# Milestone 20 (2026-11-19): comparison of reference screenshots of the original game with the Android port, correlated with the binary

**Purpose:** the screenshots served as visual references of the original game, to compare its behavior and presentation with the Android port. Each difference between what the original shows and what the port does was the starting point for investigating the cause in the binary and then correcting the implementation (sections A to F below, and the changes in later milestones). **Material:** 9 JPGs taken from videos of the original game (earlier versions and 1.9c mixed; each one annotated by the project owner). They were working reference material and are no longer kept in the repository (see the note at the top); the analysis and checks below are the record of that work. **Method:** compare each screenshot with the port → search the binary for the class/string that explains it (Ghidra `work/ghidra/decomp_pause.c` and `decomp_map.c`, resolved with `tools/analysis/resolve_cfstr.py`; helper `tools/analysis/fnc.sh`). **Legend:** [O] observation in screenshot, [V] verified in the binary/data, [I] inference, [H] hypothesis, [?] pending.

## Index of screenshots

| # | Content (annotation) | Version |
|---|---|---|
| 1 | Shop: potion 15, blue crystal 10, object 100, bag 50, «Health Potion – Drink to regain your vitality!», owned counter «2», 1,010 gems. «The sale broke in 1.9c; this screenshot is from an earlier version». | earlier |
| 2 | Picture with the witch behind her counter + «sold out if the content of an item ran out» | earlier/world |
| 3 | Top: HUD with 3 item slots, «780» green gems and «5» blue gems. Bottom: real 1.9c pause menu (tabs Items/Character/Quests, 3 slots, strip with arrows, «9+», text box, sound/play/replay/menu buttons and «UI») | earlier HUD / 1.9c pause |
| 4 | Button detail: ▶▶, replay, list (menu) | 1.9c |
| 5 | «Spirit collection system + boss health bar… spirits? fireflies?» | note |
| 6 | Start screen: logo, torches, gems, PLAY button | 1.9c |
| 7 | Loading screen: wizard + logo + spinner | 1.9c |
| 8 | World map (compass, back button, node «1», skull). «Only appears when loading/starting a game; map: v1.5 onward» | ≥1.5 |
| 9 | Game selection: slot «Soy» (sprite + 3 green hearts), 2× «New Game», back and X buttons | 1.9c |

## A. Real 1.9c pause (screenshots 3 and 4) - CORRECTS Milestones 14/17/18/19

- [V] `PauseLayer::init` (0x415f0): black layer alpha 200; buttons `Play_Btn` (`onResume:` → `PauseMenu_Close.caf`), `Replay_Btn` (`showRestartConfirmation`), `Menu_Btn` (`showQuitConfirmation`: «Quit Game» / «Quit and return to the menu?», Cancel/Yes, tag 0x68 → `onQuit`: `PauseMenu_Quit.caf`, `PlayLayer::onEnd:0`), aligned horizontally with spacing 50; `Sound_Btn` (`onSound` → opens `OptionsLayer`, z=4) and a `CCMenuItemFont` «UI» (`hideUI:` toggles the visibility of the `ControlLayer`; it is a debug toggle and explains the «VI» in screenshot 3 [I]). `interface_bg.png` + 3 tabs (`interface_tab_{items,character,quests}_{selected,deselected}.png`) with `showTab:` / `activateTab:`; switching tabs plays `PauseMenu_Tab.caf`.
- [V] `showTab:`: tab 1 shows `itemSelectLayer_`; tabs 2 and 3 hide it. [V] `PauseLayerTabTwo::setupTab` and its 3 touch handlers measure 1 byte (empty) → Character has no content in the 1.9c binary [I]. `PauseLayerTabOne/Three` (circles/boxes, `showDescription:`) exist but `init` was not seen instantiating them [I]. Quests: only the tab image [I].
- [V] `PauseLayer::onRestart`: does NOT reload the scene; it does resume + `fadeInOutWithDuration:2` + `resetToStart`. My Replay replaces the scene [difference; whether `resetToStart` keeps the checkpoint: [?]].
- [V] `OptionsLayer` (opened by the sound button, not embedded in the pause): `Button_Exit.png`, two `Slider`s (`slidergroove.png` + thumb; `SliderTouchLogic`) at x=240 (y=160 the music one), `goldFont` labels scale 0.8 «BG Music Volume: %i%%» / «Effects Volume: %i%%», values 0–100 (`setBGMusicVolume:` / `setEffectsVolume:`). `GameManager.dat` stores `BGMusicVolume`, `effectsVolume`, `soundSettingsSaved` (global, not per game) [V]. `PauseLayer::onSwitch:` toggles `showParticles`/`hideParticles` (particles option) [V; button not visible in the screenshot].
- [V] `ItemSelectLayer` (Items tab): background `interface_text_box.png`, `TextArea` `chatFont` width 350 with «title\n description», `interface_item_bar.png` + arrows `interface_item_bar_arrow.png` at ±187 from the center, `CCScrollLayer` of pages of 5 objects (`ItemPage`), page indicator, 3 `SlotMenuItem`s (tags 1–3, x = center −140/0/+140), `hoverSprite` (scale ≈1.26). The list is `ItemManager::getAllUsableItems` (inventory sorted by ID case-insensitively, only `isUsable`). Counter: `FLItemButton::updateCount` only if usable and consumable; `count_num_%i.png` (1–9) or `count_num_9plus.png` if ≥10 [V] → explains the «9+» in screenshot 3. Interaction [V]: tap = `selectItem:` + description; tap again (`tapAgain_`) = `equipItem:` (first free slot); drag >10 px = the icon follows the finger; drop on a slot = `moveHoverItemToSlot:` (swaps if both have an object); drop outside = remove from the slot (`unloadItem`).
- [V] Real 1.9c data (`ShopItems.plist`): the three usables are `kItemHealthPotion` (`icon_potion_health`), `kItemElementalBomb` (`icon_bag_medium_green`) and `kItemTimeWarp` (`icon_bag_large_blue`), without `description`. That is why screenshot 3 shows green bag, potion and blue bag, and the description box empty [I: consistent]. The potion grayed out in the strip while it is already in a slot [O]; `FLItemButton::selectItem/unselectItem` suggests it but the dimming was not verified [?].
- [V] Live HUD (`ControlLayer`): `itemButton_` shows `getQuickSlot(0)` (the active one); holding (`startItemTimer` → delay → `showItemSelectMenu`) unfolds `quickSlot1..3` with `CCMoveTo` + `EaseExponentialInOut` + `FadeIn`; releasing over one (`releasedItemTouch:`) calls `ItemManager::activateQuickSlot:n` and restores `CCScheduler::setTimeScale` (⇒ the selection slows time while it is open [I]); a short tap activates the button's object. Constants (hold delay, fan positions, time scale) not extracted [?].
- My implementation (Milestone 19) differs: pause with a row of icons and two bars, no tabs or menu button. Its layout assumptions are invalidated; the persistence of volumes and the active-object mark are kept.

## B. Shop (screenshots 1 and 2) - CONFIRMS the hypothesis «the sale is broken in 1.9c»

- [V] 1.9c `ShopItems.plist`: all ranks with `price` 250 and debug titles («Timewarp Rank 1», «EBomb Rank 1», «Small Health Potion»), without `saleDesc`; screenshot 1 (prices 15/10/100/50, description «Drink to regain your vitality!») is from another version with different data [I]. The shop IDs of L1/L2 (`kItemUsable_HealthPotion`, `kItemManaShard`, `kItemBag01/02`, `kItemUsable_TimeWarp01`) still do not exist in the plist (Milestone 14) [V].
- [V] New gap: `ItemManager::playerManaShards` exists (saved as `playerManaShards` in `GameSave%03d.dat`) and `kItemManaShard` appears in L1's and L2's `itemContainer` → second blue coin = «mana shards», the one screenshot 3 shows («5» in blue under the gems). [?] check whether `ControlLayer::initWithColor:` creates a blue counter in 1.9c.
- [V] Sold out (`FLShopLayer::checkDeactivateItem:`): an object becomes «sold out» (`soldout_image.png`, 64×16 @1x in `UISheet`, rotated and placed over the object) if its `uniqueID` was already picked up or its finite stock reaches zero; it is deactivated and, if it was selected, deselected. `Shop.cpp` already implements the «unique picked up» case; position/rotation of the stamp remain project-chosen values [?].
- [V] Owned counter in screenshot 1: already drawn in the port's shop (Milestone 14).
- [H] Screenshot 2 (witch behind a counter with a skull-candle) corresponds to the village's `vl_shop_background.png` decoration (236×213); it is not the sold-out stamp.
- [V] Dead data: `ShopItems2.plist` (`kPow*` powerups, "Boomlings" icons, `kItemSkip`, `kItemRes` «Ankh», achievements `boomlings.ach.*`) belongs to another game by the same engine/author (Boomlings); it is not used in Forlorn (does not appear in the decompiled functions) → evidence of code inheritance (`GameStatsManager`, `MKStoreManager`, `Question*`, old `ShopLayer` with empty `onBuy` / `purchaseItem:`). Not ported.

## C. Fireflies / «spirits» (screenshot 5) - NOT implemented system noted by the project owner

- [V] Each level has `fireflyContainer`: L1 = 34, L2 = 113, L3 = 11, L4 = 21, L5 = 22, Cave = 0 (entries `{position, scale, isLight, p_uID}`). My `LevelData` ignores them.
- [V] `Firefly` (`BaseGameEntity`, sheet `FireflySheet`, `smallFairy.png`): asleep until the player enters a radius → `chasingPlayer`, flies toward the player accelerating (`speedBoost`, `lockToPlayer`), blinks with `flashSprite_`, `showFlash`; on arrival `pickup` → `PlayLayer::pickupFirefly` (plays `fireflyPickup.caf`, `GameManager.collectedFireflies += 1`, `controlLayer.updateFireflies:`), then `chaseFinished` (`skipReset=1`, deactivate). `GameManager` has `firefliesOnLevel`/`collectedFireflies`; `ControlLayer.maxFireflies`.
- [V] `ControlLayer::updateFireflies:` measures 1 byte (empty) → 1.9c counts but shows no counter and gives no reward [I].
- **Boss health bar** [V] (`ControlLayer::showBossHealthBar`: `bossHealthBar.png` cropped, anchor (0, 0.5), enters with `ScaleTo`+`FadeIn`, alternating tint; `updateBossHealthBar:` = `scaleX`). Already implemented (Milestone 8); check exact colors [?].
- **Heart pieces:** `HeartContainer`, `heartPiece_interface.png`, `ControlLayer::pickupHeartpiece:` (at the 4th piece `ItemManager::consumeHeartpieces` → `addHeart`), `SuperContainer` - in L2 there are `kItemHeartPiece` and `superContainer`. Pending (it was already on the list).

## D. Menu flow (screenshots 6–9) - MENUS NOT IMPLEMENTED (the app boots straight into Level001)

- [V] Flow: `MenuScene` (background `MenuSceneBackground`, `play_btn.png`, `forlorn_logo_menu.png`, particles `logoEffect.plist`; on boot `setCurrentSaveGame:0` + `resetSaveSpecificValues`; Play = `FL_StartButton.caf` + `CCTransitionFade` 0.5 → `SaveSelectScene`) → 3 slots (`presentSaves`: `saveName`, `MainCharacter_Frost.png`, hearts `heartPiece_interface`, «New Game» if empty, «Delete»; `save_btn`, `back_btn`, `delete_btn`; delete mode with `toggleDelete:`; alert «Delete Save» / «Are you sure you want to delete the saved game?» Cancel/Delete; `FL_Select.caf`) → free slot: `CreateSaveScene` («Enter a username», `UITextField`, `createNewSaveInSlot:WithName:`; the name «Admin» unlocks everything) → `LevelScene` (the map: `SWScrollView` over `FL_Map_World`, buttons `LevelBtn%i_001.png` (1, 2, 3 reused), `mapDefinitions.plist` with Start/point1/point2 per level 001–007, point paths, `loop_17.mp3`, back button, `onPlay:` loads the level by tag) → `LoadingScene` / `LoadingLayer` («Touch to continue» when finished; `Default.png`, spinner) → `PlayLayer`.
- [V] Per-slot save: `GameSave%03d.dat` (NSKeyedArchiver) with saveName, health, defaultLives, highestLevelCompleted, lastLevelCompleted, playerCoins, playerManaShards, playerStatues, firstItemPurchased, registeredEvents, savedLevelInfo and `kItemElementalBomb`/`kItemTimeWarp` (usable inventory); global `GameManager.dat` (`savesContainer`, volumes). My `Progress` (key `fl_progress_v1`) is functionally equivalent but without slots.
- [V] In `LevelScene::init` the maximum level is forced to 5 (`showLevels:6`): in 1.9c nodes 1–6 come out unlocked [I: test build]. `mapDefinitions` lists 7 levels but only 5 + cave exist (Phase 0).
- [O/I] Screenshot 8 («map v1.5 onward») confirms the map exists since 1.5 and is reached only after choosing/creating a game; consistent with the flow [V].

## E. Cross-correlation and status of earlier hypotheses

- **Milestone 14** «ItemSelectLayer = hold the slot» → corrected: they are two things (fan in the HUD `ControlLayer::showItemSelectMenu` and the pause's Items tab `ItemSelectLayer`).
- **Milestone 18** «TimeWarp/Bomb usables, icons» → confirmed by screenshot 3 (the real icons are bags).
- **Milestones 17/19** «pause without title, Replay with alert» → partially wrong: the real pause has Quit/Menu, Sound and UI, and Replay does `resetToStart` with a 2 s fade; it remains true that Replay asks for confirmation («Restart Level»).
- **Milestone 14** «L1/L2 sale with unresolved IDs» → now explained (the sale broke in 1.9c; plist with 250 placeholders).

## F. Open questions / new lines

1. Constants: hold delay and fan positions of `showItemSelectMenu`; exact positions of tabs, slots and arrows (disassemble `PauseLayer::init` / `ItemSelectLayer::setup*`).
2. Does `ControlLayer::initWithColor:` create a mana-shard counter? What does `kItemManaShard` do when picked up? Today in L1/L2 it is an unknown object.
3. `PlayLayer::resetToStart` and its relation to checkpoints; `PlayLayer::onEnd:` (exit to menu/map).
4. `Firefly::update:` (wake-up radius, speed), `isLight`, use of `p_uID` to remember collected fireflies.
5. `LoadingLayer` (text, spinner rotation), `MenuSceneBackground` (animation), waypoints of `mapDefinitions`.
6. Contents of the Character/Quests tabs (probably empty) and of the `onSwitch:` button (particles).

> **Milestone 22 (2026-11-19)** closes pending item F.1: the HUD fan is implemented (delay 0.2 s, time 0.3x, slots at -125/diagonal/-125, activate = choose active object); see the Milestone 22 entry in the test report section of this log.
>
> **Milestone 23 (2026-11-19):** menu flow implemented (title over LevelCave, 3 slots, name, map, loading, end of level); see the Milestone 23 entry in the test report section of this log. Also confirmed: the title background is the LevelCave level without a player (camera at 240,160) and levels 1-5 all come out unlocked on the map.

---

# Coverage of the Android version versus the IPA's logic

Date: 2026-11-15 · Base: `Forlorn_1.9c.ipa` (5 levels + cave) · Test device: POCO M5s (MIUI 13).

The counts come from the IPA's own level plists (`levels/*.plist`, `data/enemyDefinitions.plist`).

Legend: ✅ implemented and tested on the phone · 🟡 partial / approximate (see note) · ❌ pending · ⚠️ implemented but unverified.
"Owner confirmation" column: to be filled in (OK / Doesn't match / Missing) when compared with the original game.

## 1. Game core

| Area | What the IPA does | Status | Evidence / note | Owner confirmation |
|---|---|---|---|---|
| Level loading | 6 levels from plist, layers by batch index, 0 missing frames | ✅ | All 6 load; 60 FPS; 0 crashes in a 25 s smoke bot per level | |
| Player physics | Speed 3, acceleration 0.3, jump 6 (≤12 frames), gravity 0.6, max fall −7 | ✅ | Constants extracted from the binary; measured jump 107.7 px | |
| Solid collision | `solid` / `shaky` boxes (one-way if `passable`) | ✅ | Matches the artwork in the overlay screenshots | |
| Curved collision | Non-passable curve = terrain under its line; passable = one-way | ✅ (fixed today) | A step > 9 px no longer makes the player fall | |
| Curve edges (sides) | `setupEdges` / `checkCurveCollisionSide:` | ❌ | An almost vertical slope is crossed from the side | |
| Bounce mushrooms (`bouncy`) | `propellActor:(bounceX,bounceY)` when touched | ✅ | Launches ~330 px in Level001; plist values not compared with the original | |
| Moving platforms (`moving`) | Sequence of checkpoints with easing; once/repeat/back-and-forth; `spawnedByTrigger` | 🟡 | Implemented and loaded (44 across the 5 levels); the player rides on top; NOT tested by playing by hand; no damage from "moving" spear-type | |
| `BlockSpring` (2) | Block that yields/rises with ON/OFF state | 🟡 | Static collision at its initial position; no movement | |
| Switches (`switch`, 4) | Activated when hit and call their group | ✅ | Tested in Level005: calls `platswitch1` | |
| Blocks that appear by group | `spawnedByTrigger` = hidden/non-solid until called | ✅ | Log GROUP ... appear | |
| `movable` (4), `rolling` (12), `destructable` (16), `trapFalling` (3), `BlockWave` (2), `statue`, `BlockCombinationLock`, `superContainer`, `BlockObjectSpawner`, `sectionReference` blocks | Own behaviors | ❌ | No collision or logic | |
| `trap` (161), `damaging` (56) traps | Shooters, Area zones with children, contact damage | 🟡 | Milestone 9: implemented and tested (BB spit, Level001 bush). Contact damage = 1 (assumption). Milestone 10: `damaging` with a `moving` parent travel with it (Level001 spear verified) | |
| `trapLaser` (8), `trapFalling` (3) | Lasers; icicles that fall | ✅ | Milestone 10: lasers (growing length, cut by solids, immune stance) and icicles (shakes, falls, hurts) tested on the phone. No mirrors/receivers (they do not appear in the levels) | |
| Checkpoints (`checkpoint`, 16) | Set the respawn point | ❌ | No logic (death respawns at the start of the level) | |
| 200×200 sections | Activation of objects by section | ❌ | Approximated with ±400 px around the camera | |
| Camera | Follow 1/5 and 1/20, zoom, limits, lock, shake | ✅ | Milestone 5; mid/foreground parallax ❌ | |
| Health / death screen | Hearts in quarters, death, respawn | 🟡 | 3 hearts; respawns at the start, not at the checkpoint; immunity/knockback values assumed | |

## 2. Triggers (22 distinct types in the levels)

| Type (count) | Status | Note | Owner confirmation |
|---|---|---|---|
| `cameraTrigger` (87) | ✅ | zoom/offset/lock | |
| `TriggerEventCameraLimit` (21) | ✅ | | |
| `TriggerEventSafeSpot` (56) / `TriggerEventFallDeath` (43) | ✅ | fall: −2 quarters, fade, respawn | |
| `spawnTrigger` (55) / `TriggerOnOff` (20) | ✅ | groups: triggers, particles, enemies, blocks, platforms | |
| `TriggerEventWeather` (4) / `TriggerEventLightning` (3) | ✅ | weather and lightning | |
| `TriggerEventShake` (5) | ✅ | | |
| `TriggerExitLevel` (5) | 🟡 | shows "Level completed"; no advance to next level or saving | |
| `teleportTrigger` (3) | ⚠️ | by group implemented, untested; the action-button ones ❌ | |
| `TriggerEventSound` (4) | ❌ | there is no sound system | |
| `TriggerDialog` (2) | ❌ | | |
| `TriggerShop` (3) | ❌ | | |
| `TriggerTutorial` (1) / `TETutorialPopup` (6) | ❌ | | |
| `TriggerEventToggleShadow` (20) | ❌ | shadow/spotlight system | |
| `TriggerEventToggleBG` (2) | ❌ | | |
| `TriggerCameraMove` (8) / `TriggerEventStopCameraMove` (5) | ❌ | guided camera | |
| `TriggerAICommand` (2) | 🟡 | Milestone 12: commands Idle/Goto/RunAnimation/Dialog/SpawnGroup/Deactivate; Level004's BK sequence verified. No PlaySound | |
| `TriggerMovableDespawner` (2) | ❌ | | |

## 3. Enemies (by AI type; 177 NPCs in the levels)

| AI type | NPCs | Status | Note | Owner confirmation |
|---|---|---|---|---|
| Melee (55: Skeleton, ZombieBunny, SBT, FirelingMelee, FrostlingMelee, BOW…) | 55 | 🟡 | The AI exists for all Melee; only the skeleton has its piece-based animation visually verified; the rest use the same data but have not been reviewed one by one | |
| Bat (59: Bat, FireBat, FrostBat) | 59 | 🟡 | Flight/chase/contact simplified (`NPCFlying::updateSteering:` was not read) | |
| Caster (17: FireImp, FrostImp) | 17 | 🟡 | Milestone 9: fires `kProjFire_Dot` / `kProjFrost_Dot` at the player (tested with a Level001 FireImp); the player's stance makes them immune. Missing: `useArrow`, launch effect and the imps' death | |
| Hopper (13), Jumper (2) | 15 | 🟡 | Milestone 11: SBT chases and hurts on contact (tested in Level002); StoneFish jumps (checked by log, without seeing the sprite). No stomp or spawn effect | |
| Charger (4), Flamer (7), Bouncer (8), Bomber (6) | 25 | 🟡 | Milestone 11: all four implemented and tested on the phone (charge, flame, bounces, explosion). No smoke/fuse, no Charger knockback when stopping | |
| Cinematic (3: Witch) | 3 | ✅ | Milestone 12: appears with its `idle` animation (no reaction or damage, like the original); no commands in the levels | |
| BunnyBoss (1: BB, Level003) | 1 | 🟡 | Milestone 8, faithful to the binary and tested on the phone: health 180, tummy (melee) and head (projectiles, red/blue light), ice platforms, phase 2, minions, column strike with indicator, health bar and death (`BBlock`, `BBDeath`; level exit reachable). Missing: the spit's damage (`trap` blocks `BBA1/2/3`), the 5 SBT (Hopper), the entrance cutscene | |
| KnightChampion (2: BK, Level004/005) | 2 | 🟡 | Milestone 8: hammer strike, chain, phases of 10 damage, enraged → charge → tired (vulnerable to everything), death with `callTriggerID`. Tested in Level005 (real boss). In Level004 it is cinematic (AI commands not implemented): stays still and invulnerable. Assumptions: contact damage when charging, chain drawing | |
| Death with particle effect, damage to the player, player's hit | - | ✅ | Tested with skeleton and bat | |

The damage/immunity/knockback numbers that do NOT come from the binary are listed in the test report (Milestone 6).

## 4. Coins, objects, sound, projectiles, stances

| Element | In the IPA | Status | Note | Owner confirmation |
|---|---|---|---|---|
| Coins (`kItemCoin1/2/5`) | 626 objects droppable by NPCs | ✅ | Milestone 13: enemy and jar drops, pickup and gold counter; tested in Level005 and Level002. No gem sound | |
| Health (`kItemHealth`) and objects (`kItemFireStance`, `kItemMelee`) | 4+2 | ✅ | Milestone 13: heal 2; the unique ones unlock the Fire stance and melee, with notice and saved progress (Level001 Heart of Fire tested). Missing heart pieces and chest | |
| Sound | 62 sfx + 5 songs in assets; music per level | 🟡 | Milestone 15: music and effects with `AudioEngine` (section 13); no human ear, only the player and the gains verified | |
| Player projectiles | `Projectile`, `projectileAnimation.plist`, `Player::fireProjectile:` | ✅ | Frostbolt/Fireball (milestone 8): 10 per frame, 0.6 s, 0.4 s between shots; absorbed or bounced depending on immunity. Launch delay (0.12 s) assumed | |
| Enemy projectiles (casters, spits, `trap`) | `Projectile`, `ProjectileSystem::spawnHostile` | ✅ | Milestone 9: damage by type (the stance ignores its element). No arrows (`Arrow`) or projectile bounce | |
| Fire/Ice stances | `switchStance`, `Fire_*` / `Frost_*` animations | 🟡 | Milestone 8: changes atlas and element (damage types 0–3). The button (circle at the top right) and the 0.5 s recharge are assumptions; no switch animation or auras | |
| Dodge/roll, double jump, push/pull | `dodge:`, `Fire/Frost_Roll`, Push/Pull | ❌ | | |
| Menus, shop, saving, settings | `ShopItems*.plist`, `GameManager` | 🟡 | Milestone 14: witch's shop and minimal pause (section 12); missing menus, manual saving and settings | |
| "Graphics" screen (Low/Medium/High), IAP unlocked | Your requirement | ❌ | Pending | |
| Touch controls | D-pad, jump, attack | ✅ | Tested by the project owner (2026-11-15) | |

## 4b. NPCs with implemented AI per level (Melee + Bat; not visually verified except skeleton and bat)

| Level | With AI / total | Notes |
|---|---|---|
| Level001 | 25 / 25 | all with AI |
| Level002 | 87 / 87 | the BOW have AIType Melee (no arrows) |
| Level003 | 13 / 13 (incl. boss BB and 5 SBT) | all with AI |
| Level004 | 24 / 24 (incl. cinematic BK) | all with AI |
| Level005 | 28 / 28 (incl. boss BK) | all with AI |

## 4c. Review of this table (2026-11-15)

- **Corrected:** total NPCs 177 (it said 164); SBT is Hopper, not Melee; the Knight/FrostKnight/FireKnight are Melee (the AI already exists) and only BK is KnightChampion (boss).
- **Verified against the plists:** 626 droppable objects (337+186+103) + 4 health; 44 `moving` blocks; 16 checkpoints; 62 sfx + 5 songs; 22 distinct trigger types.
- **Clarified:** the 'exit reachable' result of Level001 and Level004 uses the extreme positions of the moving platforms and the initial position of the `BlockSpring`s (optimistic approximation, not a played run).

## 5. Level reachability (automatic exploration bot)

The explorer (`debug.fl.explore 1`) searches breadth-first with the real physics and collision (walking, jumping with 3 heights and 3 directions, bouncing) and models the moving platforms by their extreme positions.

| Level | Result | How far it gets | What stops it |
|---|---|---|---|
| Level001 | ✅ exit reachable | x=13825 of 13917 (exit at 13446) | - |
| Level004 | ✅ exit reachable | x=8829 (level of 8727; the explorer leaves 600 px of margin; exit at 8323) | - (BK boss and AI commands not modeled) |
| Level003 | ✅ with the boss defeated (`debug.fl.explore 2`, x=4429); ❌ without defeating him (x=2364) | 4276 | The arena's invisible `BBlock` walls are deactivated when the BB dies (milestone 8, tested on the phone) |
| Level002 | ❌ | x=2823 of 21751 | Platform `movPlat01` / zone of lasers and `trapFalling`: depend on traps and groups not implemented |
| Level005 | ❌ | x=2259 of 7428 | Burning barricade and knight ambush (`ambush2`): depend on `KnightChampion`-type enemies |
| LevelCave | - | 625 | Level of 512×399, no exit |

This is NOT a collision failure: they are logic gates (bosses/ambushes/traps) that do not exist yet.

## 6. Milestone 8 (2026-11-15): what changed in this table

- BB boss polished and BK boss implemented (see the Milestone 8 entry in the test report section of this log).
- Fire/Ice stance and player projectiles implemented: the BB's head is only damaged by the projectile of the element opposite to its light; the BK is only vulnerable to projectiles when it is tired.
- **Most important pending item for the bosses:** `trap` blocks (damage from the BB's spit and Level002's traps), SBT (Hopper), AI commands (`TriggerAICommand`) for Level004's cinematic BK.

## 7. Milestone 9 (2026-11-15): `trap` blocks, contact damage and Casters

- The BunnyBoss's spit now does damage (74 child triggers of `BBA1/2/3`).
- **Most important pending item after this:** `trapLaser` / `trapFalling` (Level002), Hopper (SBT), `Charger/Flamer/Bouncer/Bomber`, `Arrow`, coins/objects, sound, checkpoints, `TriggerAICommand`.

## 8. Milestone 10 (2026-11-15): lasers, icicles and moving spikes

- `trapLaser` and `trapFalling` implemented and tested in Level002; the 7 `damaging` with a `moving` parent are no longer left switched off.
- **Most important pending item after this:** Hopper (SBT), `Charger/Flamer/Bouncer/Bomber`, `Arrow`, coins/objects, sound, checkpoints, `TriggerAICommand`, Level005 ambush.

## 9. Milestone 11 (2026-11-15): Hopper, Charger, Bomber, Flamer, Bouncer and Jumper

- All the NPCs in levels 4 and 5 already have AI; in 1-3 only the witch is missing. Details and assumptions in the Milestone 11 entry of the test report section of this log.
- **Most important pending item after this:** arrows (`Arrow`), Cinematic (witch) and AI commands (`TriggerAICommand`), coins/objects, sound, checkpoints, Level005 ambush.

## 10. Milestone 12 (2026-11-15): AI commands, cinematic BK and witch

- All the NPCs of the 5 levels have AI. Level004's BK executes its scene (dialogue, walks and disappears).
- **Most important pending item after this:** `TriggerDialog` / floating texts / object notices, coins and objects, sound, checkpoints, Level005 ambush, `Arrow`.

## 11. Milestone 13 (2026-11-15): coins, objects, drops and destructibles

- Implemented and tested on the phone: coins/gems and gold, health, unique objects with their unlock (Fire, melee), enemy drops, destructible jars and progress saved between levels. Missing: heart pieces, `superContainer`, `BlockObjectSpawner`, shop/inventory/usable objects and sound.
- **Most important pending item after this:** sound (music and effects), checkpoints, Level005 ambush, `TriggerDialog` / floating texts / tutorial, `rolling` / `movable` / `shaky`, shop and IAP, graphics screen, menus and saving.

## 12. Milestone 14 (2026-11-15): faithful HUD, free-touch stance, pause and shop

| Element | Status | Note |
|---|---|---|
| HUD (portrait/pause, hearts, `goldFont` gold, item slot) | 🟡 | Constants from the binary for portrait, hearts and gold label; the height of the first row, the gem position and the item slot's come from the screenshot. The slot is only drawn. |
| Stance by tap in free area | ✅ | The original's touch order; without Fire it does not switch. Invented circular button removed. |
| Pause (`PauseLayer`) | 🟡 | Only Continue/Restart; missing tabs, inventory, sound and menu. |
| `ActionTrigger` / `ActionButton` (shop) | ✅ | Appears when touching the `TriggerShop` box, hides on leaving. Teleport, dialogue and tutorial are still pending. |
| `FLShopLayer` | 🟡 | Grid, description, purchase, notices and sold-out verified on the phone; look of notices, exit button and price are project-chosen; no sound. |
| Purchased objects | ❌ | They are saved in the inventory, but using them does nothing (potions, `kItemTimeWarp`, wings, boots, bags). |
| Legacy objects of Level001/002 | 🟡 | Reproduced like the original (blank, price 0). Decision pending on whether to map them to the current ones. |

## 13. Milestones 15 and 16 (2026-11-15): sound, checkpoints and ambush

| Element | Status | Note |
|---|---|---|
| Level music | 🟡 | Plays in the five levels with music (player and file verified, not by ear). Default volume and fades assumed. |
| Player and world effects | 🟡 | Footsteps by material, landing, sword, casting, stance, gem, jars, impacts, pause and purchase. Missing `PlayerDamage` (not in the IPA), gold counter, bosses and menus. |
| `TriggerEventSound` | 🟡 | Loop and pause/resume of the music; fields inferred. |
| Checkpoints (`BlockCheckpoint`) | 🟡 | Respawn, stance, group, saving and resume verified on the phone. Stones/bolt animation approximate. Missing: reset of enemies and objects on death. |
| Level005 ambushes (`ambush1`, `ambush2`) | ✅ | They already worked (`spawnTrigger` + NPC `spawnedByTrigger`); checked on the phone. The Level005 row of section 5 (blocked by «KnightChampion») is out of date. |
| Hit next to switches and jars | ✅ | `willHitEnemy` also counts the special registry; fixed. |

## 14. Milestone 17 (2026-11-15): English texts, restart on death and object dialogue

| Element | Status | Note |
|---|---|---|
| Interface texts in English (project rule) | ✅ | Pause, restart notice (Restart Level), Level Complete, errors. Logs remain in Spanish. |
| World reset on death (`resetLevel:`) | 🟡 | Enemies, groups, movers, switches, traps, objects, triggers and projectiles. Tested in Level001, 004 and 005; death against the BB boss untested. |
| `DialogLayer` (object text) | 🟡 | Structure and behavior verified; bar position and font approximate. Missing `TETutorialPopup` / `tut1` and `showItemTut`. |
| `TriggerDialog` | 🟡 | Only the event-activated one (objects). The action-button one is pending. |

## 15. Milestone 18 (2026-11-15): tutorials and usable objects

| Element | Status | Note |
|---|---|---|
| `TETutorialPopup` / `TutorialPopup` | ✅ | Level001 chain tested on the phone; Level002 not traversed. |
| `showItemTut` | 🟡 | Shown the first time the shop is closed (assumption about the flag). |
| Quick slot and use of objects | 🟡 | Potion, TimeWarp and elemental bomb. Missing the selection menu when holding. |
| `TriggerTutorial` (text guide) | ❌ | One case in Level002. |

## 16. Milestone 20 (2026-11-19): what the reference screenshots revealed

Detail and evidence are in the Milestone 20 analysis above (sections A to F). New gaps versus the IPA (none implemented yet):

| System | Status in the port | Gap |
|---|---|---|
| Real pause (Items/Character/Quests tabs, 3 slots, paged strip, arrows, descriptions, drag and drop, Quit/Menu, Sound→OptionsLayer, UI) | implemented in Milestone 21 (`PauseMenu.cpp`); finger dragging and finger sliders untested | verify by finger; `resetToStart`; main menu for Quit |
| HUD object fan (hold → 3 slots, slowed time) | implemented in Milestone 22 | verify with a real finger (tested with synthetic touches) |
| Fireflies (34/113/11/21/22 per level, chase the player, `fireflyPickup.caf`) | ignored | implement (no HUD in 1.9c) |
| Second coin «mana shards» (`playerManaShards`, `kItemManaShard` in L1/L2) | unknown object | investigate and decide |
| Menus: Start → Slots → Create game → Map → Loading | implemented in Milestone 23 (real keyboard and real touches untested) | test the name without keyboard; exact `EndLevelLayer` |
| `GameSave%03d.dat` per slot + global `GameManager.dat` | slots with `s<N>_` keys in `UserDefault` (functional equivalent, different format) | - |
| «Sold out» stamp | implemented (own position) | verify position |
| `ShopItems2.plist` (Boomlings) | - | do not port (dead data) |

---

# Collision and trajectory review: port vs IPA (2026-11-20)

Review exercise requested by the project owner (no code was changed). Labels: [V] verified in the binary/data, [I] inferred, [?] unchecked.

## 1. How the original collides (decompiled + assembly)

- **Sectioned engine [V]:** `PlayLayer::willCollide:Full:IgnorePassable:IgnoreCurved:` searches the 3×3 sections around the box, moves a `collisionDummy` to that box and, block by block, calls `collisionReact` (boxes) or, if `type == 1` (curved), `CurvedBlock::checkCurveCollision::`. It is the same path for the player, NPCs, wheels and projectiles.
- **CurvedBlock [V]** (`setupEdges`, `checkCurveCollision::`):
  - each point carries `angle` = slope |Δy/Δx| of the segment that starts at it;
  - segments with `angle > 3` (steep) do NOT give ground (the function exits without placing the actor) and `setupEdges` creates for each one a rectangular wall 5 wide (x = high end, y = low end, height = Δy) plus a `bottomRect_` (lower plate 2 high);
  - if the block is not `passable` and has no `ignoreEdges`, those walls and the plate are tried first (box collision with `collisionReact`); otherwise, the ground height is linear at the actor's center x and `collideWithGround::::` is called; `passable` curves only apply if the actor was coming from above (+10 tolerance).
- **Level 2 data [V]:** 162 curved blocks, 268 steep segments, 45 `passable`, 8 with `ignoreEdges`, 7 with points not sorted by x. Examples in the wheels area: planks 1227/1262/1229 with left edges 102–103 high and right edges 67–68; block 719 (61–64).

## 2. What the port does (`Collision.cpp`)

- A single box resolver (`moveX` + `moveY`) for all actors; curves are a height function (points sorted by x) used only in `moveY`.
- These do not exist: walls of steep segments, lower plate, jump of steep segments, `ignoreEdges`, nor the original point order. `moveX` ignores curves.
- Assumptions marked in the code: `kMaxUp = 70` (cap on climbing onto terrain), step thresholds (+10, half the height on the wheels), ±10 snap to slopes.

## 3. Probable consequences [I] (unmeasured)

1. **Undue climbing onto planks:** the steep right edges measure 61–68 < 70, so an actor pushing against them from below can be lifted by the snap (in the original the 5-wide wall blocks it); those of 102–103 do not climb but are crossed (`moveX` ignores curves).
2. **Wheels that cross or embed in steep faces** (the wheel's box, ~62 wide, is compared with the ground only by its center; the original also compares it with the 5-wide walls).
3. **Falling off the end of a plank:** in the original there is no ground from x = 13203 (steep segment) and the wall pushes the wheel outward; in the port the center remains within the curve's range until 13184 and the box overlaps the plank while falling.
4. The curves with unordered points (7) are flattened when sorted by x.

## 4. Why precision was not reached (self-review)

- It was fixed by symptom (screenshot → patch) instead of porting the entire subsystem; each fix (player step, movable box, wheels) added a local rule on top of a different model.
- `CurvedBlock::checkCurveCollision::` (2 KB of VFP code with poorly decompiled arguments) was replaced with a "reasonable" height function; the costly parts (walls, plate, `ignoreEdges`) were left out without being recorded as pending.
- The regression tests check the expected result (e.g. "the box ends up on the ground"), not a measured reference from the original.
- Available reference: AirPlay videos (940×632, compressed, moving camera): they serve for qualitative behavior (the wheel goes down the slope, falls over the edge) but do not resolve differences of ~20–30 pt. The IPA cannot be run here.

## 5. How to close it if wanted (not done)

1. Port `setupEdges` + `checkCurveCollision::` as is (5-wide walls, lower plate, steep segments without ground, `ignoreEdges`, point order) and remove `kMaxUp`.
2. Oracle by differences: reimplement the decompiled algorithm in an independent test and compare with the port over thousands of positions of level 2.
3. Measure the video with a fixed reference (still player, static camera) or ask for a section recorded that way.
4. Only afterwards re-run the six regression tests and review player/NPC/wheels in the five levels (it would change the behavior of all actors).

---

# Forlorn → Android - Test report

## Lifecycle (2026-11-15) - spike on POCO M5s (Android 12, MIUI 13, Mali-G76)

Reproducible tools in `android/tests/`: `lifecycle_test.py` (9 automatic tests), `watch.py` (passive observer for tests with a person), `analyze_watch.py` and `classify_shots.py`. They do not use `adb shell input` (MIUI blocks it). The debug app offers `adb shell am broadcast -a org.fl.spike.RECREATE_GL`, which detaches and reattaches the `GLSurfaceView` (its GL thread dies and is born with a new EGL context: the same path the engine follows if the driver loses the context). It only exists in debuggable builds.

**Automatic: 9/9**

| Test | Measured result |
|---|---|
| T1 cold start | OK, `RESULT TODO OK`, ~60 FPS |
| T2 real background → foreground | OK. `onPause` + `onStop`; rendering stops (≤1 heartbeat in background); on return `onRestart/onStart/onResume`; identical screenshot (diff 0.00) |
| T4 GL context recreation ×1 | OK. `RENDERER_RECREATED`, `glGetError=0`, render alive, identical screenshot |
| T5 GL recreation ×40 | OK. 40/40, 0 GL errors, GL +0.2 MB, PSS stabilized (≈206–208 MB after the first jump of ≈8 MB) |
| T6 `onTrimMemory` | OK. Levels 5/10/15 received, no crash (background levels 60/80 are not sent to a foreground process) |
| T7 real background/foreground ×30 | OK. `onStop/onRestart/onResume` = 30/30/30; PSS without growth (the system trims ≈33 MB on the 1st trip to background and it stays flat) |
| T8 recreate GL with the app in background | OK |
| T9 the system kills the process in background → relaunch | OK, clean start with `RESULT TODO OK` |
| T10 RGBA4444 preserved after recreating GL | OK. GL 61.7→66.6 MB (in 8888 it would be ≈100 MB) |

**Continuous log audit:** exactly 43 `RENDERER_RECREATED` (all triggered by the test hook: the system did not lose the context on its own in 30 real cycles), 37 `onTrimMemory(20)` (one per trip to background), 0 `FATAL` / `ANR` / `AndroidRuntime`.

**Manual** (8 min passive observer, the tester acted at their own pace): screen off/on and 90°↔270° rotation. 17 resumptions and dozens of rotation changes were recorded. During the observation: 393 heartbeats, frames 13,975→37,221 strictly increasing, 0 cold starts, 0 GL/FATAL/ANR errors, 0 spontaneous context losses, RSS 269.1→252.3 MB (no growth). Of 37 screenshots: 14 pixel-identical to the base; 7 identical after shifting them 93 px; 11 in portrait (lock screen/other app); 3 black (screen off at that instant); 2 in the middle of the system's rotation animation (content intact). The engine does not receive `onConfigurationChanged` when rotating between the two landscapes (the logical orientation does not change).

**Method corrections** (so it is known what was discarded): (1) the first pass gave 7/10 because MIUI blocks `adb shell input` and the script did not read stderr: T2/T3 and a "PASS" of T7 were invalid (the 30 pauses counted were temporary pauses that Android generates when delivering `onNewIntent` to a visible activity, without `onStop`); (2) MIUI's circular logcat buffer overflowed and made only 4 of 30 cycles visible: switched to continuous capture to a file; (3) timed 90 s windows for the tester were unworkable: replaced by the passive observer.

**Findings that affect the real game:**

- The engine does not call `GLSurfaceView.onPause()` (it is commented out) and does not set `setPreserveEGLContextOnPause`: the context is not lost on pausing. Automatic reload works for textures with a file (`VolatileTextureMgr`), but `RenderTexture` is not restored on its own: the game's lights/shadows that use render-to-texture will have to be redrawn on `EVENT_RENDERER_RECREATED`.
- The system sends `onTrimMemory(20)` on every trip to the background: the game should free caches (`removeUnusedTextures`, sheets of the previous world) in that callback.
- On rotating to the inverted landscape the content appears shifted 93 px (pixel-identical after translating it). Unverified hypothesis: the display cutout; the engine ships `LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES` in its template, which will need a decision.
- `enter foreground` is only emitted with the window focused and the device unlocked: rendering does not resume under the lock screen (correct behavior).

**Not tested in lifecycle:** incoming call and audio focus (the app has no audio yet; the pause path is the same as for background, but it is not measured), background `onTrimMemory` levels, another phone/Android/GPU, `armeabi-v7a`, 60-min soak, monkey, AddressSanitizer/UBSan. A single device. (State on 2026-11-15; `armeabi-v7a` was later tested on a Moto G4 Play, see Milestone 45.)

## Toolchain spike (2026-11-15) - builds and passes the 6 criteria on a POCO M5s

Test device (only one at that date): POCO M5s 2207117BPG /rosemary, Android 12 (API 31), MIUI 13.0.11, MediaTek Helio G95, Mali-G76 GPU with OpenGL ES 3.2, 7.8 GB RAM, 1080×2400, arm64-v8a. The APK was installed manually (MIUI blocked `adb install` over USB: `INSTALL_FAILED_USER_RESTRICTED`). Screenshots in `personal/spike_screens/` (not included in this repository).

Toolchain (all inside the project): Android SDK (platform-tools 37.0.1, android-35, build-tools 35.0.1, cmake 3.22.1+Ninja 1.10.2), Gradle 8.14.3, AGP 8.13.2, JDK 17.0.12, NDK r30 (clang 21), cocos2d-x 4.0. Build: `android\build_debug.ps1` (the `android/` folder is no longer available).

| # | Spike criterion | Status |
|---|---|---|
| 1 | The APK builds (arm64-v8a, debug) | DONE. `BUILD SUCCESSFUL`, `app-debug.apk` 69.3 MB. Signature verified (v1+v2, debug key). Content checked: `libForlornSpike.so`, uncompressed `forlorn_tex.pak`, only 4 loose files on purpose |
| 2 | It installs and starts on the phone without crashing | DONE. Started 4 times (manual + 3 launches via adb), `RESULT TODO OK fallos=0`, no entries in `AndroidRuntime:E` / `DEBUG:F`. 60 FPS on the engine's counter. It is not a soak: each run lasted seconds |
| 3 | Loads `UISheet-hd` and draws frames | DONE. 118 frames in the plist, 36 drawn; the BMFont `cloisterFont-hd` (plist+png) from the pak and (fnt+png) also comes from the pak. Verified in screenshot |
| 4 | NPOT texture | DONE. 2047×2046 and 2044×2048 load without error in RGBA8888 and in RGBA4444 |
| 5 | C++ pak reader == loose files | DONE for 4 files (png, plist, NPOT png, fnt): identical size and CRC32. A nonexistent file returns null Data without crashing. 100% of the 286 files was not compared |
| 6 | Memory RGBA8888 vs RGBA4444 | DONE (4 HD sheets of 2048² + `UISheet-hd`), see table |

| Measure (`dumpsys meminfo`) | RGBA8888 | RGBA4444 | Difference |
|---|---|---|---|
| GL mtrack (textures in GL) | 99.8 MB | 60.3 MB | −40.4 MB (−39.5%) |
| TOTAL PSS | 185.7 MB | 149.1 MB | −37.5 MB (−19.7%) |
| RSS after loading textures | 302.1 MB | 252.0 MB | −50.1 MB |
| Theoretical per 2048² sheet | 16.0 MB | 8.0 MB | −50% |

**Observations:** the 4444 capture is visually identical to the 8888 one (the original art was already 16-bit; it matches the Phase 1 round-trip test). Only one run per format: the RSS is noisy. Peak during loading: the first 16 MB sheet raised RSS +77.5 MB (8888) and +46.5 MB (4444), i.e. transient loading costs several times the final size (decoded PNG + copy/conversion + GL upload); the following ones raised it less. Sheets must be loaded one at a time and not in parallel on modest devices.

**What it cost to get it to compile** (the patch is described in the section «Local patches to the cocos2d-x 4.0 engine»):

- The engine's Android template is from AGP 3.1/Gradle 5.1.1: not used; own Gradle module `android/libcocos2dx` (+AIDL).
- The NDK path with a space (`C:\Android NDK`) caused no problems.
- 54 units failed because of a RapidJSON bug (assignment to `const` members) under clang 21: patch FL-PATCH-01.
- `download-deps.py` is Python 2: the third-party libraries were extracted by hand.
- The current `sdkmanager.bat` is a wrapper of Google's Android CLI: it downloaded ≈320 MB on its own into `~/.android/{bin,cli}` (includes `analytics` and `tos_displayed` folders), outside the project and not foreseen in the plan.

**Limits:** a single phone (Mali-G76/Android 12): NOT tested on other GPUs (Adreno, PowerVR), other Android versions, `armeabi-v7a` or x86_64; only arm64-v8a and `targetSdk 34`; no lifecycle tests (pause/resume, rotation, GL context loss, call, screen lock), no soak or monkey, no ASan/UBSan; unoptimized debug build; the transient loading peak was measured once. (State on 2026-11-15; `armeabi-v7a` was later tested on a Moto G4 Play, see Milestone 45.)

---

# Phase 1 - Asset pipeline (2026-11-14)

Single command (from `base-ipa-ios/`):

```
work\venv\Scripts\python.exe assets_pipeline\build_assets.py --clean
```

Input `original/Forlorn_1.9c.ipa` (read-only, hash verified intact). Output in `personal/` (not distributable; not included in this repository).

Time: ≈165 s on this machine (i5-7200U). No `.pvr.ccz` file in the output (verified: 0).

## What was tested and the real result

| # | Test | Result |
|---|---|---|
| 1 | 104 `.pvr.ccz` → PNG | 104/104 without error. Origin: 97 RGBA4444, 2 RGBA8888, 5 PVRTC 4bpp |
| 2 | 79 PNGs from the IPA | All were CgBI (Apple's proprietary format: raw deflate, BGRA, premultiplied; 2 Adam7 interlaced). 79/79 converted to standard PNG |
| 3 | Alpha classification | 104/104 textures premultiplied (measured; the 79 CgBI PNGs too). They are saved as PNG with straight alpha |
| 4 | Alpha round trip (exhaustive, 135 combinations of 4 bits) | Max error 1/255 with the formula `(c·(a+1))>>8` and 0 with rounding; 0 cases that do not return to the original nibble, even when dropping to 4444 (Low quality) |
| 5 | PVRTC decoder (5 textures) | Reviewed by eye: the 4 backgrounds 512² come out clean; `lightSheet` coherent. See limits below |
| 6 | 262 plists → XML | 262 converted (98 sheets, 117 particles, 6 levels, 41 data). Only simple types (no `<data>`/dates), valid for cocos2d-x's XML parser. `textureFileName` rewritten to `.png` |
| 7 | Reference validator | 0 ERROR, 1 WARN, 39 INFO. 7,700 level texture references (blocks/backgrounds: `spriteSheet` + `texture`) checked against the exact frame of their sheet: 0 failures |
| 8 | Audio | 63 `.caf` containers (incl. 8 disguised AIFF/AIFC) → OGG Vorbis q7: 63/63 OK, sample rate and channels preserved, declared duration (granulepos) identical to the source in all 63. 4 MP3s copied without recompression |
| 9 | Android package `forlorn_tex.pak` | 286 files, 61.4 MB; read-back + CRC of all: OK |
| 10 | Reproducibility | Two independent runs → 525/525 files with identical SHA-256 (PNG, OGG and pak included) |
| 11 | Correction after verifying | Reviewing `lightSheet` showed that the alpha classifier marked it wrongly (PVRTC noise) and also `FireflySheet` (16×16). Fixed; the rebuild changed only those 2 PNGs and the pak |

## Findings that affect what comes next

- The HD atlas is not the SD one doubled: in 31 of the 46 sheets with HD, size and layout differ (e.g. `ImpNPCSheet` sd 256×1024, hd 1024×1024). That is why each uhd sheet needs its own `.plist` (see `personal/uhd_inbox/LEEME.txt`, a README; not included in this repository).
- 6 sheets are sd-only: `FlameVillageMG`, `ForestSheet_MG`, `FrostLevel_MGSheet`, `VillageMG`, `lightSheet`, `particleImgSheet`.
- Data semantics already resolved: the `usedTextures` of the `*_AnimDesc` and the particle textures (`sun.png`…) are frame names; the `<Enemy>_walk_001.png` of `enemyDefinitions` are keys of the `animationContainer` of their AnimDesc; in levels, `spriteSheet=light` is `lightSheet` and `spriteSheet=particle` points to particle plists.
- Only real gap inherited from the original: `enemyDefinitions` cites `ZombieBunnyEffect.plist`, which the IPA does not contain (probably a dead reference).
- 2 empty frames (0×0) outside the texture in `ImpNPCSheet` (`FireImp_death_010`, `FrostImp_death_010`): harmless.
- The `usedTextures` that in Phase 0 looked "missing" were a false positive of the analysis script: resolved.
- `UISheet` already includes red buttons with ◄ ► arrows and dark/gold frames: they serve as an aesthetic reference for the Graphics screen.

## What was NOT tested / limits

- Nothing has been run on Android or in cocos2d-x. It is not yet known whether cocos2d-x loads NPOT textures well (e.g. 2047×2048) nor how much memory they really use: the budget is still an estimate.
- **PVRTC:** decoder written from memory of the format, with no reference decoder to compare numerically. Assumptions: clamped borders, interpolation weights 1/8–7/8, modulation {0,3,5,8}/8 and punch-through. Only visual validation (5 images).
- **Original blend mode:** confirmed that the data are premultiplied, but not whether the original engine blended them as premultiplied. It will be verified with the disassembly.
- The cocos2d-x premultiply formula used in test (4) is from memory, not verified against its code.
- **Loops:** there is only one CAF loop (`loop_08`); its splice was measured (jump 0.00 in source and OGG; the original starts with ≈22 ms of silence, inherent). The splice gap of the 4 MP3s and how Android's player will loop them were not measured.
- **Alpha classifier:** a straight texture formed only by dark colors would not be distinguishable from a premultiplied one (limit documented in `imgio.py`).
- The `.pak` is obfuscation, not security. Only the Python reference reader exists; the engine's C++ reader is missing.
- The `uhd_inbox` folder does not have a validator yet (Phase 5).
- Nothing tested on other Android versions, GPUs, rotation, GL context loss, etc. (later phases).

## Status against the Phase 1 exit criterion

**Met:** a single reproducible script, 0 validation errors, measured alpha round trip, sample PNGs reviewed by eye, and a validator gap report. With the reservations above (PVRTC and alpha blending only partially verified).

---

# Milestone 2 - Player, collision and controls (first verification on the POCO M5s)

Date: 2026-11-15. APK `personal/apk/ForlornSpike-debug.apk`, level `Level001`, bot test (`debug.fl.script = W60,R90,J12+R40,W120`), screenshots in `personal/level_shots/player_verif_{b,c}.png`.

**Verified on the phone** (values measured from the `FLGAME` log):

- The level loads with the player at the start point (902, 1722.7) and falls ≈6 px to the ground (y=1716.9), and comes to rest (`suelo=1` - "ground=1", `v=0`).
- **Walking:** ≈29.7-30 px every 10 frames, i.e. ≈3 px/frame (maximum speed 3.0 with acceleration 0.3).
- **Climbing a curved surface:** the player rises from y=1716.9 to 1671 while advancing, without crossing the terrain or stopping.
- **Jump:** initial velocity 6.0, maximum measured rise 107.7 px (matches the implemented model: 72 px of sustained rise + ≈33 px of braking).
- **Fall:** terminal velocity −7.0 reached; correct landing on lower ground (y=1605.8) with `suelo=1`.
- **Wall:** when hitting a vertical obstacle, `vx` goes to 0 and it does not cross it.
- **Camera:** follows the player with an offset (+30, +25) (HUD: cam 1311,1631 with player at 1281,1606).
- No crash (empty crash buffer), process alive, 60 FPS on the cocos2d-x counter.
- The buttons (D-pad, attack, jump) are drawn with the `UISheet` frames.

**NOT verified / limits:**

- It was not compared against the original game running: the numbers come from the binary analysis and the reading of the code, not from a measurement of the original. The 107.7 px jump is consistent with the formula, not with an external reference.
- The touch controls were not tested: MIUI blocks `adb shell input`; only tested with the bot. Pending manual test.
- The button layout is an assumption (D-pad bottom-left, attack and jump bottom-right).
- Camera parameters (offset, smoothing 0.12) are assumptions; `PlayLayer::updateCamera:` has not been read yet.
- Not implemented: double jump, dodge, melee, stances, projectiles, moving/bounce/shaky blocks with exact semantics, ice/friction tested.
- Only one section of Level001 was traversed; other levels and the cave were not tested.
- The first run failed idle because the phone was locked (the app stays in the background): it is not a game failure.

# Milestone 3 - Particles, weather and lightning (verification on the POCO M5s)

Date: 2026-11-15. Code: `game/src/Particles.{h,cpp}`; screenshots in `personal/level_shots/fx_*.png`.

**Verified on the phone** (`FLGAME` log + screenshots):

- The 107 plists in `particles/` load with `ParticleSystemQuad`; the texture (frame name from `particleImgSheet`) is assigned from the sheet. 0 missing plists and 0 texture warnings in the 6 levels.
- `particle` blocks: Level001 9, Level002 85, Level003 37, LevelCave 6, Level004/005 0. They only emit near the camera (e.g. Level002 1/85 active at the start, Level003 4/37).
- Weather activated with the property `debug.fl.weather`: snow (Level003), snow with wind (Level003), rain with splashes against the ground (Level001), ember rain (Level005). Snow and embers are clearly visible in the screenshots.
- Storm (`debug.fl.storm 1`): in 40 s there were 10 lightning bolts (interval 3-7 s). In two screenshots the jagged bolt stroke behind the world and the full-screen white flash are visible.
- Weather triggers not dependent on events: Level003 (snow) and Level005 (embers) activate on their own when the level starts.
- 60 FPS, no crash (empty crash buffer) in Level001-005 and LevelCave for ≥12 s each.

**NOT verified / limits:**

- The rain looks almost invisible: the drops exist (visible in the frame difference and the splashes on the ground) but with initial alpha 0.23 and texture alpha max 136/255 in additive blending they end up very faint. It is not known whether the original looks the same (possible premultiplication difference) and it was not compared.
- Level001: the rain does not start by itself. Its weather triggers have `calledByEvent=1` and are only fired by a group (`TriggerOnOff`); the group and section system does not exist yet. To see it, `debug.fl.weather rain` must be used.
- Activation by triggers is provisional: in the original a Trigger executes when its 200×200 section is activated (`Trigger::activateObject:0`); here it fires when its position enters the view enlarged by 200 px (assumption). The `triggerDelay` and the cooldown are not applied.
- Activation margin of the particle blocks (200 px) and their lack of scale (the block's `scale` is not applied to the emitter) are assumptions. The trap ones (`trapControlled`) stay stopped until the group system exists.
- Position/geometry of the weather emitters, number of splashes (30), number of bolts and duration of the bolt (0.45 s) and the flash (≈0.1 s): the geometry constants come from the disassembly; the fade duration of the bolt and the exact range of the bolt's position could not be read (the decompiler loses the float arguments): they are estimates.
- No thunder or rain sound (the sound system is not done).
- `ParticleSystemQuad::create` writes a "system without a texture" warning for each emitter (harmless: the texture is assigned right after).
- Memory/consumption measured only by eye (rss ≈230-260 MB when loading); no weather soak or test on other GPUs.

# Milestone 4 - Triggers and groups (verification on the POCO M5s)

Date: 2026-11-15. Code: `game/src/Triggers.{h,cpp}`; `debug.fl.tp "x,y"` places the player (tests). It replaces the provisional activation of Milestone 3.

**Verified on the phone:**

- Level001, player placed in the box of the `TriggerOnOff` at (3395,1842): the log shows the full chain `TriggerOnOff -> group weather1 -> TriggerEventLightning (strike) + TriggerEventWeather (rain, fade)`, the rain stays active (306-336 particles) and the `TriggerOnOff` repeats every ~1 s (cooldown) while the player stays inside, as in the original code (`callOnlyOnce=0`).
- Level005: when walking left with the bot, the ember trigger (`TriggerEventWeather emberRain`) fires when the player's box enters the trigger's.
- Level004: `TriggerOnOff` fires its group when passing. Level002/003: 0 crashes. Level003: a `spawnTrigger` executes (group `wallBlock`) and the player is blocked by a wall at x≈638, before the snow trigger at x≈499 (it NO longer starts snowing when the level loads, unlike Milestone 3).
- 0 crashes (empty buffer) in Level001-005.

**Rules implemented (from the disassembly):** trigger box = 57×scale centered; it executes when overlapping the player's box (28×80); `calledByEvent` is not in the world and is only executed by a group call; `executeTrigger` respects `sleeping`, `callOnlyOnce` and `triggerDelay`; `activateTrigger` calls the group (wake/sleep + `activateObject:0`); 1 s cooldown on the event and OnOff types. `trapControlled` particle blocks respond to group calls (activate/deactivate).

**NOT verified / limits:**

- Only 4 trigger types exist: `spawnTrigger`, `TriggerOnOff`, `TriggerEventWeather`, `TriggerEventLightning`. Unsupported (ignored): `cameraTrigger`, `TriggerCameraMove`, `TriggerEventCameraLimit`, `SafeSpot`, `FallDeath`, `ToggleShadow/ToggleBG`, `Sound`, `Dialog`, `Shop`, `Tutorial`, `Shake`, `Teleport`, `ExitLevel`, `AICommand`, `GroupController`, `Despawner` (Level001: 66 of 87 unsupported).
- Groups only contain triggers and particle blocks. The other objects with `groupID` (NPCs, blocks, traps, `wallBlock` walls) do not respond to group calls yet.
- The section system (activating/deactivating objects by section) was not implemented; the trigger-player overlap is always evaluated. `sleep` / `sleepTarget` / `wakeTarget` and pause/resume rules applied in a basic way; `turnOnSkipReset` ignored.
- Not compared with the original running. The `triggerDelay` and the 1 s cooldown do come from the binary (constant 1.0 in `Trigger::init`).

**Faint rain (review)**

- It is not a format problem: compared with RGBA4444 and RGBA8888 the effect is identical (≈2-3% of pixels change by >12 levels relative to having no rain).
- The data explain it: `weatherRain.plist` uses `startColorAlpha` 0.23 / `finishColorAlpha` 0.15, size 30, blending (SRC_ALPHA, ONE), and the texture `rain.png` is an oval white drop with alpha max 136/255; in addition the textures are premultiplied (effective alpha²). There is nothing to "fix" blindly: probably the original is also subtle. Without a visual reference of the original, it is left unchanged.

# Milestone 5 - More triggers and faithful camera (verification on the POCO M5s)

Date: 2026-11-15. Code: `Triggers.{h,cpp}` (`TriggerHost` interface), `LevelScene.cpp` (camera). Screenshot: `personal/level_shots/cam_zoom_trigger_level001.png`.

**Camera rewritten** according to `PlayLayer::updateCamera:` (before it was an invented follow): center = player + offset (`offCameraX/Y`, default 0); per-frame smoothing 1/5 in X and 1/20 in Y; scale = 1 − 0.00313·zoom (zoom is an integer that rises with `cameraTrigger`); left/bottom limits always (0 by default), right/top only if ≠ 0; it is no longer clipped to the level size (only in the free debug camera); camera lock (x, y or both); shake.

**New triggers:** `cameraTrigger` (zoom, offset, lock/unlock), `TriggerEventCameraLimit`, `TriggerEventShake`, `TriggerEventSafeSpot`, `TriggerEventFallDeath`, `TriggerExitLevel`, `teleportTrigger` (only those called by group).

**Verified on the phone:**

- Level001: placing the player in the `cameraTrigger` at (1479,1620): zoom 50 → scale 0.84 (HUD z0.84) and camera shifted +20 in X relative to the player (cam 1499 / player 1479), no crash. The scene looks more open.
- Level001: left camera limit 597 applied on entering its box; FallDeath → fade, respawn at the last safe point (`SafeSpot`), 0 crashes.
- The camera follows the player with the original's smoothing (cam == player when still).

**NOT verified / limits:**

- **Camera:** the end of `updateCamera:` was not read (mid/foreground background parallax not implemented); the fine offset during zoom and the exact equation when locking are an interpretation of the decompilation.
- `TriggerExitLevel` only shows "Level completed" and freezes the player (missing exit animation, saving and advancing to the next level).
- `FallDeath` neither subtracts life nor kills (in the original `Player::playerFell:` uses health: if ≤ 2 it dies, otherwise fade and respawn); the health system is missing.
- `teleportTrigger`: the group branch is implemented but NOT tested on the phone. The teleporters in the world (those activated by the action button) are not executed.
- Still unsupported: `ToggleBG`, `ToggleShadow` (shadow/spotlight system), `Sound`, `Dialog`, `Shop`, `Tutorial`, `TutorialPopup`, `StopCameraMove`, `TriggerCameraMove` (guided camera), `AICommand`, `MovableDespawner`, `GroupController`, `Checkpoint`.
- The camera limits that triggers set by group (many `calledByEvent`) depend on the group being called; the groups only cover triggers and particles.

# Milestone 6 - Enemies and combat, first slice (verification on the POCO M5s)

Date: 2026-11-15. Code: `Enemies.{h,cpp}`, combat in `Player.{h,cpp}`, hearts and death in `LevelScene.cpp`. Screenshots: `personal/level_shots/combat_*.png`.

**Verified on the phone** (`FLGAME` log + screenshots, Level001):

- 46 definitions from `enemyDefinitions.plist` loaded; 19 of Level001's 25 NPCs created (the 6 omitted are `FireImp` / `FrostImp`, type `Caster`, and `Witch`, type `Cinematic`).
- **Skeleton** (`Melee`): drawn with the piece-based animation of `Skeleton_AnimDesc.plist` (73 frames), walks (patrols), the player enters its range, it chases, attacks and hits; its art faces left by default (as in `NPCMelee::checkForHit`).
- **Bat** (`Bat`): flies, chases the player and hurts it on contact.
- **Player:** health in quarter hearts (12 = 3 hearts, `GameManager::loadSaveNumber`); HUD with `FLHeart_0x_001`; takes damage with knockback, immunity and hit animation; on reaching 0 it dies, fades and respawns with health restored. Melee attack with a 3-hit combo and animations `Frost_Attack_1_Anim` / `Frost_AttackAir_1_Anim`.
- One skeleton and one bat were defeated with the player's attack (bot); the bat launches its death effect. 0 crashes (empty buffer).
- Health lost by falling into the void: -2 quarters (if health-2 < 1 it dies), according to `Player::playerFell:`.

**Extracted from the binary (reliable):** player radius/reaction every 20 frames with |dx| < `aggroRange` and |dy| < 50 (`NPCGlobalState`); patrol turns without ground ahead or outside `patrolDistance` (`NPCPatrolState`); chase: every 20 frames it looks at the player, every 10 it attacks if |dx| < swingWidth; hit after `swingDelay` in the adjacent box in front of size `swingWidth`×`swingHeight` (`NPCMelee::checkForHit`); `takeDamage(pos, kickBack, damage, type 5)`; speed -1/-2/-3 → 1/2/3; the player's hit window 100 wide (`getControlRect:1`); hit delay 0.13 s ground / 0.06 s air; new game health 12.

**NOT verified / assumptions (they do not come from the binary):**

- Player damage per hit (1), each enemy's damage taken as the plist's `damage` unscaled, immunity duration (1.5 s), duration of knockback/stun, player's knockback, enemy recoil, duration of each combo hit (0.32/0.40 s) and distribution of attack frames (1-7/8-14/15-20), bat contact cooldown (1.5 s).
- **Bat:** sinusoidal patrol and simplified chase (`NPCFlying::updateSteering:` or its states were not read); skeleton chase speeds equal to the patrol one; loss of interest at 2.5× the `aggroRange`.
- Not implemented: `Caster` types (imps, projectiles), `Charger`, `Bomber`, `Bouncer`, `Flamer`, bosses, archers, golems, `Cinematic` (Witch); coin/object drops; sounds; spawn effect beyond the animation; Fire/Ice stance switch and player projectiles; falling attack/stomp; the enemy's `getHit`; enemy color flash by `flashColorStr`; propagation of `callTriggerID`.
- Enemies are only simulated near the camera (±400 px); the original activates by sections.
- The skeleton with `spawnedByTrigger` / `playSpawn` was not tested in real play (the group activation path in code was) nor the player's death with a fade beyond the earlier test log.
- Not compared with the original running.

## Collision review (falling loop) - 2026-11-15

**Cause found** (verified on the phone): the curved ground only "lifted" the player if their feet were ≤ 9 px below the surface. Between contiguous curves (e.g. the end of Level001's stone ramp at x≈1156 and the grass that follows, ~10 px higher) the player could not climb the step, fell into the pit below, the `TriggerEventFallDeath` returned them to the safe point and they fell again: the loop. Before, the bot got stuck at (1353, 1541); now it gets past the ramp and reaches the first pit with floating platforms.

**Fix** (according to `CurvedBlock::checkCurveCollision::` + `Player::collideWithGround::::` of the binary): on a NON-passable curve, if the player's x falls within a segment and their feet are below the surface, the player is placed on top of it without the 9 px limit (the curve is solid terrain under its line). A safety limit of 70 px is kept (assumption; the original does not have it) so as not to lift them onto ceilings or overlapping curves. `passable` curves remain one-way (+10). Among several curves it picks the surface closest to the feet.

**New:** `bouncy` blocks (bounce mushrooms) had no collision, so it was impossible to cross where the design requires bouncing. They are now bounce zones: on touching them the player receives (`bounceX`, `bounceY`) (`propellActor:`). Tested: the mushroom at (4908,1882) launches about 330 px and the player lands on Level001's upper platform.

**Verified:** Level001 with a walking bot: it no longer falls at the ramp step; the first pit (x≈1540-2200) is a legitimate jump between floating platforms with spikes (the platforms' collision matches the art, see `personal/level_shots/col_pit_platforms_level001.png`); falling into it leads to respawn at the last safe point, as in the original.

**NOT verified / pending (may still cause looping falls):**

- Blocks with no collision yet: `moving` (moving platforms; in Level003 and Level005 there are ~11-12 and in Level002 18), `BlockSpring`, `movable`, `rolling`, `destructable`, `trapFalling`, `BlockWave`, `statue`, `switch`. If the path depends on them, the player falls.
- No lateral collision of the curves' edges (`setupEdges` / `checkCurveCollisionSide:`): an almost vertical slope is crossed from the side.
- The bounce velocity uses the plist values as is (15 px/frame); it was not compared with the original.
- Only Level001 was traversed with the bot; the other levels were not checked on foot.
- There is no death plane: if the player falls out of the level without a `FallDeath` trigger, it falls indefinitely (seen with the bot in Level001, y=-5000).

## Automatic exploration bot and moving platforms - 2026-11-15

Code: `Explorer.{h,cpp}` (`debug.fl.explore 1`; writes `files/explore_<level>.json` and draws the reached points with `debug.fl.col 1`), `Moving.{h,cpp}`, blocks by group and switches in `LevelScene.cpp`.

**Method:** breadth-first search with the real player physics and the real collision; from each ground point it tries walking to both sides and 9 jumps (3 heights × 3 directions in the air), and the mushrooms' bounces. The moving platforms are modeled by their extreme positions.

**Result (before the moving platforms → after):**

- Level001: it reached x=10797 (stopped at the `BlockSpring`s) → exit reachable (x=13825).
- Level004: x=6392 → exit reachable (x=8829).
- Level003: x=1779 → x=2364; Level002: 2669 → 2823; Level005: 2259 (no change).

**Derived fix:** the `moving` blocks had no collision or movement (one fell off them). They are now dynamic solids that move according to `generateBlockAction:` (once / repeat / back-and-forth, with easing), carry the player on top and, if they are `spawnedByTrigger`, do not exist until their group calls them. The solid `spawnedByTrigger` blocks also do not exist until their call.

**What still blocks (it is not collision):** Level003 (`BB` boss), Level005 (barricade + `KnightChampion` ambush) and Level002 (traps/lasers and trap groups). See the section «Coverage of the Android version versus the IPA's logic» of this log.

**Verified:** the 6 levels load and run 25 s with a bot without crashing (empty crash buffer). NOT verified: that the moving platforms can be crossed playing by hand (only by the explorer and by loading); `BlockSpring` without movement.

# Milestone 7 - BunnyBoss boss (BB, Level003), first version - 2026-11-15

> Superseded by Milestone 8 (below): the health 180, the column strike, the hit zones and the attack thresholds (which were inverted here) were corrected there.

Code: `Enemies.cpp` (`stepBoss`), `LevelData` (`callTriggerID`), test properties `debug.fl.god 1` (player without damage) and the suffix `|xN` of the bot script (repeats N times; the limit of an Android property is 92 bytes).

**Verified on the phone** (Level003, bot with god mode): the boss is drawn with its rig (22 pieces, `BBAnimationDesc.plist`) and attacks (`attack1/2/3` according to distance, thresholds −140/−280 of `initiateMeleeAttack`); at 2/3 and 1/3 of health it calls the groups `BBSpawn03` and `BBSpawn02` (ZombieBunny and bats appear); the player defeats it and, on dying, the NPC calls its `callTriggerID = BBDeath`, which fires the right camera limit (3873) as in the original level. 0 crashes.

**Correction during the test:** the boss fell by gravity with its 240×310 box and ended up on top of the ceiling (y=1918); it now stays where the level places it.

**NOT verified / assumptions:** boss health = 20 hits (the plist says 5 and the bar divides by 180: it could not be extracted); reach of `attack2/3` (108 only for `attack1` comes from `swingWidth`); damage of each attack = 1; no spit (`initiateSpitAttack`), no vulnerable head/tummy zones (`takeDamageFromPart`), no dizzy phase or ice platforms, no boss health bar, no entrance cutscene; the 5 SBT (Hopper) of the minions do not exist yet. It was not checked that after `BBDeath` Level003's exit is reachable by playing.

# Milestone 8 - Polished BunnyBoss, Fire/Ice stance, projectiles and BK boss - 2026-11-15
New/changed code: `Projectiles.{h,cpp}` (player projectiles), `Player.{h,cpp}` (stance, firing, hit type and damage), `Enemies.{h,cpp}` (immunities, `stepBoss` rewritten, `stepBK`), `Controls.{h,cpp}` (stance button), `LevelScene.{h,cpp}` (boss bar, groups), `Moving.cpp` (`resetGroup`), `Collision.{h,cpp}` (`overlapsSolid`, `playerExclusive`), `Triggers.h` (`callGroupMode`). New test properties: `debug.fl.stance fire`, `debug.fl.boss head|headR|headB|phase2|low`, `debug.fl.explore 2` (explorer with the `BBlock` group already deactivated), letter `S` in the bot script (switch stance). Reverse-engineering findings for this milestone are in the binary analysis section «Milestone 8 - Player combat, NPCBunnyBoss and NPCKnightChampion» (the original working notes, `docs/RE_NOTES.md`, are not included).

### Player: stance and shooting

- Ice stance (default) / Fire: changes the atlas (`Frost_*` / `Fire_*`) and the element. The original's damage types: 0 Fire projectile, 1 Ice projectile, 2 Fire melee, 3 Ice melee, 5 physical.
- The attack button strikes in melee if there is a hittable object within reach (`lookForEnemy`) and otherwise shoots (Frostbolt / Fireball): 10 per frame, 0.6 s lifetime, 0.4 s between shots, origin at width/2+20 in front and 5 below. Melee damage: 1/1/2 depending on the combo hit.
- My assumptions: the stance button (circle at the top right; the original fires it with a gesture not recovered), launch delay 0.12 s, stance recharge 0.5 s.

### BunnyBoss (Level003) - now faithful to the binary

- Health 180 (`specificReset`; previously assumed to be 20 hits). Tummy (100×150, melee only, 15 health of its own) and head (50×120, projectiles only, damage ×10, the red/blue light decides which element damages it). Cycle: attacks → tummy to 0 → stunned with the head exposed for 10 s and ice platforms → 3 hits on the head = phase 2 (6 s spitting, minions `BBSpawn01/02/03`) → attacks again → on dying: `BBlock` deactivated, shake, `death`, `spawnSBT`, `BBDeath`.
- Strike: 75% column / 25% spit (always spit in phase 2). The strike is a 150×400 column over the player's last known position (sampled every 0.5 s) with an indicator that appears in 0.5 s; the damage arrives at 1.2 s; waits 4 s ±50%.
- Correction: the `initiateMeleeAttack` thresholds were inverted (`attack1` is the far one and `attack3` the near one).
- On-screen boss health bar (`updateBossHealthBar`: health/180).
- **Verified on the POCO M5s** (bot + god mode): tummy 15→0 with melee, head exposed, climbing via the ice platforms to the shooting point, Fire shot against blue light → "head hit, health 170, head 1/3"; with the wrong light the projectile is absorbed (result 2); phase 2 (minions `BBSpawn02` = bats, 3 spits, attacks again); death with `BBlock` deactivated + `BBDeath` + camera limit (3873); `debug.fl.explore 2` in Level003: exit REACHED (x=4429) with the boss defeated.
- **Findings:** the shot must go over the `BBlock` wall of scale 1.4 (top at y≈1604), so one must jump from the ice platforms; the `playerExclusive` walls do not stop projectiles (`collisionCheckObject:`).
- **Boss pending:** the spit's damage is done by the `trap` blocks `BBA1`/`BBA2`/`BBA3` (the `trap`s did not yet exist: only their groups are activated/deactivated); the 5 SBT (Hopper); entrance cutscene; unrecovered delays (ice reset 2 s and spit group duration 2 s, assumed).

### BK boss (`KnightChampion`, Level004 and Level005)

- Health 50, `dmgPerPhase` 10. Always immune to projectiles except when tired; the physical (5) does not affect it. Chases slowly (0.8); every 10 frames: far (≥160 and <500) 20% chain; near hammer strike (`attackBig`, hit at 1.36 s, 160×200, damage 2) with the rule 2 hammer strikes → chain and 2 chains → hammer strike, otherwise 30% chain. Chain: `attackChain` and spiked ball (`spikeBall_001` + `chain001`) up to min(400, distance)+[100,200], damage 1 and knockback (4,4).
- Every 10 damage: it gets enraged (1 s, invulnerable, shake) → charges at speed 4 until a wall or no ground → tired 4 s (vulnerable to melee AND projectiles; the damage in this stretch does not count toward the phase) → recovers and starts over. On dying it calls `callTriggerID` (Level005: `bossplat2`).
- **Verified:** Level004 and Level005 on the phone: the full rig is drawn (159 frames), hammer strike and chain hit, phase of 10 → enraged → charge → "crashes / no ground, ends up TIRED" → recovers; death with a call to `bossplat2` (Level005). 6 levels: load + 22 s of bot without crash.
- Level004: the BK is cinematic (controlled by AI commands, with no content in the level plist): it stays still and invulnerable; the exit is at x=8323, next to it.
- My assumptions: contact damage when charging (2 every 1.5 s), the hammer's effect is drawn on the ground before the strike, the chain is a stretch of `chain001.png` (the original uses `FLChain`, not decompiled), direction of the charge = toward the player when getting enraged. NOT tested: timings of the full fight with a human player, the no-ground fall rule in other stretches, projectiles against the tired BK.
- Test note: a 60 s test was altered because the screen was physically touched (the player moved by itself); it was repeated without touching and did not reproduce.

# Milestone 9 - `trap` blocks, contact damage and Casters (enemy projectiles) - 2026-11-15

New/changed code: `Traps.{h,cpp}` (new), `Projectiles.{h,cpp}` (hostile projectiles), `Enemies.{h,cpp}` (type `Caster`, mixed drawing rig + frame by frame), `Player.cpp` (`takeDamage` with type and stance immunity), `LevelData` (fields `bType/bSpeed/bInt/bDur/ID/lockedTo`), `LevelScene.cpp`. Reverse-engineering findings for this milestone are in the binary analysis section «Milestone 9 - Trap, TrapArea and NPCCaster» (the original working notes, `docs/RE_NOTES.md`, are not included).

### `trap` and `damaging` blocks

- **Shooter** (`bType` = projectile name, e.g. `kProjFire_Dot`): after `delay` s it fires and repeats every `bInt` s (0 = a single shot); heading according to rotation (the art faces left: −90° = downward), `bSpeed` per frame, lives `bDur` s. **Area** (`TrapArea`): each cycle switches on its children (blocks with `lockedTo` = its `ID`) and switches them off at `bDur` s (−1 = permanent). The children are other shooters (they fire while on) or `damaging` blocks.
- Loose `damaging`: contact damage (1 and knockback 4: assumption, `collisionCheckObject:` takes `damage` from the block). The `spawnedByTrigger` ones wait for their group (modes 0/2 activate, 1 switch off, 3 pause).
- **Stance = defense:** `Player::takeDamage` ignores types 0/2 with Fire stance and 1/3 with Ice (aura). The `kProjFire_Dot` points hurt the Ice player and the `kProjFrost_Dot` ones the Fire player.
- **Verified on the phone:** phase 2 spit of the BunnyBoss (groups `BBA1/2/3` → 74 child shooters that rain for 2 s: "PLAYER hurt by projectile (type 0)" with Ice stance; the blue ones do nothing to it); Level001's `damaging` (bush) hurts on contact; 6 levels with 22 s of bot without crash.
- **Unsupported:** `trapLaser` (8, Level002: beams with mirrors/receivers) and `trapFalling` (3, falling icicles); the `damaging` with `lockedTo` whose parent is a laser stay off (orphans: 2 in Level001, 4 in Level002), it is not known which `trap` they depend on.
- My assumptions: contact damage, simulation only within ±700 px of the view (the original activates by sections), no `_on` flash of the trap when firing.

### Casters (`FireImp`, `FrostImp`; AIType `Caster`, 17 NPCs)

- They reuse the patrol/chase AI of the `Melee` ones. If the player is closer than `attackDistance` (×[1, 1.1] at random): it stops, animates `attack` and at `attackDelay` s launches the projectile `bType` (speed `bSpeed`, life `bDur`, scale `bScale`) from `projectileOffset`, and respects `attackCooldown`.
- The FireImp is immune to Fire and the FrostImp to Ice (`immunity` from the plist), like the earlier NPCs.
- **Correction:** NPCs with mixed animations (piece-based rig for `idle`, frame by frame for `walk` / `attack`) were not drawn; now they are.
- **Verified:** Level001's FireImp: it is drawn, fires and hurts (type 0) the Ice player; with Fire stance it does no damage.
- **Not verified / pending:** the `BOS` type (third Caster in the definitions, does not appear in the levels), `useArrow` (arrows), launch effects (`effectSprite`), the imps' `death` animation.

# Milestone 10 - Lasers, icicles and spikes on platforms - 2026-11-15

Code: `Traps.{h,cpp}` extended (types `trapLaser`, `trapFalling` and `damaging` with `moving` parent), `LevelData` (`laserType`, `maxLaserLength`, `boxHeight`), `LevelScene.cpp` (sprite hooks). Reverse-engineering findings for this milestone are in the binary analysis section «Milestone 10 - TrapLaser, LaserBeam, TrapFalling» (the original working notes, `docs/RE_NOTES.md`, are not included).

### Lasers (`trapLaser`, 8 in Level002)

- Beam of growing length: 10 points per frame up to `maxLaserLength`; it is cut against solids (up to 48 points are ignored if the emitter is embedded in a wall). Damage 1 of type Fire (`laserType` Fire) or Ice (Frost): the stance of the same element ignores it. Sprite `fireLaser_01`/`frostLaser_01` (atlas `laserTest`), shine (`laserBeamParticle`) and impact (`laserHitFire/Frost`) as particles; the emitter switches to its `_on` frame while firing.
- Direction according to rotation (−90 down, 90 up, 180 right, other left), same as `TrapLaser::updateLaserDirection`.
- **Verified on the phone (POCO M5s):** the 8 lasers switch on (`LASER ... largo=500` - "length=500", the horizontal trio at x=7035 measures 1200, those at the end of the level are cut to 280-360 against solids); with Ice stance the Fire laser hurts, with Fire stance it does not; the Ice laser hurts with Fire stance; screenshots `personal/level_shots/laser_l2_*.png`.
- There are no mirrors or receivers in any level (`BlockLaserExtender/Reciever` remain unimplemented).

### Icicles (`trapFalling`, 3 in Level002)

- When the player enters the zone under the icicle (double width, `boxHeight` high) it shakes 0.3 s (±5 points), falls 300 points in 0.7 s (EaseIn 2), and 0.2 s later disappears; it does contact damage (1, knockback 4, physical) while it shakes or falls. It resets when the player moves away more than 1500 points.
- **Verified:** the one at (3294,1200) activates and hurts the player underneath (`CARAMBANO activado` - "icicle activated", health 11/12). The exact moment of the fall was not captured, only before (`icicle_idle.png`) and the result.

### Spikes on moving platforms

- The `damaging` blocks whose `lockedTo` is the ID of a `moving` block (7 in total: 2 in Level001, 4 in Level002, 1 in Level005; before switched off) travel with it. Verified with Level001's bone spear: the two tips go down with the shaft (`rider_l1_0.png` and `rider_l1_3.png`).

### Tests

- The 5 levels and the cave load and run 22 s with a bot without crashing after the changes.

### My assumptions

- Contact damage of icicle and laser = 1 (the laser's is in the binary: `setDamage:1`); knockback (4,4) confirmed in `collisionCheckObject`.
- Additive blending of the beam (the original uses `setBlendFunc` with values that could not be read) and damage thickness 0.8 × sprite height (from `LaserBeam::rect`).
- Simulation only within ±700 points (+ maximum length for lasers) of the view; the original activates by sections.
- Not tested: a laser with positive `bInt` / `bDur` (on/off cycle): none of the 8 uses it.

# Milestone 11 - Hopper, Charger, Bomber, Flamer, Bouncer and Jumper - 2026-11-15

Code: `Enemies.{h,cpp}` (new `stepBouncer/stepCharger/stepFlamer/stepJumper/detonateBomb`, `contactHurt`), `LevelData` (per-instance data of the StoneFish), `LevelScene.cpp` (typed damage of the flame). Reverse-engineering findings for this milestone are in the binary analysis section «Milestone 11 - NPCHopper, NPCBouncer, NPCCharger, NPCBomber, NPCFlamer, NPCJumper» (the original working notes, `docs/RE_NOTES.md`, are not included). With this, all the NPCs of levels 4 and 5 load (24/24 and 28/28); in 1-3 only the witch (`Cinematic`) is missing.

| Type | How many | Reconstructed behavior |
|---|---|---|
| Hopper (`SBT`, `SBT2`) | 13 | Patrols and chases like a Melee, with no attack of its own; does contact damage. `SBT2` has `ignorePlayer` (never reacts). |
| Bouncer (Skull/Fireling/Frostling) | 8 | Bounces non-stop: lands (`bounce` 0.2 s) -> `liftOff` with vertical velocity 4..6 -> `up` / `down`. Advances on takeoff (toward the player if it has seen it) and stops on landing; it does not look at the ground. Does contact damage. |
| Charger (Fireling/Frostling/Skeleling) | 4 | Patrols; on seeing the player (aggro) it charges in a straight line (`chaseSpeed`) until a wall, stops for 2 s and returns to patrol; does contact damage. |
| Bomber | 6 | Same as the Charger, but on touching the player, on dying or on receiving physical damage it explodes: if the player is at <= `blastRadius` (100) it takes 1 damage and is thrown; ring effect + `fireExplosion.plist`. |
| Flamer | 7 | Patrols/chases; with the player at < 150 in X it stops, `toFire` (0.36 s), launches a 2-4 s flame (block `FireTrap_r/_b` rotated 90°, scale (0.8, 1.2), at pos + (103·dir, −8); damage 1 of the Flamer's element, ignored by the stance likewise), `fromFire` (0.6 s) and is ready again. |
| Jumper (StoneFish) | 2 | Invisible; waits `jumpDelay` + [0,1)·`jumpDelayVar`, jumps with `jumpForce` (+ variation) and `gravityMod` per instance, rotates according to its velocity and hides again 50 points below its origin. Does contact damage. |

**Verified on the POCO M5s:** Level004's Charger (charges, hurts), Level004's Flamer (flame drawn, `JUGADOR herido por llama (tipo 0)` - "PLAYER hurt by flame (type 0)" repeated with Ice stance), Level005's Bombers (charge, explode at 38 distance and hurt), Level005's Bouncer (seen mid-bounce), Level002's SBT (chases and hurts), Level002's StoneFish (the log shows the jumps with gravity ×0.48); screenshots `personal/level_shots/{charger_l4,flamer_l4,bomber_l5,bouncer_l5,hopper_l2}.png`. The 5 levels and the cave run 22 s with the bot without crashing.

**Assumptions:** contact damage with a grace time of 90 frames; the Bouncer's gravity ×1 (the real modifier could not be read); the StoneFish drawing has not been seen (the tested point is covered by the foreground rock, only the jumps were checked through the log); distance for giving up the chase (2.5 × aggro) as in the Melee ones; effects of the bomb's fuse, smoke from the Flamer's backpack and the push when the Charger stops are unimplemented; the "type 6" damage of the explosion is treated as physical; the Bomber with `aggroRange` 10 (one Level005 instance) reacts by its real range.

**Pending:** `NPCArcher` (`Arrow` arrows / `fireAtPos`: the level 2 BOW are of type Melee, so it is probably not used), `FirelingLaser` (`NPCLaser`: does not appear in the levels), `Cinematic` (witch), stomp (`jumpable` / `ignoreJumpDamage`) and the SBT's spawn effect (`spawn`).

# Milestone 12 - AI commands, cinematic BK and witch - 2026-11-15

Code: `LevelData` (new `commandContainer` -> `commandGroups`, `textContainer` -> `texts`, `spawnCallTriggerID`, AI-trigger fields), `Triggers` (type `TriggerAICommand`), `Enemies` (`runCommands`, `stepBrain`, type `Cinematic`, spawn call), `LevelScene` (`aiCommand`, `showDialog`). Reverse-engineering findings for this milestone are in the binary analysis section «Milestone 12 - AIBrain, AI commands and NPCCinematic» (the original working notes, `docs/RE_NOTES.md`, are not included).

- **Commands:** Idle (waits `duration` s), Goto (walks in X at `speed` per frame with the `walk` animation), RunAnimation, ResetAnim, Dialog (bubble with 0.4 s fade, `duration` s, 0.3 s), SpawnGroup, Deactivate (disappears), PowerOffBrain and PlaySound (only logged, there is no sound yet). One is executed per frame; Idle and Goto block until finished, Dialog/RunAnimation/SpawnGroup do not.
- **`TriggerAICommand`:** when the player touches it (only once) it empties the brain of each NPC in the target group, queues the group's commands to it and activates it. An NPC with `spawnCallTriggerID` calls that group the first time it enters play.
- **Level004's BK (cinematic):** verified on the phone with the real sequence: on loading the zone it calls `BKStart` (`BKG1`: `idle` animation); on stepping on the trigger (8146, 1815) it executes `BKG`: idle -> dialogue "You will never catch me!" (2 s, screenshot `bk_cine_a.png`) -> Idle 2 s -> Goto (8613) -> Deactivate. After that the BK is no longer there (`bk_cine_b.png`).
- **Witch (`Cinematic`, 3):** already appears in levels 1, 2 and 3 with her `idle` animation (screenshot `witch_l1.png`); she does not react to the player nor can she be hit (`NPCCinematic`: `setIgnoreDamage:YES`, empty `reactToPlayer`). None of the three witches receives commands in the levels, so `startled` / `scream` are not fired.
- With this all the NPCs of the 5 levels have behavior (25/25, 87/87, 13/13, 24/24, 28/28) and the 5 levels + the cave run 22 s without crashing.
- **Assumptions:** the text bubble is a white rectangle with the text without colors (the original uses `DialogLayer`/bubble with `<cr>` ... marks); the BK walks at its definition's `speed` (0.8); the walking does not look at collisions (like the state `NPCGotoState`); `PlaySound` pending.
- **Not implemented:** `TriggerDialog` (2), floating texts (`freeFloating`, e.g. Level003's congratulation), object/tutorial notices (`itemText`, `guide01`), `TriggerMovableDespawner`.

# Milestone 13 - Coins, objects, drops and destructible blocks - 2026-11-15

Code: `Items.{h,cpp}` (new: `ItemSystem`, `Progress`), `LevelData` (`itemContainer`, `dropItem` of NPCs and blocks, `health`/`damageType` of destructibles), `Enemies` (drops its `dropItem` on dying), `Player` (`heal`, `melee3Unlocked`), `Controls` (stance button hidden without the Heart of Fire), `LevelScene` (gold HUD, object notice, hits on destructibles, progress). Reverse-engineering findings for this milestone are in the binary analysis section «Milestone 13 - BlockItem, ItemDropper, ItemManager, BlockDestructable» (the original working notes, `docs/RE_NOTES.md`, are not included).

- **Objects (`BlockItem`):** `UISheet` icons according to `ShopItems.plist` (`gem_green/blue/red` for `kItemCoin1/2/5`, heart for `kItemHealth`, `item_heart_of_fire`, `item_elemental_sword`). Those an enemy drops bounce (initial velocity x = ±(1 + [0,1)·2), y = 5 + [0,1)·3), health sinks at −0.2/frame, unique ones are still.
- **Picking up:** coins add 1/2/5/10/20 to the gold (counter under the hearts, `coinEffect` particle in the gem's color); health heals 2 if needed; unique objects are marked as picked up (they do not appear again), call their `activationGroup` and show the level's `itemText`.
- **Abilities as in the original:** the Heart of Fire (Level001) unlocks the Fire stance and the Elemental Sword (Level002) the melee. Without them there is no stance button (invisible) nor melee strike (only projectiles are shot). `kItemMelee3` (third hit of the combo) is considered purchased (local unlock decision).
- **Progress between levels:** gold, abilities and unique objects picked up are saved in `UserDefault`. Without a saved game it is deduced from the level (Level002 with Fire; Level003 onward with melee). Debug property `debug.fl.items`: `all` (everything unlocked), `none` (nothing, not saved), `reset` (erases the game).
- **Drops (`ItemDropper`):** `single` drops with probability `chance`; `multiple` chooses between `itemsToPickMin` and `Max` of its items with a roulette weighted by `chance` and without repeating (with `evenCountChance` the number is rounded over a uniform distribution). They drop where the enemy dies (also the Bomber on exploding) or the jar breaks.
- **Destructibles (`BlockDestructable`, 16 jars in Level002):** `health` life, the damage of the type that makes it immune does not count; on reaching 0 it fades, calls its `switchGroupID` and drops its `dropItem`. Hits and projectiles break them.
- **Verified on the phone:** Level001's Heart of Fire (picking it up shows "You picked up the Heart of Fire!", lights the altar through its group `itemG1`, the stance button appears; on relaunching it is no longer there and the ability persists; screenshots `item_fire_l1.png`, `item_fire_l1b.png`); enemy drops in Level005 with coins picked up (counter 2, `drops_l5.png`); Level002 jar broken and drop (`OBJETOS destructible roto` - "OBJECTS destructible broken"); the gold is kept between runs; the 5 levels and the cave run 22 s without crashing.
- **Assumptions:** gravity of the objects 0.3 × 0.8; sway of `kItemAnimHover` (±4); object text 3 s; position of the gold counter (under the hearts); `kItemMelee3` already purchased.
- **Not implemented:** heart pieces (only counted) and chest `superContainer` (Level002), gem sound, particle effects of the jars (`hitParticle` / `destroyParticle` are "0" in the data), `BlockObjectSpawner`, shop, `ItemSelectLayer`/inventory and usable objects (`kItemElementalBomb`, `kItemTimeWarp`, potions).

# Milestone 14 (2026-11-15): faithful HUD, free-touch stance, minimal pause and the witch's shop

Code: `Controls.{h,cpp}` (redone), `Shop.{h,cpp}` (new), `LevelScene` (HUD, pause, action button, shop, synthetic test touches), `LevelData` (`TriggerShop`), `Items` (`Progress::inventory`).

- **HUD like the original** (`ControlLayer::initWithColor:`): `menuIcon` portrait at the top left (anchor (0,1), position (2, height−3)), hearts starting at x=60 with step width·0.8+2 and scale 0.8, gold with `goldFont.fnt` (anchor (1; 0.5), scale 0.8, 6 points from the gem) and item slot with backpack (`interface_item_slot`). The height of the first row of hearts, the gem position and the slot's come from the screenshot (measured), not from the binary. The debug text is no longer visible (only with `debug.fl.col` or tapping the center of the top edge).
- **Stance:** there is no button any more. A tap in any free area switches stance (`pushButton:7`) if the Heart of Fire is unlocked; the touch-check order is the original's (portrait → D-pad → jump → attack → item slot → action button → rest).
- **Pause (minimal):** tapping the portrait freezes the world and shows Continue and Restart. The original `PauseLayer` (tabs, inventory, sound) is not done.
- **Shop:** on entering the box of a `TriggerShop` the `ActionButton_Shop` appears at its `buttonPosition`; tapping it opens the shop with the game paused. 3×2 grid (verified), icon at +30, price below, shopkeeper message (`chatFont`, 200 wide, with `<cg>` / `<cy>` colors), Buy button, gold counter, selection with `_on` icon, sold-out with `soldout_image` and `_off`. Purchase: without gold → Poverty; at maximum → Maxed Out; price ≥ 50 → Buy Item with confirmation; inventory and gold are saved in `UserDefault`.
- **Verified on the phone (POCO M5s)** with synthetic touches through the real event dispatcher (`adb input` is blocked): action button in Level001, Level002 and Level003; open; choose; buy without confirmation (price < 50 and free), buy with confirmation, cancel, Poverty, sold out and close. Pause: open, continue and restart (13 restarts in a row without failure). Stance: without the Heart of Fire a free tap changes nothing; with it it alternates Fire/Ice. Six levels 22 s each with pause and stance: 0 falls.
- **Bugs found and fixed during the test:** the test helper used `enumerateChildren("//*")` (invalid regex pattern) and aborted with `regex_error` (debug code, already replaced by a recursive search); and the `ShopItems.plist` rank was chosen as 1 + units purchased, with which the purchased potion started to show blank (now always rank 1).
- **What the original does with the inherited objects** (verified in `ItemInstance` / `GameStoreManager`): Level001 and Level002 sell identifiers that do not exist in `ShopItems.plist`; the original creates them anyway, with no title or description, price 0 and icon `icon_none`, and they can be «bought» for free. It is reproduced as is (with empty text instead of «(null)»). In Level002 the key uses keys (`itemName`, `itemDesc`, `textureName`) that `ItemInstance` does not read, so it comes out blank at 50 gold; Level003's looks fine.
- **Not verified / project-chosen:** position of the exit button, look of the notice windows (the original uses a frame `square01_001` that is not in the data), look of the price, height of the shop's gold gem, fade and sway of the action button, sounds (`OOT_Error.caf`, `unlock004.caf`), `ItemManager::getRankForItem:` (rank 1 is used), the meaning of `inStock` (the original creates the object with quantity 1 and does not read it), effect of using the purchased objects (potions, `kItemTimeWarp`, wings, boots: they do nothing yet), tap on the item slot (only logs).

# Milestone 15 (2026-11-15): sound and music

Code: `Audio.{h,cpp}` (new, on top of cocos2d-x's `AudioEngine`), hooks in `LevelScene`, `Projectiles`, `Items`, `Enemies`, `Shop`, `Triggers` (`TriggerEventSound`), `AppDelegate` (background) and `Collision::groundBlock` (ground material).

- **Level music** (`settings.bgMusic`): Level001 and Level004 `loop_18.mp3`; Level002, Level003 and Level005 `song_01_undergroundForge.mp3`; LevelCave none (`"0"`). Fades in over 1 s and loops.
- **Effects verified in the binary:** footsteps according to the block's material (`mType`: 1 dirt, 2 wood, 3 and 5 grass, 4 snow, 0 dirt; random file 1–3 without repeating the previous one; the first at 0.10 s after starting to run and then every 0.32 s), landing (`Land1` / `Land2` alternated), sword (`frostblade06` in Ice, `fireblade01` in Fire), casting (`Frostbolt_cast` / `Fireball_cast`), stance change (`FL_Froststance` / `FL_Firestance`), gem (`gem01` with gain 0.7), broken jar (`pot_shatter`), projectile impact (`kProjFire_Fireball_hit` / `kProjFrost_Frostbolt_hit`), pause (`PauseMenu_Open` / `PauseMenu_Close`), purchase (`unlock004`) and the AI command `PlaySound`.
- The world effects drop in volume with distance from the view center (`1 − d/(0.9·zoom+300)`, 0 outside).
- **Pause:** the pause menu stops the music and the loops and resumes them on return; the shop does not (in the original only `pauseGame` pauses them). When the app goes to the background all audio is paused and on return what was not paused by the game resumes.
- **`TriggerEventSound`** (4 in Level001, the witch's house): `pauseBGMusic` / `resumeBGMusic` lower or raise the music, and with a sound identifier `toggleON` starts the `loop_08` loop or stops it with a fade. The fields were inferred from the data and from `playLoopedSound:ID:Duration:Gain:FadeIn:FadeOut:BG:`.
- **Verified on the phone (POCO M5s):** the music plays (`UrlAudioPlayer` created with the right file in the five levels with music and none in LevelCave); log of each effect (`debug.fl.audiolog 1`) with landing, non-repeating steps, casting, stance change and pause; the sound trigger of the witch's house starts `kSound01`; round trip to the background without a crash; six 22 s levels without a crash. It could not be heard: playback and gain are confirmed, not how it sounds.
- New debug properties: `debug.fl.mute 1`, `debug.fl.vol N` (music in %), `debug.fl.audiolog 1`.
- **Not verified / project-chosen:** default music volume (0.7; the original saves `BGMusicVolume` and the initial value is not known), duration of the fades (1 s), gain of effects that do not set it (1.0), the exact moment of the sword sound (plays when the hit appears, the original at the start of the animation), and the damage effect `PlayerDamage.caf`, which the original plays but is not in the IPA (omitted). Also missing: the gold counter's gem sound (`gemCounter`), `fireflyPickup` (no playable fireflies), boss sounds (`BOW_*`), nor the menus.

# Milestone 16 (2026-11-15): checkpoints and the Level005 ambush

Code: `Checkpoints.{h,cpp}` (new), `LevelScene` (respawn, resume, stance), `Items::willHit`, special registry in `lookForEnemy`.

- **Checkpoints (`BlockCheckpoint`):** the `checkpoint` blocks (4 in Level001, 1 in Level005) activate when touched: the player respawns at (x, y − height/2 + playerHeight/2 + 5) of the block and with the stance it had; they call their group only once; the five stones rise and light up (in fact they form a golden crystal), a ray of light appears, two particle emitters (`shineMedium`, `checkpointSparkle`) and the text «Checkpoint» (`goldFont`). The point is saved per level in `UserDefault` (`fl_cp_<level>`, equivalent to `kLastCheckpoint`); when reopening the level it resumes at the last one with the previous ones already lit. Finishing the level or the pause's Restart erase it (the latter is an assumption).
- **Verified on the phone:** activation (`CHECKPOINT 102 activado: reaparece en (4303,1922)` - "activated: respawns at"), resuming after closing and opening the app (starts at the point and with the stones already raised), death by spikes → respawns at (4303,1922), and six 22 s levels without a crash.
- **Verified in the binary:** the respawn formula, the single call to the group, `passedCheckpoint:` / `isLastCheckpoint:`, saving the stance (`setLastStance:`), the 250-high ray with opacity 160 when restoring and the five stones with their position within the block (33,41), (19,30), (15,27), (38,25), (46,28).
- **Inferred or approximate:** the meaning of the travel, duration and sway constants of the stones, the final width and the layer of the ray, the text durations, and that Restart erases the point.
- **Not included:** the reset of enemies and objects on death (`resetObject` / `skipReset`): today the world does not reset on respawning.
- **Level005 ambush:** no new code was needed. The ambushes are `spawnTrigger` (`ambush1` at (1318,1586) with a `FirelingMelee` and `ambush2` at (1686,1905) with a `Bat`) over NPCs `spawnedByTrigger`, which already worked; it was checked on the phone (`NPC FirelingMelee of group 'ambush1' appears at (1115,1571)` and `NPC Bat of group 'ambush2' appears at (1803,1921)`). The diagnosis of Milestone 8 («depends on `KnightChampion`») does not hold: the automatic explorer stops at x=2259, right where there is a switch (`platswitch1`, which lowers a platform) that the explorer does not know how to hit. It is the most probable explanation; the rest of the level was not traversed by playing.
- **Bug found:** `Player::lookForEnemy` decides whether to strike or throw with `PlayLayer::willHitEnemy:`, which besides enemies looks at the «special» registry (switches and destructibles, `myType` 9 and 10). Only enemies were considered, so next to a switch or a jar without enemies the attack button threw the projectile and did not hit them. Fixed and tested: the hit next to Level005's switch now calls `platswitch1`.

# Milestone 17 (2026-11-15): English texts, world reset on death and object dialogue

**Rule:** all text the player sees is in English (the pause and any other section). The logs (`LOGI`) remain in Spanish because they are not interface.

- **English texts:** the pause no longer has the title «Pausa» (there was no verified text); Restart opens a notice with the binary's texts, Restart Level / Restart the level? with Cancel / Yes (the pause's buttons are the frames `Play_Btn` and `Replay_Btn`; there is no menu button because the menu does not exist yet). «Nivel completado» → Level Complete, «No se pudo cargar…» → Could not load… and the debug text (ground/air). The rest (shop, purchase notices, Checkpoint, dialogues) already came out in English.
- **World reset on death** (`PlayLayer::playerDied:` → `resetLevel:` → `resetObject` of each object without `skipReset`): enemies (health, position, order and initial state, rebuilt), blocks that appear by group (hidden again and without collision), moving platforms (to their initial position and state), switches (off), traps (rebuilt), placed objects and destructibles (reappear or are repaired, except unique ones picked up), triggers (can execute again), projectiles (erased), boss bar, sound loops (`stopAllLoopedSounds`) and music (rises again). Not touched: checkpoints (they have `skipReset`), gold, unique objects picked up, weather and camera limits. It is done with the screen black, just before respawning.
- **Verified on the phone:** death by spikes with an enemy defeated beforehand → `MUNDO reiniciado: enemigos=25` ("WORLD reset: enemies=25") and the level continues; deaths and resets in Level004 (BK boss) and Level005 (2 consecutive deaths, 2 resets), without a crash; six 22 s levels without a crash. Not tested: a death in the fight against Level003's boss (`BB`): the player was only hurt in the tests; the reset uses the same path.
- **Inferred:** that placed non-unique objects reappear (the binary puts them back to sleep and clears `firstRun`, but it was not seen whether the picked-up mark is kept) and that the gold earned is kept.
- **Object dialogue (`DialogLayer`, verified in the binary):** picking up a unique object calls its group (`itemG1`), whose `TriggerDialog` (delay 1 s, `passGroup = itemText`) opens the dialogue: pages of the group ordered by `order`, black bar of 420×100 with opacity 150, text at (240,110) with a 0.5 s fade, blue indicator below at (240,20) (arrow if there are more pages, square on the last). A tap while the text appears shows it in full; with the full text it moves to the next (`FL_Dialog_Next`) or ends (`OOT_Dialogue_Done`, which is not in the IPA) and calls `endCall` (`tut1`) and the trigger's group. It swallows all touches; the world keeps running (only the controls are deactivated). It replaces the improvised 3 s notice. Tested in Level001 with the Heart of Fire: You picked up the Heart of Fire! with Heart of Fire! in green, and closing with a tap.
- **Approximate / pending:** the exact position of the bar and the font (`bigFont` except chat), the width (400), the arrow's movement, and `GameManager::showItemTut` (window `tutorial_item.png` on closing the shop) and the popup that `tut1` fires (`TETutorialPopup`): not implemented. The `TriggerDialog`s placed in the world (chat action button) neither; none exists in the current levels.

# Milestone 18 (2026-11-15): tutorials and usable objects

Code: `LevelScene` (`showTutorial`, `useQuickItem`, quick slot in the HUD, `TimeWarp`), `Triggers` (`TETutorialPopup`), `Items` (`Progress::quickSlots`, `itemTutShown`), `Shop` (usable / consumable), `Controls::itemCenter`.

- **Tutorial window (`TutorialPopup`, verified in the binary):** black layer of opacity 150, image in the center, close button (`Button_Exit`) at the upper-left corner of the image (−190, height/2 − 35 from the center), appears with scale 0.1 → 1 and elastic bounce (`FLAlertLayer::show`). On closing, `TETutorialPopup::doFinishCall` calls its group (`spawnGroupID`). The controls are deactivated while it is open; the world keeps running.
- **Level001 chain verified on the phone:** the Heart of Fire dialogue ends in `tut1` → Touch the screen to switch Stance (`tutorial_switch`, which already confirms the free-touch stance change) → `tut2` → attack with the opposite element (`tutorial_stance`) → `tut3` → (`tutorial_attack`) → `itemG2`. Level002 has three others (`tutorial_sword`, `tutorial_movable01/02`) with the same logic, not traversed.
- **`showItemTut`:** on closing the shop for the first time `tutorial_item` appears (Tap the button to use! Hold down to select other items!). That it comes out the first time is an assumption: the binary only reads the flag `showItemTutorial_` and where it is set to true was not found.
- **Usable objects (`ItemManager`, verified):** a new usable (`kItemHealthPotion`, `kItemTimeWarp`, `kItemElementalBomb`) goes to the first free slot (3 at most) and the first one is the active one; tapping the quick slot uses it (`ControlLayer::releasedItemTouch:` → `activateItem`); `canUseItem:` prevents spending the potion at full health; consumables spend one unit. **Effects:** potion = full health; `kItemTimeWarp` = the world at half speed for 8 s (the player not) with a lightning flash; elemental bomb = 2 damage to enemies less than 200 away and a color wave. It also resolves `ItemManager::getRankForItem:` (rank 1 by default), so the shop's fixed rank was correct.
- **Verified on the phone:** buying a potion in Level003's shop puts it in the slot with its number; using it at 4/12 health leaves it at 12/12; using the TimeWarp (ends at 8 s); the bomb defeats a nearby FireImp; six levels without a crash.
- **Approximate:** icon and number of the slot (the original uses `FLItemButton`), the bomb uses a 200 square instead of a circle, the slowed time also affects the player's projectiles (in the original they are immune), and the 8 s (the original does it with an action affected by the slowed time itself, it could be double).
- **Pending:** holding the slot opens `ItemSelectLayer` (choose and reorder the three slots with pages); wings, boots and bags have no effect in the 1.9c binary (`itemSpecificEvent:` only handles Fire, melee, melee3 and heart pieces); `TriggerTutorial` (Level002's text guide) and the dialogues with action button.

# Milestone 19 (2026-11-15): pause with inventory and volumes

- The pause shows the objects owned (icon + quantity); tapping a usable makes it the active one in the quick slots (yellow mark = active, gray = other slots). Two sliders "BG Music Volume: N%" and "Effects Volume: N%" (5% steps, saved in `fl_musvol` / `fl_sfxvol`, applied to music, effects and loops). Play/Replay on top. All in English.
- Verified on the POCO M5s (screenshot `personal/level_shots/pausa_inv.png`, logs `PAUSA objeto activo` - "PAUSE active object", no crash). The sliders and the layout are assumptions (the `PauseLayer` RE was not redone). No «Quit Game» (there is no menu yet). The two empty slots with «1»/«2» are old ids from earlier tests (unknown ids → empty, like the original).
- Tool note: launching `build_debug.ps1` with a pipe to `grep` hangs the task (the Gradle daemon holds the pipe); redirect to a file.

> **Correction (2026-11-19, Milestone 20):** the Milestone 19 pause is a simplified version. The real 1.9c pause (Items/Character/Quests tabs, `ItemSelectLayer` with 3 slots, paged strip, `OptionsLayer` for volumes, menu/Quit button) is documented and verified in the Milestone 20 analysis (section A); pending a rewrite.

# Milestone 21 (2026-11-19): faithful 1.9c pause (replaces the Milestone 19 pause)

Requested feature: «Faithful pause». Implemented according to the Milestone 20 analysis (section A). New code: `game/src/PauseMenu.{h,cpp}` (class `fl::PauseMenu`), integrated in `LevelScene::openPause/closePause`; `Progress` keeps empty slots (`""`, saved as `a,,b`) and `activeSlot()`.

- **What it does:** black layer alpha 200; `interface_bg`; Items/Character/Quests tabs (only Items has content; sound `PauseMenu_Tab`); buttons `Play_Btn` (resume), `Replay_Btn` (notice «Restart Level»/«Restart the level?», Cancel/Yes), `Menu_Btn` (notice «Quit Game»/«Quit and return to the menu?»), `Sound_Btn` (opens the volumes window) and the «UI» toggle (hides/shows controls and HUD). **Items tab:** 3 slots (`interface_item_slot`, the backpack silhouette comes in the frame itself), `interface_item_bar` strip with arrows, pages of 5, counter `count_num_N` / `count_num_9plus`, description box with «title» in green (1.9c has no descriptions), tap = describe, tap again = equip in the first free slot, drag >10 px (icon ×1.26) = move/swap/remove. Equipped objects dimmed in the strip.
- **Volumes window:** two sliders (groove + thumb, ±100, 0–100%), labels «BG Music Volume: N%» / «Effects Volume: N%», close button; saves on release and on close.
- **Verified on the POCO M5s** (screenshots `personal/level_shots/pausa_fiel_{1,2,3,opciones}.png`, logs `PAUSA …`): look very close to reference screenshot 3 (slots, strip, 9+, dimming, box, buttons, «UI»); selection and description; equip by double tap (slot 1 and 2); switching tabs 2/3/1; volumes window with correct sliders after normalizing their scale; «UI» hides/shows; Cancel of both notices; Play; Replay→Yes restarts the level; Menu→Yes closes the application without a crash (process ends cleanly, no FATAL).
- **NOT verified:** drag and drop with a finger (the bot only knows how to tap; the drag logic is written according to `ItemSelectLayer`), sliding the volumes with a finger, the HUD fan, the real behavior of `resetToStart` (Replay still reloads the scene and erases the checkpoint).
- **Assumptions (measured or chosen):** positions measured on screenshot 3 (±3 px): panel y=172, tabs y=283, slots y=248 (x=center±140 verified), bar y=176 (arrows ±187 verified), objects x=120+60·i, page dot y=141, box y=103, buttons y=32 (x=131/243/357), sound (38,24) at scale 0.5, «UI» (450,26) with bold Arial; dimming gray 110; page animation 0.35 s; background of the volumes window (black alpha 235) and the positions of its sliders (y=190/120) and the close button (top left) are project-chosen. Quitting the game = closing the application (there is no main menu).
- **Testing:** `debug.fl.noslot 1` avoids automatic slot assignment in `debug.fl.give` (to test equipping). Bot: T1 play, T2 replay, T3 menu, T4 sound, T5 UI, T11/12/13 tabs, T14/15 arrows, T16 close volumes, T31..33 slots, T100+i strip object, T21/T22 notice Yes/Cancel.

# Milestone 22 (2026-11-19): HUD object fan (`ControlLayer::showItemSelectMenu`)

Requested feature: «HUD fan». Constants extracted from the disassembly (`work/ghidra/asm_fan.asm`, `decomp_ctl_r.c`, `decomp_itm_r.c`) and listed below; this closes pending item F.1 of the Milestone 20 analysis.

- **[V] Model:** the HUD's object button shows `quickSlotActive_` (active slot, `ItemManager::getQuickSlot(0)`); the 3 slots are `quickSlot1..3`. Holding the button 0.2 s (`startItemTimer`: `CCDelayTime` 0x3e4ccccd) opens the fan; when it opens the game's time goes to 0.3× (`CCScheduler::setTimeScale`) and returns to 1 on closing. Positions relative to the button: slot 1 = (−125, 0), slot 2 = (−88.39, −88.39), slot 3 = (0, −125) (`quickSlot{1,2,3}Pos_` computed in `initWithColor:`); scale of each slot 1.2× (button 0.9×). Entry: `MoveTo` 0.15 s with `EaseExponentialInOut` + `FadeIn` 0.13 s; exit: `MoveTo` + opacity to 0 in 0.3 s and `hideMe`. Sliding the finger over a slot selects it (`FLItemButton::selectItem`, scale 1.2); releasing over one (`releasedItemTouch:`) calls `ItemManager::activateQuickSlot:n`, which only makes it the active object (does not use it); a short tap inside the button uses the active object (`activateItem`).
- **Implemented:** `Controls` (0.2 s delay, finger position, release), `LevelScene::openFan/updateFan/closeFan/fanPick/fanTarget` (0.3× time, selection, activation), `Progress::activeIdx` (persisted as `actN` in the save flags). New bot letters: `H<frames>` holds the object button and `K<n>` (in the same segment, `H60+K2`) releases it over slot n.
- **Verified on the POCO M5s** (`personal/level_shots/abanico_1.png`, logs `ABANICO …` - "FAN"): the fan opens with the three slots at the computed positions (icons and quantities), the game goes to slow motion, releasing over slot 2 leaves it as active (`ABANICO activa la ranura 2: kItemElementalBomb` - "FAN activates slot 2"), and a short tap uses that object (1 left, 0 left, the slot empties and the button returns to the first with an object). Levels 1, 2, 4 and cave without a crash.
- **Assumptions/pending:** hit radius of each slot (44 px) and size of the fan icons (measured values); `releasedItemTouch:` only checks each slot's rectangle (`quickSlotNRect_`, not extracted); not tested with a real finger (only synthetic touches); the exact dimming/visual selection of `FLItemButton::selectItem` not verified; if released outside all slots nothing is done (assumption).

# Milestone 23 (2026-11-19): menus and games (title, slots, name, map, loading, end of level)

Requested feature: «Menus and games». Implements the flow of the Milestone 20 analysis (section D) with the binary's data and screenshots 6–9. New code: `game/src/Menus.{h,cpp}` (title, slots, game creation, map, loading, generic button layer and menu bot), `game/src/SaveSlot.h` (current slot, key prefix); changes in `LevelScene` (`createBackdrop`, end of level, exit to map), `Items.cpp` / `Checkpoints.cpp` (per-slot keys), `AppDelegate.cpp` (start at the title).

- **Flow implemented:** title (background = LevelCave drawn without the player, camera at (240,160) zoom 1 [verified: `MenuSceneBackground` loads a level; screenshot 6 matches], logo at (center−5, height−half−15) [verified], `logoEffect` particles, PLAY button at (center, center−75) [verified], sound `FL_StartButton`) → 3 slots (`save_btn`, character, 3 hearts, name or «New Game»; X = delete mode with `save_btn_delete` and notice «Delete Save» / «Are you sure you want to delete the saved game?» Cancel/Delete; `FL_Select`) → free slot: «Enter a username» screen with the system keyboard (`UITextField`) → map → loading (`Default.png` rotated, «Touch to continue» when finished, tap → 0.5 s fade) → level.
- **Map:** `FL_Map_World` (800×631 pt, `-hd` variant), draggable, origin bottom-left; nodes `LevelBtn1/2/3_001` (1, 2 and skull from 3) at `Start` of `mapDefinitions.plist`, dotted path `mapDot_001` (`Start→point1→point2→next Start`, appear with a staggered fade), back button → title. All levels 1–5 unlocked (screenshot 8 shows the skull node already visible and `LevelScene::init` sets `highestLevelCompleted=5`).
- **Per-slot saving:** `UserDefault` keys with prefix `s<N>_` (progress, checkpoints) and metadata `fl_slot<N>_{exists,name,highest,last}`; deleting a slot removes everything; slot 0 is the debug game (old keys, `debug.fl.scene Level00X`). The original uses `GameSave%03d.dat` (NSKeyedArchiver) + `GameManager.dat`: functional equivalent, not the same format. On completing a level: the slot's highest/last.
- **End of level (`EndLevelLayer`):** black layer alpha 200 with buttons Menu / Replay / Next (`Menu_Btn`, `Replay_Btn`, `Next_Btn`): Menu → map, Replay → loading of the same level, Next → loading of the next (does not appear after level 5). The text «Level Complete» and the positions are project-chosen; `forlornStatue.png` is not in the IPA. Quitting from the pause («Quit Game» → Yes) now returns to the map (before it closed the application).
- **Verified on the POCO M5s** (screenshots `personal/level_shots/menu_{titulo,ranuras,mapa,carga,finnivel,borrar}.png`, logs `MENU/GUARDADO/MAPA/CARGA/FIN DE NIVEL`): title; Play → slots; create game «Soy» (name injected with `debug.fl.savename`, the system keyboard opens and closes); the slot shows character, hearts and name; loading the slot → map identical to screenshot 8 (compass, node 1, skull, dotted path); node → loading → «Touch to continue» → level; end of level 1 (with `debug.fl.tp` at the exit) → Next loads Level002, Menu returns to the map; delete mode + notice + delete (the slot returns to «New Game»); pause Quit → map; levels 1, 3 and 5 live without a crash. The test game was deleted at the end.
- **NOT verified:** typing the name with the real keyboard (typing via `adb` is not possible; Android opens the keyboard full-screen in landscape and confirms with «Done» → keyboard-close event creates the game; it must be tested manually), real touches in the menus (only synthetic), dragging the map with a finger, that progress/items really separate between slots when playing (only the key prefix was checked), the real `PlayLayer::onEnd:`.
- **Assumptions:** 12-character limit for the name; positions of the name screen, the end-of-level layer and the loading text; the map has no inertia or bounce (the original uses `SWScrollView`); darkening the button when pressed; music `loop_17.mp3` in title/slots/map; slot hearts always 3 (health is not saved). No settings menu (`SettingsScene`) or Graphics screen.
- **Start:** without `debug.fl.scene` (or `menu`) the game opens the title; `debug.fl.scene Level00X` jumps straight in. Beware of `debug.fl.items none`: it ignores the progress saved in each level (it is left off on the phone). Menu tests: `debug.fl.mbot "1,31,..."` (labels: title PLAY=1; slots 31–33, back 24, X 25; notice Yes=21 / Cancel=22; map nodes 1–5, back 20; end of level Next=1 / Replay=2 / Menu=3; 0 taps the center), `debug.fl.savename <name>`.

# Milestone 24 (2026-11-19): corrections after the owner's tests (9 observations)

Labels: [V] verified in the binary, [I] inferred, [?] pending. Everything tested on the POCO M5s with the bot (`debug.fl.script`, new letters `D` / `E` = double tap of D-pad right/left and `G` = held attack).

1. **Initial gold.** `GameManager::createNewSaveInSlot:WithName:` sets `playerCoins_ = 1000` [V]; the port started at 0. Now a game without progress starts with 1000 (`Progress::load`). **Finding NOT applied:** that same function adds `kItemFireStance`, `kItemMelee` and `kItemMelee3` to the inventory and sets `highestLevelCompleted = 100` (the name «Admin» gives 40 health) [V]; it was not copied so as not to break the level 1 Heart of Fire chain (owner's decision).
2. **Level name with SoftFont.** `PlayLayer::enterPlayer:` → `showIntroText:WithColor:` [V]: `introLevelText` from `settings` with color `textRed/Green/Blue`, font `softFont.fnt` (uppercase only → `uppercaseString`, scale 0.8), centered at (width/2, ~230), appears with a 1 s fade, stays and goes away. Verified on screen («FOREST OF THE LOST»). Waits (0.5 s/1.5 s/1 s) [?] assumed.
3. **Mushrooms (`bouncy`).** `propellActor:::` = `xVel = bounceX`, `yVel = bounceY * gravityModifier`, and `position += (0, 8)` [V] (player weight 0 → no scaling). Causes found in the port: (a) the zone was the aligned box of the ROTATED drawing (larger than `Block::rect`, which only swaps width/height at 90°) and (b) it bounced when touched from any side/from below, whereas the original only bounces if `Player::collisionReact:` returns 4 (lands on top and is not jumping) [V]. Both fixed + the +8. Verified: a single bounce when falling on the mushroom at (4908,1882) (vy 15 → rises ~310 px, follows the original's physics). The IPA cannot be run to measure a reference height: [?] compare by eye.
4. **Cutscenes.** Implemented the guided camera `TriggerCameraMove` / `TriggerEventStopCameraMove` [V: `startCameraMove/finishCameraMove/skipCameraMove/getActionBasic/getActionToPos`]: the `cameraTarget` travels through the points (wait, group call, smoothed `MoveTo`); the last point gives wait, group and duration of the return; cutscene = frozen player + black bars + UI out; `fadeEnding` fades instead of returning; «Skip >>» (if not `unskippable`) fades and calls ALL the groups. Verified with Level 1's skeleton one (trigger at (2400,1592): bars, pan, the skeleton appears, fade). Assumptions [?]: height/time of the bars (40 pt, 0.5 s), fade duration (1+1 s), design of the Skip button, unlocking the player after the fade. Boss health bars: NOT reviewed in this milestone (the logic exists since Milestone 10, but it was not checked against the IPA).
5. **Pushing objects.** Reference image 2 of the Milestone 20 set is the shop's «sold out» witch, NOT a push mechanic (reviewed). The real mechanic is the `movable` blocks (`MovableBlock`, 3 in Level002 and 1 in Level005; tutorials `pushtut` / `pulltut`): own gravity (−0.5·gravity, min −7), solid on all 4 sides, the player moves them at HALF speed, and pulling = pressing attack next to the block (`lookForPullable`) and walking the opposite way (animation `Pull`) [V]. New `Movable.{h,cpp}`. «Pushing by walking against the block» is [I]: the binary reads `isPushing` but where it is activated was not seen. Verified: pushes at 1.5 px/frame and drags at 1.5 px/frame. Without `pusheffect_snow` / `movable_landing_snow` particles, nor the exact reach of `getControlRect:3` (32 pt assumed).
6. **Loading screen.** `applicationDidFinishLaunching:` runs `BootScene`; `BootLayer` shows `Default.png` rotated with the loading wheel while a thread loads the managers and does `replaceScene(MenuScene)` without transition [V]. `BootLayer` implemented with an assumed minimum of 1.5 s (in the original it depends on the thread) [?]. Verified: 1.50 s and then the title.
7. **Dash.** It was not implemented (`Player::dodge:`). Double tap on the D-pad (≤ 0.25 s, same side) → roll: velocity ±10 with the normal decay (−5%/frame), 0.4 s, 400° spin, 40-high box, animations `toRoll` / `Roll` [V]; in the air only with `kItemWings` (impulse without gravity) [V, no such object in the 5 levels → untested]; `kItemQuickBoots` (more distance + trail) not ported. Verified: ~137 px per dash on both sides. Stance change: the free tap stays active during the dash (like `pushButton:7` with `dodgeOnCooldown`).
8. **Sword.** Only the combo chaining was changed, according to `handleMeleeCombo`: pressing attack DURING hit 1 or 2 chains the next (the 3rd only with `kItemMelee3`); there is no longer a 0.25 s later window. Unchecked (pending): time stop on impact (`applyTimeWarp:forDuration:`), floating in the air after an aerial hit, camera shake on hits 2/3, damage and knockback per hit; the numerical values are in `Player::performSwingAttack` / `PlayLayer::swingAttack` and require disassembly.
9. **Fire/Ice zones.** `collisionCheckObject` calls `takeDamage(pos, (4,4), block.damage, block.dmgType)` [V] with `dmgType = getDamageTypeFromString(damageType)` (Fire 0, Ice 1, Magic 4, rest 5): the port always used physical (5). Fixed (`Traps.cpp`, `damagePoints` read from the plist). Verified in level 1 at (12451,3221): Fire stance no damage, Ice stance −1 quarter.

# Milestone 25 (2026-11-19): fireflies (`fireflyContainer`)

New `Fireflies.{h,cpp}`; `LevelDef::fireflies` now stores position, scale and `isLight`. Quantities per level [V]: L1 34, L2 113, L3 11, L4 21, L5 22, Cave 0.

- **[V] Behavior** (`Firefly::initFirefly:` / `update:` / `activateObject:` / `deactivateObject:` / `resetObject`, `PlayLayer::pickupFirefly`): sprite `smallFairy.png` (11×11, `FireflySheet`) with an overlaid `flashSprite`; invisible until its section is activated; idle it bobs up and down (looping bezier) and pulses (scale/flash); if the player enters its radius it chases, accelerating (`speedBoost`); on arrival it does `fadeAction` once → `pickup` → `chaseFinished` with `skipReset = YES` (it does not reappear on dying). `pickupFirefly`: plays `fireflyPickup.caf` and `GameManager.collectedFireflies += 1`. `ControlLayer::updateFireflies:` has an empty body in 1.9c: no on-screen counter or reward.
- **[?] Assumptions:** activation radius 70, speed/acceleration of the chase, pickup distance (≥ 14), amplitude of the bobbing, flash (scale ×4, opacity), additive blending and z (just above the player), fade duration (0.3 s). No persistence of the counter between sessions (the original saves it in `GameManager`, format not reviewed).
- **Verified on the POCO M5s** (level 1): 34 created, they start chasing when approached, picked up 1/34 and 2/34 with sound, bright points visible in screenshot (`personal/level_shots/h25_firefly_1.png`); the 6 levels open without crashes.

# Milestone 26 (2026-11-19): sword and boss health bars

**Sword** (`Player::performSwingAttack`, `PlayLayer::swingAttack`; values taken from the disassembly, `work/ghidra/asm_sw.asm`):

- [V] When the hit lands: sound `def_hit`, player time stop (`applyTimeWarp:forDuration:`) of 0.1 s at ×0.7 (hits 1, 2 and aerial) and ×0.4 (hit 3); the enemy hit also receives an `applyTimeWarp` (not ported: the port's enemies have no time scale of their own).
- [V/I] Enemy knockback (`propellActor`) according to the hit: (0,2), (1,3), (3,5) with x in the direction opposite the player; the aerial hit does not set a vector in the binary → (2,2) is kept [?]. Before, all used (2,2).
- [V] Aerial hit that lands: `isJumping = NO`, `yVel = 0` and `applyGravityModifer:forDuration:` (gravity ×0.4 for 0.2 s; argument order inferred).
- [V] Camera shake on hits 2 (0.1 s, 2) and 3 (0.1 s, 5).
- Already correct: hit delays 0.06/0.13 s, damage 1 / 2 on hit 3 and the combo chaining (Milestone 24).
- Tested on the POCO M5s against the level 3 boss: hits 1 and 2 chained, «time stop ×0.7» logged, no crashes. The feel of the braking and the aerial floating were not measured by eye.

**Boss health bars** (`ControlLayer::showBossHealthBar` / `updateBossHealthBar:` / `hideBossHealthBar`):

- [V] `bossHealthBar.png` (16×16 tile) with `textureRect (0,0,180,16)` and `GL_REPEAT`, anchor (0, 0.5), position (170, 306), z 10 of the controls layer; when shown: green (0,200,0), `scaleX` 0 → 1 with fade; when taking damage: `scaleX = health/maxHealth` and flash `CCTintTo (205,150,255) → (205,0,200)` (ends up magenta); hide: invisible and `scaleX = 1`. My earlier version was a provisional red rectangle of 140 pt.
- [V] The proportion already matched: boss rabbit health/180 (`NPCBunnyBoss`), knight health/maxHealth (`NPCKnightChampion`).
- [?] Duration of the entrance (1 s) and of each tint (0.1 s) assumed; the tile looks like a plain magenta strip on the phone (not compared with the original).
- Not reviewed: start sequences of each boss (camera, doors, music) and the phase logic of the BK knight versus the IPA.

# Milestone 27 (2026-11-19): green boss bar and boss starts

- **Bar correction** [V, disassembly]: in Milestone 26 the decompiler's `CCTintTo` arguments were misread. In `ControlLayer::showBossHealthBar` (0xa52c) the flash on taking damage is (150,255,150) (light green) and then (0,200,0) (green), 0.05 s each; the bar starts at (0,200,0) and is always green. It appears with `ScaleTo` + `FadeIn` of 0.5 s. Verified on the level 3 boss (green before and after being hit).
- **Boss starts (what was reviewed):**
  - `NPCBunnyBoss::activateObject:` [V]: on the first activation `activeAttack = 99`, `runAttackCooldown` (the first attack waits) and `showBossHealthBar`; the port already did that.
  - Rabbit's strike indicator [V]: it is the sprite `character_shadow.png` with `scaleX = 150/width`, `scaleY = 2`, not a rectangle; replaced (before: provisional red rectangle). Verified: shadow under the player when the attack begins.
  - `NPCKnightChampion` [V]: in `setupNPC:` it creates `hammerEffect` (`fireBurnEffect.plist`, relative position, offset (0,40)) attached to the weapon (piece `weapon`, tag 0 of the rig) and resets it on the first activation; the hammer burns throughout the fight. Before, the port put a flame on the ground only when striking (approximation, removed). Verified in level 5.
  - Level 4 knight [V data / tested]: it is a cinematic NPC (`cinematic = 1`, `spawnCallTriggerID = BKStart`): on passing `trigger_17` it executes `BKG` (idle animation, dialogue «You will never catch me!», waits 2 s, Goto (8613,1804), disappears). It works in the port (command logs and text bubble).
- [?] Unchecked: music/doors/camera at the start of each fight (there are no music or guided-camera triggers in levels 3 and 5; they use `cameraTrigger`, `spawnTrigger` and `TriggerEventCameraLimit`, already supported); durations of the bar's entrance; bar width on a retina screen (the original applies `scaleX = 1/contentScaleFactor`, `scaleY = contentScaleFactor`: 180×16 pt is kept); the knight's dialogue bubble looks like a semi-transparent white box (the original uses `chatFont`).

# Milestone 28 (2026-11-19): mana shards - investigation (no code changes)

- [V] In 1.9c they are dead data. Search in the binary and the dumps: `GameManager.playerManaShards_` is only set to 0 (`loadSaveNumber:`), read/written in the save file (`GameSave%03d.dat`, key `playerManaShards`) and has a getter (`playerManaShards`). There is no setter nor any code that increments, spends or shows it; `ControlLayer` only creates the gold counter (`gem_green.png`), there is no blue counter. The strings `kItemManaShard`, `gem_blue` and `manaShard` do not exist in the executable (count 0 in the binary; `kItemManaPotion` does) nor in `ShopItems.plist`.
- [V] Where the name appears: only as merchandise of the Level001 and Level002 shops (`TriggerShop`, `itemType = kItemManaShard`, price 10, `uniqueID` 0). Since the ID does not exist in `ShopItems.plist`, the original leaves it without title, without description and with price 0 (`getSetupDictForItem:` with no dictionary). The port already does exactly that (Milestone 14), so it matches.
- [I] Screenshots 1 and 3 of the Milestone 20 reference set (10-gem blue crystal in the shop; blue counter «5» under the gems) belong to an earlier version where mana shards existed; in 1.9c the system was left half-done (the sale «broke», as noted by the project owner). What they were for (mana potions?) is not in the binary [?].
- **Decision:** do not implement anything invented. Optional (on request): reproduce the earlier version's behavior (shop that sells blue crystals at 10 and a blue counter), explicitly as an addition, not from 1.9c.

# Milestone 29 (2026-11-19): dialogue bubble (`BlockTextArea` / `FLChatBubble`)

- It did apply. The text of `runDialogCommand:` is a `BlockTextArea` of the `textContainer` (`chat`, `flipBubble`, `maxWidth`, color marks). `createBubble` creates an `FLChatBubble` with the text's width/height [V]: nine pieces from `BubbleSheet` (4 × `bubbleCorner` with flips, 4 × `bubbleSide` (the lateral ones rotated ±90°), `bubbleMiddle` stretched) plus `bubbleTip` behind; the drawing is a BLACK bubble with a thin white border (checked in the texture sheet), and `flipBubble` mirrors it with `scaleX = −1` [V]. The text uses `chatFont` (`TextArea`, `<cr>` marks…) [V]. Fade 0.4 s, wait `duration`, fade-out 0.3 s [V, already there].
- Before, the port drew a semi-transparent white box with gray text in the system font and no color.
- **Now:** black bubble with border, white text in `chatFont` with «catch» in red, tip flipped toward the knight. Verified in level 4 (`personal/level_shots/h29_bubble.png`); levels 1, 2, 3 and 5 open without crashes.
- [?] Assumptions: padding around the text (16×12), position of the tip (20 pt from the edge on the side opposite the flip) and its exact anchoring; two thin light seams are visible at the top of the bubble (overlap of the border pieces, cosmetic). Texts without `chat` (floating) only carry the text in `chatFont`, without a bubble.

# Milestone 30 (2026-11-19): quick boots, enemy hit-stop and Android icons

- **Quick boots (`kItemQuickBoots`):** `Player::dodge:` multiplies the dodge speed by 1 + 0.5·rank [V] and `PlayerEffectsManager::ghostTrailRoll` creates a `GhostTrailEffect` (interval 0.03 s, fade 0.3 s, additive blending) [V; the meaning of each number is inferred from the argument order]. Rank 1 assumed (`getRankForItem:` unresolved). Verified: the dodge goes from ~137 px to ~205 px (×1.5). The trail could not be seen in a screenshot (the instant did not coincide): code not checked by eye; its bluish color is project-chosen.
- **Hit-stop of the enemy hit** [V/I]: `PlayLayer::swingAttack` calls `applyTimeWarp:forDuration:` on the enemy with the same values as the player (×0.7; ×0.4 on hit 3; 0.1 s); the enemy scales its dt and its animation. Implemented in `EnemyManager::hit` (`slowT` / `slowScale`); it does not count if the enemy is immune. It compiles and the levels open; not measured by eye.
- **Android icons:** `assets_pipeline/make_android_icons.py` (only crops and resizes `png size-for-android-win/forlorn-max-quality-icon.png`, 1254×1254 RGBA). It generates `mipmap-{mdpi…xxxhdpi}/ic_launcher.png` (48/72/96/144/192), `ic_launcher_round.png` (circular, same sizes), `ic_launcher_foreground.png` (108/162/216/324/432), `mipmap-anydpi-v26/ic_launcher.xml` and `ic_launcher_round.xml` (adaptive), `values/ic_launcher_background.xml` (`#315D80`, average of the art's edge) and `ic_launcher-playstore.png` (512). `AndroidManifest.xml` points to `@mipmap/ic_launcher` and `@mipmap/ic_launcher_round`. The foreground is NOT vector (it is rasterized art; there is no way to vectorize it without redrawing it). No monochrome layer (Android 13 themed icons): it would require a silhouette that cannot be obtained just by cropping.

# Milestone 31 (2026-11-19): dash spin regression

**Cause:** in Milestone 30, when inserting the boots' trail block, the `else if (sprite_->getRotation() != 0) setRotation(0)` of `Player::updateAnimation` ended up linked to the new `if` and executed every frame, cancelling the 400° spin (the «ball» when rolling). Fixed; in addition the boots code (multiplier and trail) is removed entirely, at the owner's request.

**Verified on the POCO M5s** (Ice element): screenshot mid-dash with the character turned into a spinning ball (`personal/level_shots/h32_dash_a.png`). Fire uses the same code and the `Fire_toRoll/Roll` frames exist; not captured.

# Milestone 32 (2026-11-19): shop audit plan (executed)

- **P1 - witch behind the front of her shop [V].** `PlayLayer::createNPC` reads `customZLayer`; if it is not empty or «0», the NPC goes to that layer with `objectZ = z(layer) + 1` instead of the NPC layer. The three witches (L1, L2, L3) carry `customZLayer = B2`; the shop front (`fol_store_front`, `sn_frostlevel_store_front`) is in B1, which is drawn above B2. The port ignored the key. Now `NpcDef.customZLayer` (`LevelData`), `EnemyManager::setLayerZ` + `build` (`Enemies`) and `LevelScene` (passes `lastIndexOfLayer_`) place the NPC at the z of the last batch of that layer and, when added afterwards, it ends up above B2 and below B1. Verified in L1 (`personal/level_shots/h33_witch_Level001.png`: the witch peeks out behind the counter); L2 and L3 done with the same fixed camera, not reviewed by eye each. No other NPC carries `customZLayer`.
- **P2 - quick boots [V].** Effect restored: dodge ×(1 + 0.5·rank) and ghost trail (every 0.03 s, additive, fade 0.3 s), only with `kItemQuickBoots` in the inventory, rank 1 assumed. Verified: from 137 px to 205 px and trail visible in screenshot (`h33_boots.png`); the ball spin is kept.
- **P3 - time potion [V/I].** On using it: player trail while it lasts (`activateGhostTrail`) and lightning flash (`weather_.flash()`); the trail is only visible if the player moves. The potion's flash and trail were not seen in a screenshot (same code as the boots').
- **P4 - tests.** «Poverty» verified (without enough gold: notice and no purchase). The potion heals to the maximum (1 heart → 3, screenshots `h33_hp_*`). Time potion used and finished in L1, L2, L3, L4 and L5. «Maxed Out» is unreachable with the data: the only object with `maxCount` (the key) is unique and sells out when bought.
- **P5 - regression.** The 5 levels and the cave open without crashes; title and loading screen correct; dash, dodge and purchases reviewed above.

# Milestone 33 (2026-11-19): level 2 «does not let you cross» and the element-switch effect

**Symptom** (video `vid/Screenrecorder-2026-11-19-16-50-01-477.mp4`): in level 2 the player stops against something invisible when trying to cross the hanging-platforms section. Analyzed frame by frame (without ffmpeg: nothing is installed; Windows' built-in video decoder, WPF `MediaPlayer`, was used).

**Cause [V]:** the hanging platform at (2573.6, 1048.7) ends in a chain piece `sn_frostlevel_chain_bottom` (6×16 solid at (2652.7, 1059)) whose top face sits 2.5 points above the platform. `CollisionWorld::moveX` treated it as a wall; the player stopped at x = 2635.7. The original (`Player::collisionReact::`) treats as ground any solid whose top face is within ≤ 10 of the feet if the player is not jumping (automatic step), and the port did not have that tolerance.

**Reproduction:** bot via adb (`android/tests/step_up_test.py`): level 2, player at (2560, 1110), `W40,R50,W40,R40,W200`. Before the fix: maximum x 2635.7 (FAILS). After: 3064.2 (PASSES).

**Fix:** `CollisionWorld::moveX(..., stepUp)` lifts the player onto the solid if the height difference is > 0 and ≤ `stepUp`; `Player` passes 10 only when not jumping (so jumps and real walls do not change). Files: `game/src/Collision.{h,cpp}`, `game/src/Player.cpp`. Permanent regression test: `android/tests/step_up_test.py` (returns 0/1; leaves the debug properties clean).

**Image 11 (element switch) [V/I]:** `Player::switchStance` in the original restarts a particle emitter of the new element (`fireParticle` / `frostParticle`) over the player, additively fades out the old sprite, turns off the outline and plays the sound. The port only played the sound. Now `LevelScene::stanceSwitchEffect` launches the particle burst of the new element and a tinted additive flash (copy of the sprite, scale ×1.12, 0.35 s fade). Verified in a phone recording (orange burst of sparks around the wizard on switching to Fire, 0.5 s). [I] the flash is an approximation (the exact old sprite→new crossfade and the original's outline were not reconstructed).

**Regression:** Level001-005 and LevelCave open and run the bot ≥14 s without crashes (empty crash buffer).

# Milestone 34 (2026-11-19): level 2's box appeared on top of the ledge (image 12)

**Symptom** (reference image `12.jpg`, no longer kept): in level 2 the movable box at (5257.9, 1084.3) appeared on top of the stone ledge, out of reach, instead of on the ground next to the sign, where it can be grabbed and pulled.

**Cause [V]:** the box (105×70) is born with a 4 px lateral overlap against a wall (solid from 5306 to 5333, block `sn_stone_wall_side`). `MovableBlock::collisionReact::` (decompiled) classifies each solid by the position of the box's CENTER: center to the left/right of the solid and below its top face = lateral collision and the box is displaced in X (`x = minX − w/2` or `maxX + w/2`); it only lands on top if the center is above the top face. The port resolved the Y axis first and landed the box on any overlapping solid: first on the wall (1138) and then on the ledge's slab (1178), +129 px.

**Fix:** `MovableBlocks::sideDepenetrate` (`game/src/Movable.cpp/.h`) applies the center rule before gravity: the box is displaced 4 px to the left (5253.9) and falls to the ground (y ≈ 1081). Log: `MOVABLES caja desplazada de lado -4.0` ("box displaced sideways").

**Verified on the POCO M5s:** screenshot with the box on the ground next to the sign (before y = 1213.7, now ≈ 1083), the player pushes it and grabs it (`MOVABLES agarra bloque 1` - "grabs block 1") and drags it to the left (5253.9 → 5026.5). The other two boxes of level 2 do not change. The 5 levels and the cave open without crashes and `step_up_test.py` still passes.

Regression test: `android/tests/movable_box_test.py` (PASSES/FAILS).

[?] It only applies to movable boxes; the player uses the same center-based classification in the original, but the port has not shown it as a problem.

# Milestone 35 (2026-11-19): level 2 combination locks (images 13 and 14)

**What it was:** `BlockCombinationLock` (2 in Level002: `RB BB` at (7243.8, 1388.9) and `RS BS` at (10547.3, 3367.6)) are stone doors (`lockDoor2`, `lockDoor`) that open by hitting the tokens in order with the correct element. The port did not have them: it drew the marker texture `door_sword_fire.png` (the vertical orange sword in image 13) and the stone door did not exist.

**Original [V]** (decompiled `BlockCombinationLock::*`, `CombinationLockImage::*`):

- `combination` is split by spaces; each word is a token (`RB` = fire circle, `BB` = ice circle, `RS` = fire sword, `BS` = ice sword), stacked vertically with `y = height/2 − i·step − 20`, `step = (height − 40·n)/max(n−1,1) + 40`; the swords are rotated −45°; each token has a light and flash of the element's color and particles `fireLockEffect` / `frostLockEffect`.
- `takeDamage:::` (damage, type, point) only looks at the active token: hit type 0/1 = fire/ice ball, 2/3 = fire/ice sword; `testKey`: succeeds if type = hit, or fire-circle with fire-sword, or ice-circle with ice-sword (the sword only accepts the sword). On hitting the last one: `activateGroupID(passGroupID)` and at 0.6 s a final flash. A failure does not reset (`resetOnFail = 0`).

**Door [V]:** the door's `moving` block (`sn_frostlevel_door_stone`, `spawnedByTrigger = 1`, `once` action of (0,169)/(0,200)) is visible and solid from the start: `MovingBlock::activateObject` does `setVisible(YES)` + `addMovableBlock` without looking at `spawnedByTrigger` (unlike `MovableBlock` / `Block`), and `BlockWithAction::runSelectiveActivation` only starts the action when the group is called. The port hid it and left it without collision until the call. **Change in `Moving.cpp`:** `moving` blocks with `spawnedByTrigger` stay visible, solid and dormant until their group (it also affects icicles and green platforms of levels 2, 3 and 5: they now hang/wait in place instead of appearing when called).

**Implemented:** `game/src/Locks.{h,cpp}` (`CombinationLocks`), fields `combination/passGroupID/failGroupID/fadeOnComplete/resetOnFail/size` in `LevelData`, and hook in `LevelScene` (sword with `meleeType()` 2/3, projectiles 0/1, reset on respawn; the unopened lock counts as a hittable object for choosing a melee strike, like `willHitEnemy`).

**Verified on the POCO M5s:** screenshots with an orange ring on top and blue below over the stone slab (like image 14), fire/ice swords rotated in the second lock; test `android/tests/lock_test.py` (PASSES): fire sword hits token 0, fire sword against the ice token fails, switch to ice and hit opens → group `lockDoor2`; later screenshots show the tokens off and the door raised. `step_up_test.py`, `movable_box_test.py` and the 5 levels + cave without crashes also pass.

**[?] / [I]:** exact durations of the blinks (0.3 s assumed, they come from unresolved VFP registers), hit box = the block's `size` (59×107), that the lock counts as a hittable object for melee (the original uses its collision registry; the exact criterion is not checked), and the opening sound `unlock004.caf` (the caller was not located). Image 14 is from an earlier version (other player art and hearts), so the proportion of the rings does not match to the pixel. Only the first lock was tested from start to finish; the second (`RS BS`) was checked visually.

# Milestone 36 (2026-11-19): clean APK (`release` variant, no debug hooks)

- `game/src/DebugProps.h`: `fl::dbgProp()` replaces `__system_property_get` throughout the game; it only reads properties with `FL_DEBUG_HOOKS`, defined only in the Debug build (`game/CMakeLists.txt`). In Release there are no `debug.fl.*` properties (scene, objects, gold, bot, teleport, camera…), no FPS/GL-call counter, nor the touch switch on the top edge.
- `android/app/build.gradle`: `release` type (`debuggable false`, no minification) signed with the local debug key only so that it can be installed. Output: `personal/apk/Forlorn-release.apk` (77 MB). Build: `android\build_debug.ps1 ':app:assembleRelease'` (the first time ~17 min; the engine is compiled entirely). The `android/tests` tests still need the Debug APK (`ForlornSpike-debug.apk`).
- **Verified:** installed on the POCO M5s; with `debug.fl.scene=Level002`, `items=all` and `gold=99999` set it starts at the title anyway (properties ignored), without an FPS counter; `dumpsys` does not show `DEBUGGABLE`. A full game was not tested with this variant. The logcat messages (tag `FLGAME`) still exist.

# Milestone 37 (2026-11-19): the lock's door "clears the way" but something blocks the passage

**Symptom** (player): on completing the combination the door goes up, but one cannot advance (both locks, circles and swords). Reproduced with the bot: after opening, the player stayed at x = 7252.9 (lock 1) and x = 10481 (lock 2).

**Cause [V]:** the jambs of each door are `solid` blocks (`sn_stone_roof` rotated ±90°, invisible to passage as walls at 7267–7298 and 10495–10526 / 10570–10602) with `lockedTo` = the door's ID (571 and 3); the lock also carries `lockedTo`. The original connects each `lockedTo` block to its parent (`BaseGameEntity::addToConnectedChildren:` / `updateChildren`: child position = parent position + offset), so jambs, decoration and rings rise with the door. The port ignored `lockedTo` on moving platforms: the door went up and the jambs stayed as fixed walls. It affected 199 blocks of level 2 (carrots, rings, solids) and other levels.

**Fix:** `MovingBlocks::attachChildren` (`Moving.cpp/.h`): the `disabled` blocks (drawing), `solid` (collision, `CollisionWorld::shiftBlockSolids`) and `BlockCombinationLock` (`CombinationLocks::setOffset`) with `lockedTo` = the ID of a `moving` move with it. The damage/trap/switch ones (fixed zone) and the `BlockSpring` / `shaky` parents are not attached.

**Verified on the POCO M5s:** with the bot, after opening each lock the player advances (lock 1 up to x = 7626, lock 2 up to x = 10750; before 7252 and 10481); screenshots with the door's entire frame (jambs, slab and swords) rising. `lock_test`, `step_up_test`, `movable_box_test` pass and the 5 levels + cave open without crashes.

**[I]/[?]:** in the original the lock block is also a solid for the player and the door slab (`disabled = 1` → type 7) does not collide (`collisionCheckObject` only treats types 0, 3, 5, 10 as ground); the port leaves the slab solid and the lock non-solid, which only changes the instant of passage. It was ruled out that the optimized (-O2) binary was the cause: with the hooks enabled the door moves the same.

# Milestone 38 (2026-11-19): the level 2 cave entrance did not teleport (fade out / in)

**Symptom** (player, screenshots 1 and 2): in level 2, after crossing the first door, on entering the cave there should be a fade to black and a reappearance in another area with a fade-in; nothing happened.

**Cause [V]:** the level carries a `teleportTrigger` (id 4861) at (7865.6, 1385.9), `isInstant = 1`, `fadeMode = 1`, `targetPosition` (5080.1, 3056.6), no `calledByEvent`. In `PlayLayer::collisionCheckObject` type `0xd` (`TeleportTrigger`) does: with `instantActivate` the player that touches it calls `PlayLayer::teleportPlayer:` (with a fade if `fadeTeleport`, otherwise immediate); with `isInstant = 0` it is registered as an action trigger. The port ignored the world's teleports entirely (`Triggers.cpp`: «they use the action button (pending)») and only executed those called by event (the two in level 1, which did work).

**Fix:** `TriggerSystem::update` fires the teleport on overlapping the player when `isInstant`; `LevelScene::teleport` already did the fade and the repositioning. The `isInstant = 0` ones (action button) remain pending (none in the levels).

**Verified on the POCO M5s:** with the bot, the player enters the zone, there is a fade and reappears at (5080, 3057) as in screenshot 2 (snowy outcrop with the golden object); the event teleports of level 1 still work. Permanent test: `android/tests/teleport_test.py` (PASSES). `lock_test`, `step_up_test`, `movable_box_test` and the 5 levels + cave without crashes.

**[?]:** the fade duration (0.5 s to black + 0.5 s in, the port's) is not checked against `fadeInOutWithDuration:::` (0.2 s and unresolved VFP register values appear in the disassembly).

# Milestone 39 (2026-11-19): the level 2 switch (screenshot 15) did not react to shots

**Symptom** (player): in level 2, next to the statue of the crossed swords, the slab with runes and a green gem (`sn_frostlevel_switch_off`, group `greenplatform1`, at (5713.2, 3053.7)) does not react when attacking.

**Cause [V]:** `kItemMelee` (the sword) is in Level002 at (10074.8, 3427.2), well after this switch, so in a normal game one does not yet have the sword and the attack is a shot (ice/fire ball). In the original `PlayLayer::collisionCheckObject` (type `0xc`) makes a projectile call `activateSwitch:` and be consumed, and `Switch::activateSwitch:` only ignores it if the block is `immuneToRanged` (this one is not) or if `reactsToType_` does not match (default 7 = any). The port only activated switches with the sword hit (`hitSwitches` from `consumeSwing`), and with the sword it did work (which is why it was seen working in the tests with `items=all`).

**Fix:** `LevelScene::hitSwitches(rect, ranged)` is also called from the projectile callback; the `immuneToRanged` ones ignore them. Log: `PROYECTIL objetivo ... resultado 1` ("PROJECTILE target ... result 1") + `INTERRUPTOR activado` ("SWITCH activated").

**Verified on the POCO M5s:** without a sword (`items=none`), an ice shot from x = 5640 activates `greenplatform1` (test `android/tests/switch_ranged_test.py`, PASSES). With a sword it still works. `lock`, `step_up`, `movable_box`, `teleport` and the 5 levels + cave without crashes.

**[?]:** `reactsToType_` (the element each switch accepts) is not interpreted: those of this level do not carry the key; the `ElementalSwitch`es (fire/ice) in the rest of the game remain unmodeled.

# Milestone 40 (2026-11-19): blocks that shake and fall (screenshot 18) and spiked wheels that roll (screenshots 16 and 17)

**Falling blocks - `shaky` [V]** (`ShakyBlock::createShakyAction:::` disassembled, `activateShaky:`, `stickyBlock:`, `disableBlock`, `sleepAndDeactivate`, `reactivateShaky`): when the player lands on top, the action starts only once: it shakes `Repeat(3)` of [`MoveBy(0.05 s, +5, 0)`, `MoveBy(0.05 s, −5, 0)`] (0.3 s) → `disableBlock` (asleep: stops being solid) → falls 300 with `EaseIn(2)` in 0.7 s → waits 0.2 s → `sleepAndDeactivate` (hidden) → waits `delay` (0 → 3 s) → `reactivateShaky` (returns to its place, solid, appears with a fade); with `dontReactivate` it does not reappear; `activateByTrigger` only starts it by a group call. Blocks with `lockedTo` = its ID travel with it. The port left them as fixed platforms. Implemented in `game/src/Shaky.{h,cpp}`. Verified: a level 2 beam (9164, 3203) starts to shake when stepped on and reappears ~4.2 s later.

**Spiked wheels - `rolling` + `BlockObjectSpawner` [V]** (`RollingBlock::initRollingBlock:`/`update:`, `BlockObjectSpawner::initObjectSpawner:`/`spawnObject`): the generator (`spawnGroupID`, `interval` 3 s / 4 s, `maxObjects` 0 = no limit) drops every interval, while its section is active, a random inactive wheel from the group `globalGroupID`, placed at its position; the wheel is a `MovableBlock` of type 4 (contact damage: `takeDamage(damage, dmgType)`, knockback (4, 4)) with its own gravity, advances `bSpeed` (−2: left) points per frame and spins with `RotateBy` one turn per circumference (inset 0.8 in `trap_wheel` / `trap_wheel_small`); if it falls below the level it resets. The port left them as visible static ornaments and without a generator. Implemented in `game/src/Rolling.{h,cpp}`. **Verified on the POCO M5s:** the generator at (13903, 3799) drops a wheel every 3 s, it rolls toward the player down the slope and does damage (no invulnerability: health 11/12 → 10/12 → 9/12 → 8/12 on each contact).

Test: `android/tests/shaky_rolling_test.py` (PASSES). `switch_ranged`, `lock`, `step_up`, `movable_box`, `teleport` and the 5 levels + cave without crashes.

**[?]:** active section of the generator (enlarged view 400×300, the original uses 200×200 sections), the sound `OOT_Boulder_Loop`, the 0.5 s fade on respawning, the exact order of the sequence (reconstructed from a disassembly with VFP registers). The wheels deactivate when moving away (>700×500 from the view). The huge spiked block in screenshot 16 is level decoration (already drawn).

## Milestone 40 (adjustment, 2026-11-19): parked wheels visible (screenshots 16, 17 and 19)

- The `rolling` wheels wait asleep in plain view at their origin: the six small wheels form a ring around the generator (13903, 3799) and, together with the tilted stone pillar, the chains and the reliefs, compose the «machine» of screenshot 16. The port hid them, so the machine appeared empty; now they are seen and, when a wheel resets (falls off the level or moves away), it returns to its place.
- **Trajectory measured on the POCO M5s** (log `RODANTES_DIAG`, Debug only): the small wheel falls from (13903, 3799) to the ledge (y ≈ 3622 at x = 13865), goes down the slope (13640 → 13534) with the center always one radius above the ground (difference 28–31 with h = 62), crosses the plateau and falls off its left edge at x ≈ 13184 (the collision geometry ends there: the next ground to the left is a higher stone ledge separated by ~75). The large wheel of the second generator (15272, 3818) follows the ground up to x ≈ 14092. Pending confirmation with the player of which exact stretch of screenshot 19 does not follow the hitboxes.
- **Comparison with the original's recording** (`vid/brave_iY8Tc8Lz81.mp4`, 35 s, without ffmpeg: Windows video decoder): the small wheel rolls at ~128 pt/s measured on screen (`bSpeed` −2 × 60 = 120 pt/s: it matches), falls from the machine, follows the slope and the plateau and falls off the plateau's left edge (in the original and in the port the collision ends at x ≈ 13184: there is no more geometry under the pit at x 12500–14500, y 2400–3450 except the large wheel's curve 1262). The large wheel passes under the stone bridge along the lower ground and follows the slope to the left, as in the port. **Visible difference NOT resolved:** the pile of blue rocks (midground `midground_mountain_*`, with parallax `relativePosition/relativeTarget`) that is seen over the slope in the original is not drawn in the port (the port places the midground without parallax).

# Milestone 41 (2026-11-19): midground parallax (`mg` elements)

**Symptom:** the pile of blue rocks seen over the wheels' slope in the original (screenshots 17 and 19, `brave` recording) did not appear in the port: the 150 `bgContainer` elements (`midground_mountain_*`, `background_large_pillar`…) were drawn in the world, without parallax and therefore out of place.

**Original [V]** (`PlayLayer::createParallax`, `createBackgroundObject:`, `getParallaxPositionFrom:Type:`, `updateCamera:` decompiled):

- there is a middle layer (`middleParallax`, z = −5; the front one `frontParallax`, z = 10, unused in the levels) outside the action layer;
- placement of each element (in that layer's coordinates), with half = (240, 160): anchor (`relativePosition = 1`) → `0.5·pos + 0.5·half`; follower (`relativeGroup = 1`) → `anchor(relativeTarget) + (pos − relativeTarget)`; with neither of the two keys it is not created;
- every frame the layer is scaled `s = 1 − 0.6·(1 − zoom)` and positioned at `half − s·(0.5·(center − half) + half)`, i.e. the screen-center point moves at half speed (the action layer uses `zoom = 1 − 0.00313·Z`, the middle one 0.6 of that effect, the front one 1.5).

**Implemented:** `LevelScene::mgLayer_` + `mgBatch()` + `updateParallax()` (called from `setCamera`), fields `relPos/relGroup/relTarget` in `BlockDef`. **Verified on the POCO M5s:** over the wheels' slope the pile of blue rocks appears as in screenshots 17/19; levels 1, 3 and 5 look fine. The beams/wheels, switch, lock, step, box and teleport tests pass and the 5 levels + cave open without crashes.

**[?]/pending:** the background image (`cave_bg_01`) remains fixed; in the original it moves at ratio 0.05 (`addBackground:OffsetY:`, `CCParallaxNode`, repeated texture). Parallax with a trigger zoom other than 1 was not tested beyond the formula.

# Milestone 42 (2026-11-19): shadows (`enableShadowMode`), final stretch of level 2 (screenshots 20–30) and lights

**Symptom:** in the rabbits' lower corridor (screenshots 21–23) the light rays looked white and overexposed and the ambience was not dark as in the original.

**Original [V]** (`PlayLayer::setupSpotlightSystem`, `FLSpotLight::initWithParent:z:`/`updateTexture`/`activateSpotlightSystemWithOpacity:Fade:`/`deactivateSpotlightSystem:`, `TriggerEventToggleShadow::runEvent`, `PlayLayer::update:`): with `settings.enableShadowMode = 1` (levels 1 and 2) a full-screen render texture is created that each frame is filled with opaque black; then the lights are drawn on it with blending `(GL_ZERO, GL_ONE_MINUS_SRC_ALPHA)`, so that each light erases darkness where its alpha is greatest. The lights are the blocks with `spriteSheet = light` (`godray_basic`, `shine_circle`; the `light` batch of `getSpriteBatchNode::` returns `FLSpotLight`'s) and the player's light (`shine_circleStrong`, scale (0.9; 1.2), at player + (0, −2)). The result is painted over the world (z 995) with `(SRC_ALPHA, ONE_MINUS_SRC_ALPHA)` and opacity `shadowAlpha` (175 by default when created). `TriggerEventToggleShadow` (`toggleON`, `fade`, `opacity`; `callOnlyOnce = NO`) turns it on with that opacity or off.

**Data:** in level 2 almost all shadow triggers turn it OFF (x = 604, 2360, 5271, 9705, 10830, 13016, 15630…); only the one at x ≈ 17282 turns it on (opacity 160, fade) and those at 16929, 17508 and 18057 turn it off again: only the rabbits' corridor is dark. In level 1 it turns on at x ≈ 6221 (160) and turns off/adjusts at 6673 (140).

**Implemented:** `game/src/Spotlight.{h,cpp}` (`RenderTexture` at double density, lights outside the scene tree visited only inside the texture), `LevelData` (`shadowMode`, `shadowOpacity`), `Triggers` (`kShadow`, `TriggerHost::shadowToggle`, 1 s cooldown), `LevelScene` (the `light` sheet blocks go to the shadow texture). It is not created in the title background.

**Verified on the POCO M5s:** corridor (17420, 2900) dark with subtle rays as in 21–23; the start of level 2 (after the trigger at x = 604) is bright; level 1 dark in a coherent way. [?] fade duration (1 s is used; the value is lost in the disassembly).

**Other fixes in this stretch:** (1) the NPCs are also registered under `globalGroupID` (`NpcDef::inGroup`): the `zombie1` rabbits finally appear; (2) non-passable `shaky` are solid (the player used to cross the pit floors); (3) `red/green/blue/opacity` are floats 0..1 (×255; before they were read as integers and everything came out 0/1); (4) light blending `(SRC_ALPHA, ONE)` for the `isLight` blocks.

**Chain of the stretch [V on the device]:** pit (`pitgroup`: shaking + unskippable cinematic camera + sinking of `shakyfloor`) → `zombie1` rabbit ambush → deaths `zombie2/3/4` → `zombiesdead` → group `icicle` (moving blocks) → switch/rune `chainplat1` (chain platform) → switch `startElevator` (2 s cutscene + 2.5 s shake + `moveElevator`).

**Fault fixed in `startElevator` → `moveElevator`:** the second guided camera (the 40 s ascent, 1787 points) ended instantly: the group call of the first one's last step replaced `camMove_` while `updateCamMove` was still using references to its `steps` (undefined behavior). Now there is a `camGen_` counter and the loop exits if the camera was replaced; in addition, a cutscene that gives way to a camera without `cinematica` returns the bars and the controls (before they stayed hidden). Measured (`CAMGUIADA_DIAG`, Debug only): the camera rises from y = 4328 to 6095 in 40 s at 44.7 pt/s, with controls visible.

**Tests:** `shaky_rolling`, `switch_ranged`, `lock`, `step_up`, `movable_box` and `teleport` PASS (`movable_box` failed once because of a cut-short startup run and passed when repeated). **Pending:** unsupported triggers (2 `MovableDespawner`, 1 `TriggerTutorial`), ice cylinders `brokenwall`, enemies of the zones `zambush2/3/4` and maps 27–30 to traverse with the player, background image with parallax 0.05.

# Milestone 43 (2026-11-20): the witch in The Behemoth's shop (level 3) was not visible

**Symptom:** the shop stall at x ≈ 1277 of level 3 appeared empty (in level 2 the witch is seen). The Witch NPC's data are identical in both levels (`customZLayer = B2`, `cinematic = 1`), the NPC was created (`BRUJA_DIAG`, Debug only) and no sheet was missing.

**Cause [V]:** the port ordered the drawing batches by the name's index (`sheet_N`). The original does not: `PlayLayer::addSpriteSheets` adds each batch with `addChild:z:getZValueForType(sheetType)` (F1 160, F2 150, F3 140, F4 130, P1 120, NPC 90, B1 50, B2 40, B3 30, B4 20). In level 3 the `sheetContainer` carries out-of-order batches (`sheet_10` = B2, `sheet_11` = B4 `FrostLevel_Sheet01`, `sheet_8` = F3, `sheet_9` = F2): the shop's background (`sn_frostlevel_store_back`, B4, sheet `FrostLevel_Sheet01`) fell in batch 11, above the witch (B2, z of batch 10), and covered her. The other levels have their batches in order and do not change.

**Fix:** `LevelScene.cpp`: `batchZ()` = base by layer type × 100 + index (the index only breaks ties within the layer; the original uses the dictionary's enumeration order). The weather layer goes to 12200 (P1 + 2: between NPC and F4). The witch ends up in front of the background (B4) and behind the shop front (B1), as in the original.

**Verified on the POCO M5s:** level 3 (1180, 1540): the witch with her broom is seen behind the counter; level 1 unchanged and without crashes. Clean APK rebuilt and installed (`personal/apk/Forlorn-release.apk`).

# Milestone 44 (2026-11-20): the character's shadow (`Player::updateShadow`)

**Symptom:** the port did not draw the shadow the character casts on the ground (not to be confused with the screen shadow system of Milestone 42).

**Original [V]** (`Player::init`, `Player::updateShadow` disassembled; the VFP constants come from the assembler, the decompiler loses the arguments): `shadowTest = spriteWithFile:"character_shadow.png"` (55×11 pt; `-hd` variant 110×23), opacity 130 (0x82), scale 1, added to the action layer with z 99 (just below the player, z 100). Each frame of `Player::update:` (after `playerDeath`):

- on ground and `yVelocity > −1`: visible, opacity 130, scale = the player's, position (player's x, center − height/2 − 1) = under the feet;
- otherwise (in the air or falling fast): the player's box is lowered in steps of 50·scale while the amount lowered < 125·scale (3 steps: 50, 100, 150) and `willCollide:` is called with that box; without a collision the shadow is HIDDEN; with a collision it is placed at (x, `max(lastBlockYCollision, lastYCollision)` − 1) and, with d = distance from the feet to the shadow, f = 1 − d·scale/125: opacity = `max(0, int(130·f))`, scale = scale·`max(0.4; 0.4 + 0.6·f)`.

**Implemented:** `LevelScene::updatePlayerShadow()` (`playerShadow_`, z = player's z − 1; not created in the title background). Detection and surface with `CollisionWorld::surfaceBelow` (highest surface under the feet up to 150). [?] the shadow is hidden with the player dead or when the level ends; the surface is taken from the player's column and not from the collision of the whole box.

**Verified on the POCO M5s** (log `SOMBRA_JUGADOR_DIAG` - "PLAYER_SHADOW_DIAG", Debug only): on ground (560, 2437): shadow at (560, 2396), opacity 130, scale 1; in the jump: opacity 34 → 82 → 48 and scale 0.56 → 0.78 → 0.62 depending on the height; when falling from (560, 2940) the shadow is hidden until it is < 150 from the ground. In screenshots the dark ellipse under the character in the air is visible. When the ground is a front layer (`F2`, e.g. `snowground_broken`) the shadow is covered by it, just as in the original (z 99 < 150).

Clean APK rebuilt and installed.

# Milestone 45 (2026-11-20): APK for 32-bit phones (armv7l) and performance on a modest GPU

**Test device:** Moto G4 Play (harpia), Android 7.1.1 (SDK 25), kernel `armv7l`, Snapdragon 410 (32-bit Cortex-A53, Adreno 306), 2 GB RAM, 1280×720 screen.

**Build:** `abiFilters 'arm64-v8a', 'armeabi-v7a'` (the engine ships its external libraries for both; NEON active, the phone advertises it). The APK carries `lib/arm64-v8a` and `lib/armeabi-v7a`. `android/app/build.gradle`: `applicationIdSuffix` and label configurable (`-PflIdSuffix`, `-PflLabel`, or the `ORG_GRADLE_PROJECT_*` variables).

**Delivery:** `personal/apk/Forlorn-compat-release.apk` (package `org.fl.spike.compat`, name «Forlorn (compat)», 80 MB; ignores the debug properties, checked). The two earlier APKs (`Forlorn-release.apk`, `ForlornSpike-debug.apk`) are not modified.

**It works:** it starts, the title and the five levels load without crashes; memory ≈ 107 MB in level 2; the six regression tests pass on that phone (`movable_box_test.py` now identifies the box by its initial position: the index changes between runs).

**Performance (only with an optimized build! the debug one runs unoptimized and misleads):** before, level 2 ≈ 30 FPS in the dense area. It was not the GPU: lowering the resolution (0.75 / 0.6, `FlGLSurfaceView`) gave no reliable improvement (20–38 FPS with no pattern) → the automatic scale is always 1 (`setprop debug.fl.rscale` remains as a manual adjustment). It was the CPU: the traversal of ≈ 3900 sprites per frame. `CullSprite` was added (view culling of the static `disabled` decoration without group or coupling; the original used `enableBoundsCheckWithRect:` per batch). **Result:** level 2 dense area 30 → ≈ 50 FPS, dark corridor 30 → ≈ 52, level 2 start and level 1: 60.

**[?] Unverified:** a long game by hand on that phone (only bot and screenshots); the rest of the 32-bit phones (other GPUs); x86 / x86_64 are not compiled.

---

# Discarded alternative: PC version (keyboard and mouse)

Date: 2026-11-20. Status: the PC version with keyboard and mouse was evaluated and discarded, for the reasons below.

## Reason

- Porting is not the hard part. The hard part is muscle memory and long-term comfort: a platformer designed for touch controls (D-pad + jump, attack and object buttons) is coordinated worse with keyboard and mouse than with the original touch layout. For that reason the effort was not considered worthwhile.

## Technical analysis done before discarding it

- **Reusable as is:** all the game logic, the level data and the assets.
- **Adaptation needed (estimated at a few hours with a compiler available):** logging (`android/log.h` in ~20 files), debug properties (`sys/system_properties.h`), the pak reader (`FlPak` inherits from Android's asset reader), save paths, controls (keyboard/gamepad), window and full screen, audio on Windows, packaging.
- **Main blocker:** the cocos2d-x 4.0 engine ships its Windows libraries in MSVC format (static `glfw3.lib`, `libpng.lib`, `freetype.lib`, `uv_a.lib`) and the development PC has no Visual C++. Two paths: (1) install the Visual Studio build tools (several GB); (2) try GNU Octave's MinGW (nothing to install, but it lacks GLFW, GLEW and OpenAL, and mixing static MSVC libraries usually fails).
- **Compiler-independent risks:** design of keyboard/gamepad controls and small differences in desktop OpenGL (screen shadows, translucent backgrounds).

## Closest alternative, if it is resumed

- A gamepad would reproduce the touch way of playing better than keyboard and mouse: the on-screen D-pad would map to the stick/D-pad and the three buttons to A/B/X.
- Decide the control scheme before touching the engine, and test the comfort with long play sessions, not only with the automated test bot.
