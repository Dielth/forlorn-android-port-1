cmake_minimum_required(VERSION 3.6)

set(APP_NAME ForlornSpike)   # nombre de la .so; debe coincidir con android.app.lib_name del manifiesto
project(${APP_NAME})

set(COCOS2DX_ROOT_PATH ${CMAKE_CURRENT_SOURCE_DIR}/third_party/cocos2d-x)
set(CMAKE_MODULE_PATH ${COCOS2DX_ROOT_PATH}/cmake/Modules/)

include(CocosBuildSet)
add_subdirectory(${COCOS2DX_ROOT_PATH}/cocos ${ENGINE_BINARY_PATH}/cocos/core)

set(GAME_SOURCE
    src/AppDelegate.cpp
    src/SpikeScene.cpp
    src/FlPak.cpp
    src/LevelData.cpp
    src/LevelScene.cpp
    src/Collision.cpp
    src/Player.cpp
    src/Controls.cpp
    src/Particles.cpp
    src/Triggers.cpp
    src/Enemies.cpp
    src/Explorer.cpp
    src/Moving.cpp
    src/Movable.cpp
    src/Locks.cpp
    src/Shaky.cpp
    src/Rolling.cpp
    src/Spotlight.cpp
    src/Fireflies.cpp
    src/Projectiles.cpp
    src/Traps.cpp
    src/Items.cpp
    src/Shop.cpp
    src/PauseMenu.cpp
    src/Menus.cpp
    src/Audio.cpp
    src/Checkpoints.cpp
)
set(GAME_HEADER
    src/AppDelegate.h
    src/SpikeScene.h
    src/FlPak.h
    src/LevelData.h
    src/LevelScene.h
    src/Collision.h
    src/Player.h
    src/Controls.h
    src/Particles.h
    src/Triggers.h
    src/Enemies.h
    src/Explorer.h
    src/Moving.h
    src/Movable.h
    src/Locks.h
    src/Shaky.h
    src/Rolling.h
    src/Fireflies.h
    src/Projectiles.h
    src/Traps.h
    src/Items.h
    src/Shop.h
    src/Audio.h
    src/Checkpoints.h
)

if(ANDROID)
    list(APPEND GAME_SOURCE platform/android/main.cpp)
    add_library(${APP_NAME} SHARED ${GAME_HEADER} ${GAME_SOURCE})
    add_subdirectory(${COCOS2DX_ROOT_PATH}/cocos/platform/android ${ENGINE_BINARY_PATH}/cocos/platform)
    target_link_libraries(${APP_NAME} -Wl,--whole-archive cpp_android_spec -Wl,--no-whole-archive)
else()
    message(FATAL_ERROR "El spike solo cubre Android; PC es la Fase 5")
endif()

target_link_libraries(${APP_NAME} cocos2d)
target_include_directories(${APP_NAME}
    PRIVATE src
    PRIVATE ${COCOS2DX_ROOT_PATH}/cocos/audio/include/
)
setup_cocos_app_config(${APP_NAME})
# Ganchos de depuracion (propiedades debug.fl.*, bots, contador de FPS, interruptor tactil): solo en la compilacion Debug
target_compile_definitions(${APP_NAME} PRIVATE $<$<CONFIG:Debug>:FL_DEBUG_HOOKS>)
# Solo para diagnosticar fallos propios de la optimizacion: gradle -PflHooks=ON deja los ganchos tambien en Release (nunca para el APK limpio)
if(FL_FORCE_DEBUG_HOOKS)
    target_compile_definitions(${APP_NAME} PRIVATE FL_DEBUG_HOOKS)
endif()
