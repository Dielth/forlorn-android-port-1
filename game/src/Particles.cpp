#include "Particles.h"

#include <android/log.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>

USING_NS_CC;

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FLGAME", __VA_ARGS__)

namespace fl {

namespace {

int g_textureWarnings = 0;

std::mt19937& rng() {
    static std::mt19937 r(static_cast<unsigned>(std::chrono::steady_clock::now().time_since_epoch().count()));
    return r;
}
float rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng()); }

void ensureParticleSheet() {
    static bool done = false;
    if (done) return;
    done = true;
    auto fu = FileUtils::getInstance();
    for (const char* n : {"particleImgSheet-hd.plist", "particleImgSheet.plist"}) {
        if (fu->isFileExist(n)) { SpriteFrameCache::getInstance()->addSpriteFramesWithFile(n); return; }
    }
    LOGI("PARTICULAS aviso: no se encontro particleImgSheet.plist");
}

// Rayo: trazo quebrado por desplazamiento del punto medio (Lightning del original: desplazamiento 160, minimo 8, linea de 3 px,
// mezcla aditiva, blanco). Se desvanece y se elimina solo.
class Bolt : public Node {
public:
    static Bolt* create(const Vec2& from, const Vec2& to) {
        auto b = new (std::nothrow) Bolt();
        if (b && b->init()) {
            b->autorelease();
            b->build(from, to);
            return b;
        }
        delete b;
        return nullptr;
    }
    void update(float dt) override {
        t_ += dt;
        if (t_ >= kLife) { unscheduleUpdate(); removeFromParent(); return; }
        redraw(1.0f - t_ / kLife);
    }

private:
    static constexpr float kLife = 0.45f;
    void split(const Vec2& a, const Vec2& b, float disp) {
        if (disp < 8.0f) { pts_.push_back(b); return; }
        Vec2 d = b - a;
        const float len = std::max(1.0f, d.length());
        const Vec2 n(-d.y / len, d.x / len);
        const Vec2 m = (a + b) * 0.5f + n * rnd(-disp * 0.5f, disp * 0.5f);
        split(a, m, disp * 0.5f);
        split(m, b, disp * 0.5f);
    }
    void build(const Vec2& from, const Vec2& to) {
        pts_.push_back(from);
        split(from, to, 160.0f);
        dn_ = DrawNode::create();
        BlendFunc add = {backend::BlendFactor::SRC_ALPHA, backend::BlendFactor::ONE};
        dn_->setBlendFunc(add);
        addChild(dn_);
        redraw(1.0f);
        scheduleUpdate();
    }
    void redraw(float alpha) {
        dn_->clear();
        for (size_t i = 0; i + 1 < pts_.size(); ++i) dn_->drawSegment(pts_[i], pts_[i + 1], 1.5f, Color4F(1, 1, 1, alpha));
    }
    std::vector<Vec2> pts_;
    DrawNode* dn_ = nullptr;
    float t_ = 0;
};

}  // namespace

int particleTextureWarnings() { return g_textureWarnings; }

ParticleSystemQuad* createParticle(const std::string& plistName) {
    auto fu = FileUtils::getInstance();
    const std::string path = "particles/" + plistName;
    if (!fu->isFileExist(path)) return nullptr;
    ValueMap dict = fu->getValueMapFromFile(path);
    if (dict.empty()) return nullptr;
    ensureParticleSheet();
    std::string tex;
    auto it = dict.find("textureFileName");
    if (it != dict.end()) tex = it->second.asString();

    ParticleSystemQuad* ps = ParticleSystemQuad::create(path);   // la textura (nombre de frame) no se resuelve como archivo
    if (!ps) return nullptr;
    auto cache = SpriteFrameCache::getInstance();
    SpriteFrame* fr = cache->getSpriteFrameByName(tex);
    if (!fr) {
        ++g_textureWarnings;
        LOGI("PARTICULAS aviso: frame '%s' (de %s) no esta en particleImgSheet; se usa sun.png", tex.c_str(), plistName.c_str());
        fr = cache->getSpriteFrameByName("sun.png");
    }
    if (fr) ps->setTextureWithRect(fr->getTexture(), fr->getRect());
    return ps;
}

// ---------------------------------------------------------------- bloques 'particle'

void ParticleBlocks::build(const LevelDef& level, Node* layer) {
    for (const auto& b : level.blocks) {
        if (b.sheet != "particle") continue;
        ParticleSystemQuad* ps = createParticle(b.texture);
        if (!ps) { ++missing_; continue; }
        // ParticleBlock::particleBlockWithType:ZType:FreeMode: -> posicion "relativa" si freeMode, agrupada si no
        ps->setPositionType(b.freeMode ? ParticleSystem::PositionType::RELATIVE : ParticleSystem::PositionType::GROUPED);
        ps->setPosition(b.pos);
        ps->setRotation(b.rotation);
        if (b.customX || b.customY) {                       // setXVariance:/setYVariance: desde customVar
            Vec2 pv = ps->getPosVar();
            if (b.customX) pv.x = b.customVar.x;
            if (b.customY) pv.y = b.customVar.y;
            ps->setPosVar(pv);
        }
        if (b.hasStartColor) {                              // setStartColor: conserva el alfa
            Color4F c = ps->getStartColor();
            c.r = b.sr / 255.0f; c.g = b.sg / 255.0f; c.b = b.sb / 255.0f;
            ps->setStartColor(c);
        }
        ps->stopSystem();                                   // empieza parado; se activa al acercarse la camara
        layer->addChild(ps);
        Entry e;
        e.ps = ps; e.pos = b.pos; e.trap = b.trapControlled; e.group = b.groupID;
        entries_.push_back(e);
    }
}

void ParticleBlocks::groupCall(const std::string& group, int mode) {
    if (group.empty()) return;
    for (auto& e : entries_) {
        if (!e.trap || e.group != group) continue;
        if (mode == 0 || mode == 2) { if (!e.active) { e.active = true; e.ps->resetSystem(); } }
        else if (mode == 1 || mode == 3) { if (e.active) { e.active = false; e.ps->stopSystem(); } }
    }
}

void ParticleBlocks::update(const ViewInfo& view) {
    if (++frame_ % 12 != 1) return;                                     // ~5 veces por segundo
    const float m = 200.0f;                                             // una seccion de margen (suposicion)
    const float l = view.bottomLeft.x - m, r = view.bottomLeft.x + view.size.width + m;
    const float b = view.bottomLeft.y - m, t = view.bottomLeft.y + view.size.height + m;
    for (auto& e : entries_) {
        const bool inside = e.pos.x >= l && e.pos.x <= r && e.pos.y >= b && e.pos.y <= t;
        if (e.trap) continue;                               // los de trampa solo los activa su grupo (triggers: pendiente)
        if (inside && !e.active) { e.active = true; e.ps->resetSystem(); }
        else if (!inside && e.active) { e.active = false; e.ps->stopSystem(); }
    }
}

int ParticleBlocks::activeCount() const {
    int n = 0;
    for (const auto& e : entries_) n += e.active ? 1 : 0;
    return n;
}

// ---------------------------------------------------------------- clima

int weatherFromString(const std::string& s) {
    if (s == "snow") return kSnow;
    if (s == "windySnow") return kWindySnow;
    if (s == "gentleSnow") return kGentleSnow;
    if (s == "rain") return kRain;
    if (s == "emberRain") return kEmberRain;
    return kWeatherNone;
}

void Weather::init(Node* layer, Node* sceneRoot, const CollisionWorld* collision) {
    layer_ = layer; sceneRoot_ = sceneRoot; collision_ = collision;
}

Weather::Effect* Weather::find(int type) {
    for (auto& e : effects_) if (e->type == type) return e.get();
    return nullptr;
}
const Weather::Effect* Weather::find(int type) const {
    for (const auto& e : effects_) if (e->type == type) return e.get();
    return nullptr;
}

bool Weather::isActive(int type) const { const Effect* e = find(type); return e && e->active; }
int Weather::activeCount() const { int n = 0; for (const auto& e : effects_) n += e->active ? 1 : 0; return n; }
int Weather::particleCount() const {
    int n = 0;
    for (const auto& e : effects_) {
        for (auto* p : e->p) n += static_cast<int>(p->getParticleCount());
        for (auto* p : e->splash) n += static_cast<int>(p->getParticleCount());
    }
    return n;
}

void Weather::load(int type) {
    if (!layer_ || type <= 0 || find(type)) return;
    const char* mainName = nullptr;
    const char* secondName = nullptr;
    switch (type) {
        case kSnow: mainName = "weatherSnow"; secondName = "weatherSnowFiller"; break;
        case kGentleSnow: mainName = "gentleSnow"; secondName = "gentleSnowFiller"; break;
        case kWindySnow: mainName = "windySnow"; break;
        case kRain: mainName = "weatherRain"; secondName = "weatherRainFiller"; break;
        case kEmberRain: mainName = "weatherEmberRain"; secondName = "weatherEmberRainFiller"; break;
        default: return;
    }
    std::unique_ptr<Effect> e(new Effect());     // C++11: sin std::make_unique
    e->type = type;
    auto add = [&](const char* name, std::vector<ParticleSystemQuad*>& dst) -> bool {
        ParticleSystemQuad* ps = createParticle(std::string(name) + ".plist");
        if (!ps) return false;
        ps->setPositionType(ParticleSystem::PositionType::RELATIVE);
        ps->stopSystem();
        ps->setVisible(false);
        layer_->addChild(ps);
        dst.push_back(ps);
        return true;
    };
    if (!add(mainName, e->p)) { LOGI("CLIMA aviso: no se pudo crear %s", mainName); return; }
    if (secondName) for (int i = 0; i < 4; ++i) add(secondName, e->p);        // izquierda, derecha, arriba, abajo
    if (type == kRain) for (int i = 0; i < 30; ++i) add("raindropHit", e->splash);
    effects_.push_back(std::move(e));
    LOGI("CLIMA cargado tipo=%d emisores=%zu salpicones=%zu", type, effects_.back()->p.size(), effects_.back()->splash.size());
}

void Weather::setVisible(Effect& e, bool v) {
    e.visible = v;
    for (auto* p : e.p) p->setVisible(v);
    for (auto* p : e.splash) p->setVisible(v);
}

bool Weather::isAlive(const Effect& e) const {
    return !e.p.empty() && (e.p[0]->isActive() || e.p[0]->getParticleCount() != 0);
}

void Weather::activate(int type, bool fade, const ViewInfo& v) {
    Effect* e = find(type);
    if (!e || e->active) return;
    e->active = true;
    setVisible(*e, true);
    e->p[0]->resetSystem();
    for (size_t i = 1; i < e->p.size(); ++i) { e->p[i]->resetSystem(); e->p[i]->pauseEmissions(); }   // los rellenos los reanuda updateEffect
    for (auto* s : e->splash) s->stopSystem();
    if (!fade) quickUpdate(*e, v);
    LOGI("CLIMA activado tipo=%d fade=%d", type, fade ? 1 : 0);
}

void Weather::deactivate(int type, bool fade) {
    Effect* e = find(type);
    if (!e || !e->active) return;
    e->active = false;
    for (auto* p : e->p) p->stopSystem();
    if (!fade) setVisible(*e, false);
    LOGI("CLIMA desactivado tipo=%d fade=%d", type, fade ? 1 : 0);
}

void Weather::update(const ViewInfo& v, float dt) {
    if (!haveLast_) { last_ = v; haveLast_ = true; }
    for (auto& e : effects_) {
        if (!e->visible) continue;
        updateEffect(*e, v);
        if (!isAlive(*e)) setVisible(*e, false);            // updateWeather: oculta al terminar de desvanecerse
    }
    last_ = v;
    if (stormActive_) {
        stormTimer_ -= dt;
        if (stormTimer_ <= 0) { flash(); stormTimer_ = rnd(stormDelay_, stormDelay_ + stormVar_); }
    }
}

// Geometria de WeatherEffectFalling::updateSystem: el emisor principal va justo encima del borde superior de la vista y
// cuatro "rellenos" cubren los costados y arriba/abajo; solo emite el relleno del lado hacia el que se mueve la camara,
// para que al desplazarse ya haya particulas en la zona que aparece (las particulas son relativas al mundo).
void Weather::layoutFalling(Effect& e, const ViewInfo& v) {
    const float halfW = v.size.width * 0.5f;
    const float hp = v.size.height + 20.0f;
    const Vec2 mainPos(v.bottomLeft.x + halfW, v.bottomLeft.y + hp);
    e.p[0]->setPosition(mainPos);
    e.p[0]->setPosVar(Vec2(halfW, 0));
    if (e.p.size() < 5) return;
    e.p[1]->setPosition(Vec2(mainPos.x - halfW * 1.25f, mainPos.y - hp * 0.5f));
    e.p[1]->setPosVar(Vec2(halfW * 0.25f, hp * 0.5f));
    e.p[2]->setPosition(Vec2(mainPos.x + halfW * 1.25f, mainPos.y - hp * 0.5f));
    e.p[2]->setPosVar(Vec2(halfW * 0.25f, hp * 0.5f));
    e.p[3]->setPosition(Vec2(mainPos.x, mainPos.y + hp * 0.125f));
    e.p[3]->setPosVar(Vec2(halfW, hp * 0.125f));
    e.p[4]->setPosition(Vec2(mainPos.x, mainPos.y - hp * 1.125f));
    e.p[4]->setPosVar(Vec2(halfW, hp * 0.125f));
    if (!e.active) return;
    const bool movedRight = v.bottomLeft.x > last_.bottomLeft.x;
    const bool movedUp = v.bottomLeft.y > last_.bottomLeft.y;
    e.p[movedRight ? 1 : 2]->pauseEmissions();
    e.p[movedRight ? 2 : 1]->resumeEmissions();
    e.p[movedUp ? 4 : 3]->pauseEmissions();
    e.p[movedUp ? 3 : 4]->resumeEmissions();
}

void Weather::updateEffect(Effect& e, const ViewInfo& v) {
    if (e.type == kWindySnow) {                               // WeatherEffectSide: un emisor en el borde derecho
        const float hp = v.size.height + 20.0f;
        e.p[0]->setPosition(Vec2(v.bottomLeft.x + v.size.width + 10.0f, v.bottomLeft.y + hp * 0.5f));
        e.p[0]->setPosVar(Vec2(0, hp / 1.5f));
        return;
    }
    layoutFalling(e, v);
    if (e.type == kRain) updateRain(e, v);
}

void Weather::quickUpdate(Effect& e, const ViewInfo& v) {
    // al activar sin fundido el cielo ya viene lleno: se avanza el emisor principal 20 x 0.1 s (lateral: 4 s)
    if (e.type == kWindySnow) {
        const float hp = v.size.height + 20.0f;
        e.p[0]->setPosition(Vec2(v.bottomLeft.x + v.size.width + 10.0f, v.bottomLeft.y + hp * 0.5f));
        e.p[0]->setPosVar(Vec2(0, hp * 0.5f));
        e.p[0]->update(4.0f);
        return;
    }
    e.p[0]->setPosition(Vec2(v.bottomLeft.x + v.size.width * 0.5f, v.bottomLeft.y + v.size.height + 20.0f));
    for (int i = 0; i < 20; ++i) e.p[0]->update(0.1f);
}

// WeatherEffectFallingRain::updateSystem/getRandomPosition: usa un salpicadero libre (sin particulas) y lo coloca donde
// una gota caeria contra el suelo, dentro de la vista.
void Weather::updateRain(Effect& e, const ViewInfo& v) {
    if (!collision_) return;
    ParticleSystemQuad* spl = nullptr;
    for (auto* s : e.splash) if (s->getParticleCount() == 0) { spl = s; break; }
    if (!spl) return;
    const float x = rnd(v.bottomLeft.x, v.bottomLeft.x + v.size.width);
    float sy = 0;
    if (!collision_->surfaceBelow(x, v.bottomLeft.y + v.size.height + 20.0f, v.bottomLeft.y, &sy)) return;
    spl->setPosition(Vec2(x, sy));
    spl->resetSystem();
}

void Weather::startStorm(float delay, float delayVar) {
    stormDelay_ = delay; stormVar_ = delayVar;
    if (!stormActive_) {
        stormActive_ = true;
        flash();
        stormTimer_ = rnd(stormDelay_, stormDelay_ + stormVar_);
    }
}

void Weather::stopStorm() { stormActive_ = false; }

void Weather::flash() {
    if (!sceneRoot_) return;
    ++flashes_;
    const Size vs = Director::getInstance()->getVisibleSize();
    const Vec2 org = Director::getInstance()->getVisibleOrigin();
    // rayo: baja desde arriba hacia la zona media, detras de los bloques del mundo y delante del fondo (z = -9 como en el original)
    const float x0 = org.x + rnd(vs.width * 0.25f, vs.width * 0.75f);
    const Vec2 from(x0, org.y + vs.height + 10.0f);
    const Vec2 to(x0 + rnd(-60.0f, 60.0f), org.y + vs.height * rnd(0.15f, 0.5f));
    if (auto bolt = Bolt::create(from, to)) sceneRoot_->addChild(bolt, -9);
    // destello blanco aditivo (alfa 150) de ~0.1 s sobre toda la pantalla
    auto fl = LayerColor::create(Color4B(255, 255, 255, 150));
    BlendFunc add = {backend::BlendFactor::SRC_ALPHA, backend::BlendFactor::ONE};
    fl->setBlendFunc(add);
    sceneRoot_->addChild(fl, 80);
    fl->runAction(Sequence::create(DelayTime::create(0.08f + rnd(0.01f, 0.05f)), Hide::create(), DelayTime::create(0.4f), RemoveSelf::create(), nullptr));
    LOGI("CLIMA rayo #%d", flashes_);
}

}  // namespace fl
