#include "SpikeScene.h"

#include "FlPak.h"

#include <android/log.h>
#include <GLES2/gl2.h>
#include <sys/system_properties.h>
#include "DebugProps.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

USING_NS_CC;

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FLSPIKE", __VA_ARGS__)

namespace {

double rssMB() {
    FILE* f = fopen("/proc/self/statm", "r");
    if (!f) return -1;
    long size = 0, resident = 0;
    if (fscanf(f, "%ld %ld", &size, &resident) != 2) resident = -1;
    fclose(f);
    return resident < 0 ? -1 : resident * 4096.0 / 1048576.0;   // paginas de 4 KB
}

const char* fmtName(backend::PixelFormat f) {
    switch (f) {
        case backend::PixelFormat::RGBA8888: return "RGBA8888";
        case backend::PixelFormat::BGRA8888: return "BGRA8888";
        case backend::PixelFormat::RGBA4444: return "RGBA4444";
        case backend::PixelFormat::RGB565: return "RGB565";
        case backend::PixelFormat::A8: return "A8";
        default: return "otro";
    }
}

}  // namespace

Scene* SpikeScene::createScene() {
    auto s = new (std::nothrow) SpikeScene();
    if (s && s->init()) {
        s->autorelease();
        return s;
    }
    delete s;
    return nullptr;
}

bool SpikeScene::init() {
    if (!Scene::init()) return false;
    const Size vs = Director::getInstance()->getVisibleSize();
    addChild(LayerColor::create(Color4B(24, 26, 34, 255)));
    status_ = Label::createWithSystemFont("FLSPIKE", "sans-serif", 14);
    status_->setAnchorPoint(Vec2(0, 0));
    status_->setPosition(Vec2(6, 4));
    status_->setColor(Color3B(200, 255, 200));
    addChild(status_, 100);
    runChecks();
    (void)vs;

    // --- instrumentacion de ciclo de vida (etiqueta FLSPIKE, prefijo "LIFE") ---
    // Evento del motor cuando el contexto GL se recrea: las texturas se recargan por VolatileTextureMgr.
    auto recreatedListener = EventListenerCustom::create(EVENT_RENDERER_RECREATED, [this](EventCustom*) {
        ++recreated_;
        LOGI("LIFE RENDERER_RECREATED #%d frames=%u rss=%.1fMB", recreated_, Director::getInstance()->getTotalFrames(), rssMB());
        // un fotograma despues: las texturas ya se recargaron; informa y busca errores GL
        scheduleOnce([this](float) {
            GLenum e = glGetError();
            std::string info = Director::getInstance()->getTextureCache()->getCachedTextureInfo();
            LOGI("LIFE tras recrear #%d: glGetError=0x%x texturas_en_cache(lineas)=%d frames=%u", recreated_, (unsigned)e,
                 (int)std::count(info.begin(), info.end(), '\n'), Director::getInstance()->getTotalFrames());
        }, 0.5f, "afterRecreate");
    });
    _eventDispatcher->addEventListenerWithSceneGraphPriority(recreatedListener, this);   // se desregistra con la escena

    // Latido cada 1 s: el contador de frames demuestra si el render avanza o esta detenido
    schedule([this](float) {
        ++beat_;
        LOGI("LIFE HB #%d frames=%u rss=%.1fMB", beat_, Director::getInstance()->getTotalFrames(), rssMB());
    }, 1.0f, "heartbeat");
    return true;
}

void SpikeScene::runChecks() {
    auto fu = FileUtils::getInstance();
    auto* pfu = dynamic_cast<fl::FlPakFileUtils*>(fu);
    std::string summary;
    auto check = [&](bool ok, const char* what, const std::string& detail) {
        LOGI("CHECK %-34s %s %s", what, ok ? "OK  " : "FALLO", detail.c_str());
        if (!ok) ++failures_;
        summary += std::string(ok ? "[OK] " : "[FALLO] ") + what + "\n";
    };
    char buf[256];

    check(pfu != nullptr, "FileUtils propio instalado", "");
    check(pfu && pfu->pak().count() > 0, "pak abierto", pfu ? std::to_string(pfu->pak().count()) + " archivos" : "");

    // --- opcion de formato de textura en GPU (para medir memoria): adb shell setprop debug.fl.fmt 4444
    char prop[PROP_VALUE_MAX] = {0};
    fl::dbgProp("debug.fl.fmt", prop);
    const bool use4444 = strcmp(prop, "4444") == 0;
    if (use4444) Texture2D::setDefaultAlphaPixelFormat(backend::PixelFormat::RGBA4444);
    LOGI("INFO formato GPU solicitado: %s", use4444 ? "RGBA4444" : "RGBA8888 (defecto)");

    // --- pak == suelto (bytes identicos) para 4 archivos de tipos distintos
    const char* names[] = {"UISheet-hd.png", "UISheet-hd.plist", "ForestSheet_01-hd.png", "cloisterFont-hd.fnt"};
    for (const char* n : names) {
        Data fromPak = fu->getDataFromFile(n);                       // sirve el pak
        Data loose = fu->getDataFromFile(std::string("loose/") + n);  // asset suelto del APK
        const bool ok = !fromPak.isNull() && !loose.isNull() && fromPak.getSize() == loose.getSize() &&
                        memcmp(fromPak.getBytes(), loose.getBytes(), fromPak.getSize()) == 0;
        snprintf(buf, sizeof buf, "pak=%zd B suelto=%zd B crc=%08x", (ssize_t)fromPak.getSize(), (ssize_t)loose.getSize(),
                 fromPak.isNull() ? 0 : fl::crc32(fromPak.getBytes(), fromPak.getSize()));
        check(ok, (std::string("pak==suelto ") + n).c_str(), buf);
    }

    // --- defensivo: archivo inexistente no debe romper nada
    Data missing = fu->getDataFromFile("no_existe_xyz.png");
    check(missing.isNull(), "archivo inexistente -> Data nulo", "");

    // --- spritesheet plist + png desde el pak
    const double r0 = rssMB();
    auto cache = SpriteFrameCache::getInstance();
    cache->addSpriteFramesWithFile("UISheet-hd.plist");
    ValueMap plist = fu->getValueMapFromFile("UISheet-hd.plist");
    std::vector<std::string> frames;
    if (plist.count("frames")) {
        for (auto& kv : plist["frames"].asValueMap()) frames.push_back(kv.first);
    }
    std::sort(frames.begin(), frames.end());
    snprintf(buf, sizeof buf, "frames en plist=%zu, RSS %.1f -> %.1f MB", frames.size(), r0, rssMB());
    check(!frames.empty(), "plist UISheet-hd cargada", buf);

    int built = 0;
    const int cols = 12;
    for (size_t i = 0; i < frames.size() && built < 36; ++i) {
        if (!cache->getSpriteFrameByName(frames[i])) continue;
        auto sp = Sprite::createWithSpriteFrameName(frames[i]);
        if (!sp) continue;
        const Size sz = sp->getContentSize();
        const float s = std::min(52.0f / std::max(1.0f, sz.width), 52.0f / std::max(1.0f, sz.height));
        sp->setScale(std::min(s, 1.0f));
        sp->setPosition(Vec2(40 + (built % cols) * 76, 600 - (built / cols) * 70));
        addChild(sp);
        ++built;
    }
    check(built >= 10, "frames de UISheet dibujados", std::to_string(built));

    // --- textura NPOT y memoria, cuatro hojas HD grandes
    const char* big[] = {"ForestSheet_01-hd.png", "ForestSheet_02-hd.png", "VillageSheet01-hd.png", "FrostLevel_Sheet02-hd.png"};
    float x = 40;
    for (const char* n : big) {
        const double before = rssMB();
        Texture2D* t = Director::getInstance()->getTextureCache()->addImage(n);
        if (!t) {
            check(false, (std::string("textura ") + n).c_str(), "addImage devolvio nulo");
            continue;
        }
        const double theory = t->getPixelsWide() * (double)t->getPixelsHigh() * t->getBitsPerPixelForFormat() / 8.0 / 1048576.0;
        snprintf(buf, sizeof buf, "%dx%d %s teorico=%.1f MB, RSS %.1f -> %.1f MB", t->getPixelsWide(), t->getPixelsHigh(),
                 fmtName(t->getPixelFormat()), theory, before, rssMB());
        check(true, (std::string("textura ") + n).c_str(), buf);
        auto sp = Sprite::createWithTexture(t);
        if (sp) {
            sp->setScale(120.0f / std::max(1.0f, sp->getContentSize().height));
            sp->setAnchorPoint(Vec2(0, 0));
            sp->setPosition(Vec2(x, 40));
            addChild(sp);
            x += sp->getContentSize().width * sp->getScale() + 12;
        }
    }
    LOGI("INFO RSS tras cargar texturas: %.1f MB (formato %s)", rssMB(), use4444 ? "RGBA4444" : "RGBA8888");

    // --- fuente BMFont (fnt + png) servida desde el pak
    auto lbl = Label::createWithBMFont("cloisterFont-hd.fnt", "FORLORN SPIKE");
    check(lbl != nullptr, "BMFont cloisterFont-hd", "");
    if (lbl) {
        lbl->setPosition(Vec2(480, 330));
        lbl->setScale(0.6f);
        addChild(lbl, 10);
    }

    LOGI("RESULT %s fallos=%d", failures_ == 0 ? "TODO OK" : "HAY FALLOS", failures_);
    if (status_) status_->setString(summary + (failures_ == 0 ? "RESULT: TODO OK" : "RESULT: HAY FALLOS"));
}
