# Forlorn Android Port (unofficial)

[English](#english) · [Español](#español)

---

## English

An unofficial, fan-made Android port of **Forlorn 1.9c** (the iOS game by RobTop), written in C++ on top of cocos2d-x 4.0, so that people can play it on Android devices. All 5 levels and the cave are playable on real devices.

> Unofficial fan-made port, not affiliated with or endorsed by RobTop Games. The repository contains the port's source code, tools and documentation, but no original assets; the APKs in Releases include the original game's assets, converted for Android (see Downloads and Credits).

### Downloads
APKs are in [Releases](https://github.com/Dielth/forlorn-android-port-1/releases/tag/Android).

| Build | Included ABIs | Tested on |
|---|---|---|
| `Forlorn-compat-release.apk` | ARM 32-bit (`armeabi-v7a`) and ARM 64-bit (`arm64-v8a`) | Moto G4 Play, Android 7.1.1 (`armeabi-v7a`) |
| `Forlorn-release.apk` | ARM 64-bit (`arm64-v8a`) | POCO M5s, Android 12 (`arm64-v8a`) |

The APKs in Releases are the port's final builds: download one and play, with no conversion step needed. They include the game's original assets (textures, audio, level and animation data), converted for Android.

Both APKs require Android 5.0 or later (`minSdk 21`). Choose by the ABIs the device supports and its Android version: the release build is for devices that support `arm64-v8a`; the compat build also includes `armeabi-v7a` for devices that do not. Only the combinations in the table were tested; other devices, GPUs and Android versions are untested. The compat build installs as a separate app (`org.fl.spike.compat`).

### Table of contents

- [Downloads](#downloads)
- [Development](#development)
- [Repository layout](#repository-layout)
- [Not in this repository](#not-in-this-repository)
- [Building](#building)
- [Issues](#issues)
- [Credits](#credits)
- [Legal](#legal)

### Development
**Features and technical notes.** Several systems did not run directly on Android and had to be rebuilt: boss logic (phases, projectiles, AI states); the Witch's shop; the HUD's unfolding item menu, used for the items bought there; the light and darkness system (shadows and spotlights, most present in level 2); and the lightning flashes of level 1's storms. The old texture layout (`.pvr.ccz` tied to `.plist` atlases) was converted to `.png` + `.plist`, with the file-lookup logic adapted for it (`tools/assets_pipeline`, `FlPak`), and `.caf` audio was converted to `.ogg`.

**Reverse engineering and reimplementation.** The original iOS binary was analysed with Ghidra (Ubuntu under WSL) as a reference for behaviour, and the game logic was reimplemented in C++ for cocos2d-x. No decompiled code is published. Fidelity is not 1:1; per-system coverage is in `docs/DEV_NOTES.md`.

**Tools and process.** The C++ implementation was written with an AI coding assistant. I defined the scope, requested specific features, made the project decisions, and supplied the IPA and annotated screenshots of the original. Builds were tested on physical devices, both by hand and with automated test scripts over adb. The differences I found against the original, in play and in screenshots, were reported back and corrected.

### Repository layout
```
game/                  C++ game code (cocos2d-x 4.0) + CMakeLists
tools/assets_pipeline/ IPA -> PNG/OGG/.pak converter (runs on YOUR IPA)
tools/analysis/        Ghidra scripts and inventory helpers used for reference
docs/                  Working log and architecture map
```

### Not in this repository
The original IPA and the game's assets are not included, nor is any decompilation output. The cocos2d-x engine (MIT-licensed) and the Gradle packaging project are not included either; see Building for setup instructions. This applies to the source repository only: the APKs in Releases do include the game's assets, converted for Android (see Downloads).

### Building
Building from source is optional: the APKs in Downloads need none of this. To build the app yourself you need your own copy of Forlorn 1.9c; nothing here helps you obtain one.

1. **Engine.** Clone cocos2d-x at tag `cocos2d-x-4.0` into `game/third_party/cocos2d-x` and fetch its prebuilt third-party libraries. Apply the single local patch (FL-PATCH-01, `external/json/document.h`: make `GenericStringRef::operator=` private and undefined, the upstream RapidJSON fix needed by NDK r30 / clang 21). Details are in `docs/DEV_NOTES.md`, section "Local patches".
2. **Assets.** The published APKs already include the converted assets. To build the app yourself, generate them locally from your own IPA (needs Python 3, Pillow, numpy and ffmpeg):
   ```
   python tools/assets_pipeline/build_assets.py --ipa path/to/Forlorn_1.9c.ipa --clean
   ```
   This produces the converted PNG/OGG set and `forlorn_tex.pak`. They remain the game's original assets: running the script grants no rights over them.
3. **App.** The Gradle project that packaged the APK (`android/`) is **not included**; it was deleted during development to free disk space. What it contained, so it can be recreated:
   - AGP 8.13.x, Gradle 8.x, JDK 17, NDK r30, `abiFilters 'arm64-v8a', 'armeabi-v7a'`, `noCompress 'pak'`.
   - A module `libcocos2dx` that reuses the engine's `cocos/platform/android/java/src` (the engine's own `build.gradle` is too old for JDK 17). It needs `buildFeatures.aidl true` because of `IGameTuningService.aidl`.
   - An `app` module that builds `game/CMakeLists.txt` and ships the generated `forlorn_tex.pak`. The native library name is `ForlornSpike` (`android.app.lib_name` in the manifest must match `APP_NAME` in `CMakeLists.txt`).

The game code was built and tested on one setup (Windows, NDK r30), so expect rough edges. **This repository alone does not produce an APK yet**, because the Gradle packaging is missing; a pull request with it is welcome.

On Android 15+, if an APK you built targeting an old SDK is refused with `INSTALL_FAILED_DEPRECATED_SDK_VERSION`, install it with:
```
adb install --bypass-low-target-sdk-block your-build.apk
```
This only bypasses that specific check. The published APKs target SDK 34 and do not need it.

### Issues
Bug reports are welcome. Please include the device model, Android version and which build you used.

### Credits
All assets and IP belong to Robert Topala AKA (RobTop), Daniel Bengtsson & Niklas Dennerståhl.

### Legal
Non-commercial fan project for preservation and personal use; no permission from the rights holders is claimed. If a rights holder has a concern about the project or the APKs in Releases, open an issue to contact me. The code in `game/` and `tools/` is published by me; cocos2d-x is MIT-licensed by its authors.

---

## Español

Port **no oficial** de **Forlorn 1.9c** (el juego de iOS de RobTop) para Android, hecho por un fan en C++ sobre cocos2d-x 4.0, para que se pueda jugar en dispositivos Android. Los 5 niveles y la cueva son jugables en dispositivos reales.

> Port no oficial hecho por un fan, sin afiliación ni respaldo de RobTop Games. El repositorio contiene el código del port, herramientas y documentación, pero ningún asset original; los APK de Releases incluyen los assets originales del juego, convertidos para Android (ver Descargas y Créditos).

### Descargas
Los APK están en [Releases](https://github.com/Dielth/forlorn-android-port-1/releases/tag/Android).

| Build | ABI incluidas | Probada en |
|---|---|---|
| `Forlorn-compat-release.apk` | ARM de 32 bits (`armeabi-v7a`) y ARM de 64 bits (`arm64-v8a`) | Moto G4 Play, Android 7.1.1 (`armeabi-v7a`) |
| `Forlorn-release.apk` | ARM de 64 bits (`arm64-v8a`) | POCO M5s, Android 12 (`arm64-v8a`) |

Los APK de Releases son las builds finales del port: descarga uno y juega, sin ningún paso de conversión. Incluyen los assets originales del juego (texturas, audio, datos de niveles y animaciones), convertidos para Android.

Ambos APK requieren Android 5.0 o superior (`minSdk 21`). Elige según las ABI que soporte el dispositivo y su versión de Android: la build release es para dispositivos con `arm64-v8a`; la build compat incluye además `armeabi-v7a` para los que no lo soportan. Solo se probaron las combinaciones de la tabla; el resto de dispositivos, GPU y versiones de Android no se han probado. La build compat se instala como una app aparte (`org.fl.spike.compat`).

### Tabla de contenidos

- [Descargas](#descargas)
- [Desarrollo](#desarrollo)
- [Estructura del repositorio](#estructura-del-repositorio)
- [No incluido en este repositorio](#no-incluido-en-este-repositorio)
- [Compilación](#compilación)
- [Issues](#issues-1)
- [Créditos](#créditos)
- [Legal](#legal-1)

### Desarrollo
**Funcionalidades y notas técnicas.** Varios sistemas no corrían directamente en Android y hubo que reconstruirlos: la lógica de los jefes (fases, proyectiles, estados de IA); la tienda de la bruja; el menú desplegable de objetos del HUD, que se usa con los objetos comprados allí; el sistema de luz y oscuridad (sombras y focos, más presente en el nivel 2); y los destellos de los rayos en las tormentas del nivel 1. El sistema antiguo de texturas (`.pvr.ccz` conectado a sus `.plist`) se convirtió a `.png` + `.plist`, adaptando la lógica de búsqueda de archivos (`tools/assets_pipeline`, `FlPak`), y el audio `.caf` se convirtió a `.ogg`.

**Ingeniería inversa y reimplementación.** El binario original de iOS se analizó con Ghidra (Ubuntu sobre WSL) como referencia de comportamiento y la lógica se reimplementó en C++ para cocos2d-x. No se publica código decompilado. La fidelidad no es 1:1; la cobertura por sistema está en `docs/DEV_NOTES.md`.

**Herramientas y proceso.** La implementación en C++ se escribió con un asistente de programación de IA. Yo definí el alcance, pedí funcionalidades concretas, tomé las decisiones del proyecto y aporté el IPA y capturas anotadas del original. Las builds se probaron en dispositivos físicos, tanto a mano como con scripts de prueba automáticos por adb. Las diferencias que encontré frente al original, jugando y en capturas, se comunicaron y se corrigieron.

### Estructura del repositorio
```
game/                  Código del juego en C++ (cocos2d-x 4.0) + CMakeLists
tools/assets_pipeline/ Conversor IPA -> PNG/OGG/.pak (se ejecuta sobre TU IPA)
tools/analysis/        Scripts de Ghidra y utilidades de inventario usados como referencia
docs/                  Bitácora de trabajo y mapa de arquitectura
```

### No incluido en este repositorio
El IPA original y los assets del juego no están incluidos, ni tampoco el resultado de la descompilación. El motor cocos2d-x (licencia MIT) y el proyecto Gradle de empaquetado tampoco se incluyen; consulta la sección Compilación para ver las instrucciones de configuración. Esto se refiere solo al repositorio de código: los APK de Releases sí incluyen los assets del juego, convertidos para Android (ver Descargas).

### Compilación
Compilar desde el código es opcional: los APK de Descargas no necesitan nada de esto. Para compilar la app tú mismo necesitas tu propia copia de Forlorn 1.9c; nada aquí ayuda a conseguirla.

1. **Motor.** Clona cocos2d-x en el tag `cocos2d-x-4.0` dentro de `game/third_party/cocos2d-x` y descarga sus librerías de terceros precompiladas. Aplica el único parche local (FL-PATCH-01, `external/json/document.h`: hacer `GenericStringRef::operator=` privado y sin definir, la corrección de RapidJSON necesaria para NDK r30 / clang 21). Los detalles están en `docs/DEV_NOTES.md`, sección "Local patches".
2. **Assets.** Los APK publicados ya incluyen los assets convertidos. Para compilar la app tú mismo, genéralos en local a partir de tu propio IPA (requiere Python 3, Pillow, numpy y ffmpeg):
   ```
   python tools/assets_pipeline/build_assets.py --ipa ruta/Forlorn_1.9c.ipa --clean
   ```
   Esto genera el conjunto convertido de PNG/OGG y `forlorn_tex.pak`. Siguen siendo los assets originales del juego: ejecutar el script no concede ningún derecho sobre ellos.
3. **App.** El proyecto Gradle que empaquetó el APK (`android/`) **no está incluido**; se eliminó durante el desarrollo para liberar espacio. Lo que contenía, para poder recrearlo:
   - AGP 8.13.x, Gradle 8.x, JDK 17, NDK r30, `abiFilters 'arm64-v8a', 'armeabi-v7a'`, `noCompress 'pak'`.
   - Un módulo `libcocos2dx` que reutiliza `cocos/platform/android/java/src` del motor (el `build.gradle` del propio motor es demasiado antiguo para JDK 17). Necesita `buildFeatures.aidl true` por `IGameTuningService.aidl`.
   - Un módulo `app` que compila `game/CMakeLists.txt` e incluye el `forlorn_tex.pak` generado. La librería nativa se llama `ForlornSpike` (`android.app.lib_name` en el manifiesto debe coincidir con `APP_NAME` en `CMakeLists.txt`).

El código del juego se compiló y probó en una sola configuración (Windows, NDK r30), así que espera asperezas. **Este repositorio por sí solo todavía no genera un APK**, porque falta el empaquetado Gradle; se agradece un pull request con él.

En Android 15 o superior, si un APK que hayas compilado con un SDK antiguo es rechazado con `INSTALL_FAILED_DEPRECATED_SDK_VERSION`, instálalo con:
```
adb install --bypass-low-target-sdk-block tu-build.apk
```
Esto solo omite esa comprobación concreta. Los APK publicados usan SDK 34 y no lo necesitan.

### Issues
Se agradecen los reportes de errores. Indica el modelo del dispositivo, la versión de Android y la build que usaste.

### Créditos
Todos los assets y la propiedad intelectual pertenecen a Robert Topala AKA (RobTop), Daniel Bengtsson y Niklas Dennerståhl.

### Legal
Proyecto fan sin fines de lucro, para preservación y uso personal; no se alega el permiso de los titulares de los derechos. Si un titular tiene alguna objeción sobre el proyecto o sobre los APK de Releases, que abra un issue para contactarme. El código de `game/` y `tools/` lo publico yo; cocos2d-x tiene licencia MIT de sus autores.
