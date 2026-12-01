# Architecture map

Derived from the shipped build (`libForlornSpike.so`, `org.fl.spike`). Only game-specific code is listed; Cocos2d-x, Bullet, Chipmunk, Recast/Detour, FreeType, libpng, etc. are bundled third-party libraries.

## Java layer (`classes.dex`)
- `org.fl.spike.AppActivity` – launcher; extends `org.cocos2dx.lib.Cocos2dxActivity`, loads `ForlornSpike`.
- `org.cocos2dx.lib.*` – stock Cocos2d-x Android glue.
- Expansion/zip helpers and an HTTP client are stock libraries.

## Native layer (`libForlornSpike.so`, namespace `fl::`)

| Area | Classes | Role |
|---|---|---|
| Scenes | `SpikeScene`, `LevelScene`, `fl::menus`, `fl::PauseMenu` | Entry scene, main gameplay loop, HUD, menus |
| Player | `fl::Player`, `fl::Controls`, `fl::CheckpointSystem` | Movement, touch controls, checkpoints |
| Enemies / bosses | `fl::EnemyManager`, `fl::ProjectileSystem`, `EnemyDef`, `EnemyAnim` | AI, boss phases, projectiles |
| World | `fl::CollisionWorld`, `TrapSystem`, `TriggerSystem`, `MovingBlocks`, `MovableBlocks`, `RollingBlocks`, `ShakyBlocks`, `ParticleBlocks`, `CombinationLocks` | Collision, traps, triggers, puzzle blocks |
| Items / shop | `fl::ItemSystem`, `fl::ShopLayer`, `ShopEntry`, `ShopItemDef`, `buildShopEntries` | Pickups, Witch's shop, purchase flow |
| Lighting / atmosphere | `fl::Spotlight`, `fl::FireflySystem`, `fl::Weather` | Shadows and spotlights, fireflies, rain/storm |
| Data / saves | `fl::loadLevel`, `fl::Progress`, `slotCreate/Delete/Info/RecordLevel`, `fl::crc32` | Level parsing, save slots |
| Assets | `fl::PakArchive`, `fl::FlPakFileUtils` | Reads `forlorn_tex.pak` via `AAssetManager`, path normalization |
| Audio | `fl::Audio` | Music/SFX |

## Native-code size (rough, exported symbols)
`LevelScene` ≈ 76 KB · `EnemyManager` ≈ 62 KB · `PauseMenu` ≈ 18 KB · `ShopLayer` ≈ 15 KB · `TrapSystem` ≈ 15 KB · `ItemSystem` ≈ 15 KB.
