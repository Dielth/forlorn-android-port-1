#include "AppDelegate.h"
#include "Audio.h"

#include "FlPak.h"
#include "LevelScene.h"
#include "Menus.h"
#include "SpikeScene.h"

#include <android/log.h>
#include <sys/system_properties.h>
#include "DebugProps.h"
#include <cstring>

USING_NS_CC;

static const Size kDesignSize(960, 640);   // resolucion logica sd del juego original (iPhone landscape)

void AppDelegate::initGLContextAttrs() {
    GLContextAttrs attrs = {8, 8, 8, 8, 24, 8, 0};
    GLView::setGLContextAttrs(attrs);
}

bool AppDelegate::applicationDidFinishLaunching() {
    // 1) FileUtils propio que sirve las texturas desde forlorn_tex.pak (no sueltas en el APK)
    auto fu = new fl::FlPakFileUtils();
    FileUtils::setDelegate(fu);   // libera el FileUtils anterior y toma posesion del nuevo
    fu->init();
    fu->openPak("forlorn_tex.pak");

    // 2) Director / vista. El juego original corre en 480x320 puntos (las hojas -hd son 2x); la escena de pruebas usa 960x640.
    char sceneProp[PROP_VALUE_MAX] = {0};
    fl::dbgProp("debug.fl.scene", sceneProp);
    const Size design = strcmp(sceneProp, "spike") == 0 ? kDesignSize : Size(480, 320);
    auto director = Director::getInstance();
    auto glview = director->getOpenGLView();
    if (!glview) {
        glview = GLViewImpl::create("ForlornSpike");
        director->setOpenGLView(glview);
    }
#ifdef FL_DEBUG_HOOKS
    director->setDisplayStats(true);                         // contador de FPS / llamadas GL: solo en Debug
#endif
    director->setAnimationInterval(1.0f / 60);
    glview->setDesignResolutionSize(design.width, design.height, ResolutionPolicy::SHOW_ALL);
    director->setContentScaleFactor(2.0f);   // las hojas -hd son 2x de las sd

    // 3) Escena: por defecto el nivel; `adb shell setprop debug.fl.scene spike` abre la escena de pruebas
    //    (la bateria de ciclo de vida la usa) y `debug.fl.scene LevelXXX` abre otro nivel.
    char scene[PROP_VALUE_MAX] = {0};
    fl::dbgProp("debug.fl.scene", scene);
    if (strcmp(scene, "spike") == 0) {
        director->runWithScene(SpikeScene::createScene());
    } else {
        // formato de textura por defecto del juego: RGBA4444 (el arte original ya es de 16 bits: sin perdida visible,
        // -40 % de memoria de GPU medido); `debug.fl.fmt 8888` lo fuerza a 32 bits para comparar
        char fmt[PROP_VALUE_MAX] = {0};
        fl::dbgProp("debug.fl.fmt", fmt);
        if (strcmp(fmt, "8888") != 0) Texture2D::setDefaultAlphaPixelFormat(backend::PixelFormat::RGBA4444);
        // arranque normal: titulo -> ranuras -> mapa -> carga -> nivel. `debug.fl.scene LevelXXX` salta directo a ese nivel (ranura de depuracion 0)
        const bool direct = scene[0] && strcmp(scene, "menu") != 0 && strcmp(scene, "none") != 0;
        fl::menus::startBot();
        Scene* first = direct ? LevelScene::createScene(scene) : fl::menus::bootScene();
        director->runWithScene(first ? first : SpikeScene::createScene());   // defensivo: nunca escena nula
    }
    return true;
}

void AppDelegate::applicationDidEnterBackground() {
    fl::Audio::get().onBackground();
    Director::getInstance()->stopAnimation();
    __android_log_print(ANDROID_LOG_INFO, "FLSPIKE", "lifecycle: enter background");
}

void AppDelegate::applicationWillEnterForeground() {
    Director::getInstance()->startAnimation();
    fl::Audio::get().onForeground();
    __android_log_print(ANDROID_LOG_INFO, "FLSPIKE", "lifecycle: enter foreground");
}
