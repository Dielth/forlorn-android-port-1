#include "LevelScene.h"
#include "Explorer.h"
#include "Menus.h"
#include "PauseMenu.h"
#include "SaveSlot.h"

#include <cctype>
#include <android/log.h>
#include <sys/system_properties.h>
#include "DebugProps.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

USING_NS_CC;

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FLGAME", __VA_ARGS__)

namespace {

double rssMB() {
    FILE* f = fopen("/proc/self/statm", "r");
    if (!f) return -1;
    long size = 0, resident = 0;
    if (fscanf(f, "%ld %ld", &size, &resident) != 2) resident = -1;
    fclose(f);
    return resident < 0 ? -1 : resident * 4096.0 / 1048576.0;
}

Color4F debugColor(const std::string& type) {
    if (type == "solid") return Color4F(1.0f, 0.9f, 0.1f, 1);
    if (type == "curved") return Color4F(0.2f, 1.0f, 0.4f, 1);
    if (type == "damaging" || type == "trap") return Color4F(1.0f, 0.2f, 0.2f, 1);
    if (type == "bouncy" || type == "BlockSpring") return Color4F(1.0f, 0.3f, 1.0f, 1);
    if (type == "shaky" || type == "moving") return Color4F(0.3f, 0.7f, 1.0f, 1);
    if (type == "checkpoint") return Color4F(0.4f, 1.0f, 1.0f, 1);
    return Color4F(0.6f, 0.6f, 0.6f, 0.6f);
}

}  // namespace

// Sprite de decorado estatico con recorte por vista: fuera de la vista no se visita (el original lo hacia con enableBoundsCheckWithRect: en cada lote).
// El nivel 2 tiene ~3900 sprites en el mundo; recorrerlos todos en cada fotograma es lo que limita a los moviles lentos (Snapdragon 410: ~30 FPS).
class CullSprite : public Sprite {
public:
    static Rect s_view;                         // vista actual en coordenadas de mundo (con margen)
    static CullSprite* createWithFrame(const std::string& name) {
        auto s = new (std::nothrow) CullSprite();
        if (s && s->initWithSpriteFrameName(name)) { s->autorelease(); return s; }
        delete s;
        return nullptr;
    }
    void enableCull() { const Rect r = getBoundingBox(); box_ = Rect(r.origin.x - 4.0f, r.origin.y - 4.0f, r.size.width + 8.0f, r.size.height + 8.0f); cull_ = true; }
    void visit(Renderer* r, const Mat4& p, uint32_t f) override {
        if (cull_ && !s_view.intersectsRect(box_)) return;
        Sprite::visit(r, p, f);
    }
private:
    Rect box_;
    bool cull_ = false;
};
Rect CullSprite::s_view = Rect(-1e9f, -1e9f, 2e9f, 2e9f);

// PlayLayer::getZValueForType: (F1 160, F2 150, F3 140, F4 130, P1 120, NPC 90, B1 50, B2 40, B3 30, B4 20) [V]; el orden Z de un lote lo fija su TIPO de capa, no el indice
// del nombre (addSpriteSheets: addChild:z:getZValueForType). Aqui x100 y el indice del lote desempata dentro de la capa (el original usa el orden del diccionario).
static int layerBaseZ(const std::string& l) {
    if (l == "F1") return 16000; if (l == "F2") return 15000; if (l == "F3") return 14000; if (l == "F4") return 13000; if (l == "P1") return 12000;
    if (l == "NPC") return 9000; if (l == "B1") return 5000; if (l == "B2") return 4000; if (l == "B3") return 3000; if (l == "B4") return 2000;
    return 0;
}
static int batchZ(const fl::BatchDef& bd) { return layerBaseZ(bd.layer) + bd.index; }

bool LevelScene::backdropNext_ = false;

Scene* LevelScene::createBackdrop(const std::string& levelName) {
    backdropNext_ = true;
    Scene* s = createScene(levelName);
    backdropNext_ = false;
    return s;
}

Scene* LevelScene::createScene(const std::string& levelName) {
    auto s = new (std::nothrow) LevelScene();
    if (s && s->init(levelName)) {
        s->autorelease();
        return s;
    }
    delete s;
    return nullptr;
}

LevelScene::Sheet LevelScene::loadSheet(const std::string& name) {
    auto it = sheets_.find(name);
    if (it != sheets_.end()) return it->second;
    Sheet sh;
    auto fu = FileUtils::getInstance();
    const float csf = Director::getInstance()->getContentScaleFactor();
    // hd si existe; si la hoja solo tiene sd, se usa y se compensa la escala (como hacia el motor original)
    if (fu->isFileExist(name + "-hd.plist")) {
        sh.plist = name + "-hd.plist"; sh.comp = 1.0f;
    } else if (fu->isFileExist(name + ".plist")) {
        sh.plist = name + ".plist"; sh.comp = csf;
    }
    if (!sh.plist.empty()) {
        SpriteFrameCache::getInstance()->addSpriteFramesWithFile(sh.plist);
        sh.ok = true;
    }
    sheets_[name] = sh;
    return sh;
}

Node* LevelScene::batchNode(const std::string& layer, const std::string& sheet) {
    auto key = std::make_pair(layer, sheet);
    auto it = batches_.find(key);
    if (it != batches_.end()) return it->second;
    // no declarado en sheetContainer: se crea justo tras el ultimo lote conocido de su capa
    ++unmappedBatches_;
    auto n = Node::create();
    // las luces van encima de todo; el resto, justo tras el ultimo lote conocido de su capa
    const int z = (layer == "light") ? 5000 : (lastIndexOfLayer_.count(layer) ? lastIndexOfLayer_[layer] : 0);
    world_->addChild(n, z);
    batches_[key] = n;
    return n;
}

// Un nodo por hoja dentro de la capa de paralaje, con el orden Z del lote 'mg' de esa hoja (sheetContainer).
Node* LevelScene::mgBatch(const std::string& sheet) {
    auto it = mgBatches_.find(sheet);
    if (it != mgBatches_.end()) return it->second;
    int z = 0;
    for (const auto& bd : level_.batches) if (bd.layer == "mg" && bd.sheet == sheet) { z = bd.index; break; }
    auto n = Node::create();
    mgLayer_->addChild(n, z);
    mgBatches_[sheet] = n;
    return n;
}

// PlayLayer::updateCamera: la capa media se escala y se coloca para que el punto del mundo que hay en el centro de la pantalla se mueva a la mitad de velocidad.
//   pos = mitad - s*(0.5*(centro - mitad) + mitad), s = 1 - 0.6*(1 - zoom)   [zoom de la accion = 1 - 0.00313*Z; la capa media usa -0.6, la delantera -1.5] [V]
// Los hijos se colocan en createBackgroundObject: con getParallaxPositionFrom:Type: (ancla: 0.5*p + 0.5*mitad; seguidor: ancla(destino) + (p - destino)).
void LevelScene::updateParallax() {
    if (!mgLayer_) return;
    const Size vs = Director::getInstance()->getVisibleSize();
    const Vec2 half(vs.width / 2, vs.height / 2);
    const float s = 1.0f - 0.6f * (1.0f - zoom_);
    mgLayer_->setScale(s);
    mgLayer_->setPosition(half - (((cam_ - half) * 0.5f) + half) * s);
}

Sprite* LevelScene::makeSprite(const fl::BlockDef& b, const Sheet& sh) {
    Sprite* sp = CullSprite::createWithFrame(b.texture);
    if (!sp) { ++missingFrames_; return nullptr; }
    sp->setPosition(b.pos);
    sp->setScale(b.scale.x * sh.comp, b.scale.y * sh.comp);
    sp->setRotation(b.rotation);
    sp->setFlippedX(b.flipX);
    sp->setFlippedY(b.flipY);
    sp->setLocalZOrder(b.z);
    if (b.hasTint) {
        sp->setColor(Color3B(b.r, b.g, b.b));
        sp->setOpacity(b.opacity);
    }
    if (b.isLight) {
        // luces: mezcla aditiva con alfa de origen, setBlendFunc:(GL_SRC_ALPHA, GL_ONE) = (0x302, 1) como las hojas de efectos del original (PlayLayer::createActionLayer) [V];
        // con (ONE, ONE) la opacidad de la luz se ignoraba y los rayos de luz y brillos salian a pleno brillo
        BlendFunc add = {backend::BlendFactor::SRC_ALPHA, backend::BlendFactor::ONE};
        sp->setBlendFunc(add);
    }
    if (b.invisible) sp->setVisible(false);
    return sp;
}

bool LevelScene::init(const std::string& levelName) {
    if (!Scene::init()) return false;
    const auto t0 = std::chrono::steady_clock::now();
    const Size vs = Director::getInstance()->getVisibleSize();
    addChild(LayerColor::create(Color4B(10, 10, 14, 255)), -20);   // color base, detras de la imagen de fondo (z=-10)

    std::string err;
    if (!fl::loadLevel(levelName, level_, &err)) {
        LOGI("LEVEL FALLO cargando %s: %s", levelName.c_str(), err.c_str());
        auto l = Label::createWithSystemFont("Could not load " + levelName + ": " + err, "sans-serif", 18);
        l->setPosition(Vec2(vs.width / 2, vs.height / 2));
        addChild(l);
        return true;     // defensivo: la escena existe y muestra el error, sin crash
    }

    // fondo fijo (la imagen de fondo del nivel, sd-only, en 8888 para no degradar el degradado)
    if (!level_.bgImage.empty()) {
        const auto prev = Texture2D::getDefaultAlphaPixelFormat();
        Texture2D::setDefaultAlphaPixelFormat(backend::PixelFormat::RGBA8888);
        auto bg = Sprite::create(level_.bgImage + ".png");
        Texture2D::setDefaultAlphaPixelFormat(prev);
        if (bg) {
            const Size c = bg->getContentSize();
            bg->setScale(std::max(vs.width / c.width, vs.height / c.height));
            bg->setPosition(Vec2(vs.width / 2, vs.height / 2));
            addChild(bg, -10);
        } else {
            LOGI("LEVEL aviso: fondo %s no encontrado", level_.bgImage.c_str());
        }
    }

    mgLayer_ = Node::create();
    addChild(mgLayer_, -5);                                      // middleParallax: z = -5 (createParallax)
    world_ = Node::create();
    addChild(world_, 0);

    // un nodo por lote, con el indice del lote como orden Z (mg > B4 > B3 > B2 > B1 > NPC > F4 > F3 > F2 > F1)
    for (const auto& bd : level_.batches) {
        auto n = Node::create();
        world_->addChild(n, batchZ(bd));
        batches_[std::make_pair(bd.layer, bd.sheet)] = n;
        lastIndexOfLayer_[bd.layer] = std::max(lastIndexOfLayer_[bd.layer], batchZ(bd));
        loadSheet(bd.sheet);
    }
    for (auto& kv : sheets_) if (!kv.second.ok) ++missingSheets_;
    if (level_.shadowMode && !backdropNext_) {                                // PlayLayer::setupSpotlightSystem (settings.enableShadowMode)
        loadSheet("lightSheet");
        spot_.build(this, 50, vs);
        LOGI("SOMBRAS sistema activo=%d", spot_.enabled() ? 1 : 0);
    }

    auto place =[&](const fl::BlockDef& b) {
        if (b.sheet == "particle") return;                                   // los crea ParticleBlocks (mas abajo)
        if (b.sheet.empty()) { ++skippedNoSheet_; return; }                   // bloques sin hoja: sin dibujo asociado
        const std::string sheetName = (b.sheet == "light") ? "lightSheet" : b.sheet;
        const Sheet sh = loadSheet(sheetName);
        if (!sh.ok) { ++missingSheets_; return; }
        Sprite* sp = makeSprite(b, sh);
        if (!sp) return;
        spriteOf_[&b] = sp;
        // hoja 'light': va a la textura de sombra (getSpriteBatchNode -> spotlightLayer.lightBatchNode); sin el modo de sombras no se crea
        if (b.sheet == "light") { if (spot_.enabled()) { spot_.addLight(sp); ++sprites_; } return; }
        batchNode(b.layer, b.sheet == "light" ? "light" : b.sheet)->addChild(sp);
        // decorado puro (sin grupo, sin acoplamiento, siempre visible): se recorta por vista
        if (b.type == "disabled" && !b.spawnedByTrigger && !b.invisible && b.groupID.empty() && b.lockedTo.empty() && !b.isLight) { if (auto cs = dynamic_cast<CullSprite*>(sp)) cs->enableCull(); }
        ++sprites_;
    };
    {   // elementos 'mg' con paralaje (createBackgroundObject:): ancla -> pos' = 0.5*pos + 0.5*mitad; seguidor -> pos' = ancla(destino) + (pos - destino); sin ninguno: no se crea
        const Vec2 half(vs.width / 2, vs.height / 2);
        auto par = [&](const Vec2& p) { return p * 0.5f + half * 0.5f; };
        int made = 0, skipped = 0;
        for (const auto& b : level_.bgElements) {
            if (!b.relPos && !b.relGroup) { ++skipped; continue; }
            if (b.sheet.empty()) { ++skipped; continue; }
            const std::string sheetName = (b.sheet == "light") ? "lightSheet" : b.sheet;
            const Sheet sh = loadSheet(sheetName);
            if (!sh.ok) { ++missingSheets_; continue; }
            Sprite* sp = makeSprite(b, sh);
            if (!sp) continue;
            sp->setPosition(b.relPos ? par(b.pos) : par(b.relTarget) + (b.pos - b.relTarget));
            spriteOf_[&b] = sp;
            mgBatch(sheetName)->addChild(sp);
            ++sprites_; ++made;
        }
        LOGI("PARALAJE elementos mg=%d omitidos=%d", made, skipped);
    }
    for (const auto& b : level_.blocks) place(b);

    // ---- particulas y clima. Orden Z como PlayLayer::getZValueForType: los ParticleBlock (tipo "P2"->"B1") van justo encima de
    //      la capa B1; el clima (tipo "P1", z=120+2) entre la capa NPC (90) y F4 (130).
    {
        auto pLayer = Node::create();
        world_->addChild(pLayer, lastIndexOfLayer_.count("B1") ? lastIndexOfLayer_["B1"] : 0);
        pblocks_.build(level_, pLayer);
        auto wLayer = Node::create();
        world_->addChild(wLayer, 12200);                               // clima: tipo P1 (120) + 2, entre la capa NPC (90) y F4 (130)
        weather_.init(wLayer, this, &collision_);
        // loadWeather: con el tipo del nivel (solo lo carga; lo activan los triggers de clima)
        weather_.load(fl::weatherFromString(level_.weather));
        triggers_.build(level_, &weather_, &pblocks_, this, [this]() { return currentView(); });
    }

    // ---- colision: AABB de los bloques 'solid'/'shaky' y suelo curvo, con el tamano de textura de cada frame
    auto frameSz = [this](const fl::BlockDef& b) -> Size {
        auto fr = SpriteFrameCache::getInstance()->getSpriteFrameByName(b.texture);
        if (!fr) return Size(0, 0);
        const std::string sn = (b.sheet == "light") ? "lightSheet" : b.sheet;
        auto it = sheets_.find(sn);
        const float comp = it != sheets_.end() ? it->second.comp : 1.0f;
        const Size s = fr->getRect().size;                           // puntos (rect de textura recortado)
        return Size(s.width * b.scale.x * comp, s.height * b.scale.y * comp);
    };
    collision_.build(level_, frameSz);
    for (const auto& b : level_.blocks) {
        if (b.type != "switch") continue;
        const Size z = frameSz(b);
        if (z.width <= 0) continue;
        switches_.push_back({&b, fl::Box{b.pos.x - z.width / 2, b.pos.y - z.height / 2, b.pos.x + z.width / 2, b.pos.y + z.height / 2}, false});
    }
    // bloques que aparecen por grupo (spawnedByTrigger): ocultos y sin colision hasta que se llama a su grupo
    for (size_t i = 0; i < level_.blocks.size(); ++i) {
        const auto& b = level_.blocks[i];
        if (b.type == "moving" || b.type == "particle" || b.groupID.empty() || b.groupID == "0") continue;
        spawnGroups_[b.groupID].push_back(static_cast<int>(i));
        if (!b.spawnedByTrigger) continue;                          // los ya activos (BBlock...) solo reaccionan a 'desactivar'
        auto it = spriteOf_.find(&b);
        if (it != spriteOf_.end() && it->second) it->second->setVisible(false);
    }
    moving_.build(level_, &collision_,
                  [this](const fl::BlockDef* d) -> Sprite* { auto it = spriteOf_.find(d); return it == spriteOf_.end() ? nullptr : it->second; },
                  frameSz, [this](const std::string& g) { triggers_.callGroup(g); });
    {
        fl::MovableBlocks::Hooks mh;
        mh.spriteOf = [this](const fl::BlockDef* d) -> Sprite* { auto it = spriteOf_.find(d); return it == spriteOf_.end() ? nullptr : it->second; };
        mh.frameSize = frameSz;
        mh.sfx = [this](const std::string& n) { fl::Audio::get().effect(n, 0.8f); };
        mh.log = [](const std::string& m) { LOGI("%s", m.c_str()); };
        movables_.build(level_, &collision_, mh);
    }
    {
        fl::ShakyBlocks::Hooks sh;
        sh.spriteOf = [this](const fl::BlockDef* d) -> Sprite* { auto it = spriteOf_.find(d); return it == spriteOf_.end() ? nullptr : it->second; };
        sh.log = [](const std::string& m) { LOGI("%s", m.c_str()); };
        shaky_.build(level_, &collision_, sh);
    }
    {
        fl::RollingBlocks::Hooks rh;
        rh.spriteOf = [this](const fl::BlockDef* d) -> Sprite* { auto it = spriteOf_.find(d); return it == spriteOf_.end() ? nullptr : it->second; };
        rh.frameSize = frameSz;
        rh.damagePlayer = [this](const Vec2& from, const Vec2& kick, int dmg, int type) {
            if (player_.takeDamage(from, kick, dmg, type)) { LOGI("JUGADOR herido por rueda: salud=%d/%d", player_.health(), fl::Player::kMaxHealth); updateHearts(); }
        };
        rh.log = [](const std::string& m) { LOGI("%s", m.c_str()); };
        rolling_.build(level_, &collision_, rh);
    }
    {
        fl::CombinationLocks::Hooks lh;
        lh.spriteOf = [this](const fl::BlockDef* d) -> Sprite* { auto it = spriteOf_.find(d); return it == spriteOf_.end() ? nullptr : it->second; };
        lh.callGroup = [this](const std::string& g) { triggers_.callGroup(g); };
        lh.log = [](const std::string& m) { LOGI("%s", m.c_str()); };
        locks_.build(level_, lh);
        moving_.attachChildren(level_, lh.spriteOf, [this](const fl::BlockDef* d, const Vec2& off) { locks_.setOffset(d, off); });   // 'lockedTo': jambas, decorado y cerradura suben con su puerta
    }
    LOGI("COLLISION solidos=%zu curvas=%zu rebotes=%zu", collision_.solidCount(), collision_.curveCount(), collision_.bounceCount());

    // ---- jugador (en la capa NPC) y controles
    int playerZ = 1000;
    for (const auto& bd : level_.batches) if (bd.layer == "NPC") { playerZ = batchZ(bd); break; }
    // debug.fl.tp "x,y": coloca al jugador alli (probar triggers lejanos sin recorrer el nivel)
    {
        Vec2 start = level_.spawn;
        {   // reanudar en el ultimo punto de control guardado (GameManager kLastCheckpoint); debug.fl.tp lo anula
            bool cf = false; Vec2 cp;
            if (fl::CheckpointSystem::savedStart(level_, levelName, frameSz, fl::Player::kHeight, &cp, &cf)) { savedCp_ = true; savedCpPos_ = cp; savedCpFire_ = cf; start = cp; }
        }
        char tp[PROP_VALUE_MAX] = {0};
        float tx, ty;
        if (fl::dbgProp("debug.fl.tp", tp) > 0 && sscanf(tp, "%f,%f", &tx, &ty) == 2) { start = Vec2(tx, ty); savedCp_ = false; }
        player_.init(world_, playerZ, start);
        if (!backdropNext_) {   // Player::init: shadowTest = character_shadow.png, opacidad 130 (0x82), escala 1, z 99 en la capa de accion (justo bajo el jugador, z 100)
            for (const char* f : {"character_shadow-hd.png", "character_shadow.png"}) { if (FileUtils::getInstance()->isFileExist(f)) { playerShadow_ = Sprite::create(f); if (playerShadow_) break; } }
            if (playerShadow_) { playerShadow_->setOpacity(130); playerShadow_->setVisible(false); world_->addChild(playerShadow_, playerZ - 1); LOGI("SOMBRA_JUGADOR creada %dx%d z=%d", (int)playerShadow_->getContentSize().width, (int)playerShadow_->getContentSize().height, playerZ - 1); }
            else LOGI("SOMBRA_JUGADOR falta character_shadow.png"); }
    }
    playerReady_ = true;
    {   // audio: musica de nivel (settings.bgMusic; "0" = ninguna). debug.fl.mute 1 lo silencia todo; debug.fl.vol N = volumen de musica en %
        auto& au = fl::Audio::get();
        au.stopAll();
        char mp[PROP_VALUE_MAX] = {0};
        au.loadSettings();
        au.setMuted(fl::dbgProp("debug.fl.mute", mp) > 0 && mp[0] == '1');
        char vp[PROP_VALUE_MAX] = {0};
        if (fl::dbgProp("debug.fl.vol", vp) > 0 && vp[0] >= '0' && vp[0] <= '9') au.setMusicVolume(atoi(vp) / 100.0f);
        if (!backdropNext_) au.playMusic(level_.bgMusic, true);
    }
    controls_ = fl::Controls::create(Director::getInstance()->getVisibleSize());
    if (controls_) {
        addChild(controls_, 60);
        controls_->setIgnoreRect(Rect(190.0f, vs.height - 24.0f, 100.0f, 24.0f));    // interruptor de depuracion: no cuenta como "toque libre" (postura)
    }
    levelName_ = levelName;
    respawnPos_ = savedCp_ ? savedCpPos_ : level_.spawn;
    if (savedCp_) respawnStance_ = savedCpFire_ ? 1 : 0;
    // progreso entre niveles (oro, habilidades, objetos unicos). debug.fl.items: all (todo desbloqueado) | none (nada) | reset (borra la partida)
    progress_ = fl::Progress::load(levelName);
    {
        char ip[PROP_VALUE_MAX] = {0};
        if (fl::dbgProp("debug.fl.items", ip) > 0) {
            if (!std::strcmp(ip, "all")) { progress_.fire = progress_.melee = progress_.melee3 = true; progress_.unique.insert("kItemFireStance"); progress_.unique.insert("kItemMelee"); }
            else if (!std::strcmp(ip, "none") || !std::strcmp(ip, "reset")) {
                if (!std::strcmp(ip, "reset")) {                                   // partida nueva: borra lo guardado (el progreso se deduce otra vez del nivel)
                    UserDefault::getInstance()->setStringForKey("fl_progress_v1", "");
                    fl::CheckpointSystem::clearSaved(levelName);
                    UserDefault::getInstance()->flush();
                    progress_ = fl::Progress::load(levelName);
                    progress_.fire = progress_.melee = false; progress_.unique.clear(); progress_.coins = 0;
                } else progress_ = fl::Progress();
            }
        }
        {   // debug.fl.give "id:n,id:n": anade objetos al inventario (los usables van al hueco rapido); debug.fl.hp N: salud inicial
            char gv[PROP_VALUE_MAX] = {0};
            if (fl::dbgProp("debug.fl.give", gv) > 0 && gv[0] && std::strcmp(gv, "none") != 0) {
                std::string s = gv; size_t q = 0;
                while (q < s.size()) {
                    size_t e = s.find(',', q); if (e == std::string::npos) e = s.size();
                    const std::string ent = s.substr(q, e - q); const size_t colon = ent.rfind(':');
                    if (colon != std::string::npos) { const std::string id = ent.substr(0, colon); progress_.inventory[id] += atoi(ent.c_str() + colon + 1); char ns[PROP_VALUE_MAX] = {0}; if (!(fl::dbgProp("debug.fl.noslot", ns) > 0 && ns[0] == '1')) progress_.autoSlot(id); }   // debug.fl.noslot 1: no asigna ranuras
                    q = e + 1;
                }
            }
            char hpp[PROP_VALUE_MAX] = {0};
            if (fl::dbgProp("debug.fl.hp", hpp) > 0 && hpp[0] >= '0' && hpp[0] <= '9') player_.setHealth(atoi(hpp));
        }
        { char gp2[PROP_VALUE_MAX] = {0}; if (fl::dbgProp("debug.fl.gold", gp2) > 0 && gp2[0]) progress_.coins = atoi(gp2); }     // debug.fl.gold N: fija el oro
        fl::Player::melee3Unlocked = progress_.melee3;
        if (controls_) controls_->setStanceAvailable(progress_.fire);
        LOGI("PROGRESO oro=%d fuego=%d melee=%d melee3=%d unicos=%zu", progress_.coins, progress_.fire ? 1 : 0, progress_.melee ? 1 : 0, progress_.melee3 ? 1 : 0, progress_.unique.size());
    }
    if (savedCp_ && savedCpFire_ && progress_.fire) player_.setStance(fl::Stance::Fire);
    { char sp[PROP_VALUE_MAX] = {0}; if (fl::dbgProp("debug.fl.stance", sp) > 0 && !std::strcmp(sp, "fire")) player_.setStance(fl::Stance::Fire); }
    { char gp[PROP_VALUE_MAX] = {0}; fl::Player::godMode = fl::dbgProp("debug.fl.god", gp) > 0 && gp[0] == '1'; }
    {
        auto npcLayer = Node::create();
        world_->addChild(npcLayer, playerZ);
        if (!backdropNext_) {                                                      // luciernagas (fireflyContainer): no en el fondo del titulo
            fl::FireflySystem::Hooks fh;
            fh.sfx = [this](const std::string& n) { fl::Audio::get().effect(n, 0.8f); };
            fh.log = [](const std::string& m) { LOGI("%s", m.c_str()); };
            fireflies_.build(level_, world_, playerZ + 1, fh);
        }
        fl::EnemyManager::Hooks hk;
        hk.damagePlayer = [this](const Vec2& from, const Vec2& kick, int dmg) {
            if (player_.takeDamage(from, kick, dmg)) { LOGI("JUGADOR herido: salud=%d/%d", player_.health(), fl::Player::kMaxHealth); updateHearts(); }
        };
        hk.damagePlayerTyped = [this](const Vec2& from, const Vec2& kick, int dmg, int type) {
            if (player_.takeDamage(from, kick, dmg, type)) { LOGI("JUGADOR herido por llama (tipo %d): salud=%d/%d", type, player_.health(), fl::Player::kMaxHealth); updateHearts(); }
        };
        hk.showDialog = [this](const std::string& g, float d) { showDialog(g, d); };
        hk.drop = [this](const fl::DropDef& d, const Vec2& p) { items_.drop(d, p); };
        hk.log = [](const std::string& m) { LOGI("COMBATE %s", m.c_str()); };
        hk.playSound = [this](const std::string& n, float vol) { fl::Audio::get().effect(n, vol); };
        hk.callGroup = [this](const std::string& g) { triggers_.callGroup(g); };
        hk.fireProjectile = [this](const std::string& name, const Vec2& pos, const Vec2& vel, float life, float scale, int dmg) {
            fl::ProjectileSystem::HostileSpec s; s.name = name; s.pos = pos; s.vel = vel; s.life = life; s.scale = scale; s.damage = dmg;
            projectiles_.spawnHostile(s);
        };
        hk.groupMode = [this](const std::string& g, int mode) { triggers_.callGroupMode(g, mode); };
        hk.resetGroup = [this](const std::string& g) { moving_.resetGroup(g); };
        hk.shake = [this](float dur, float str) { cameraShake(dur, Vec2(str, str)); };
        hk.bossBar = [this](bool show, float ratio) {
            if (!bossBar_) return;
            const float r = std::max(0.0f, std::min(1.0f, ratio));
            if (!show) { bossBar_->stopAllActions(); bossBar_->setVisible(false); bossBar_->setScaleX(bossBarScale_); return; }     // hideBossHealthBar
            if (!bossBar_->isVisible()) {                                           // showBossHealthBar: verde, scaleX 0 -> 1 con fundido
                bossBar_->setVisible(true); bossBar_->stopAllActions();
                bossBar_->setColor(Color3B(0, 200, 0)); bossBar_->setOpacity(0); bossBar_->setScaleX(0.0f);
                bossBar_->runAction(Spawn::create(ScaleTo::create(0.5f, bossBarScale_ * r, bossBarScale_), FadeIn::create(0.5f), nullptr));
                return;
            }
            bossBar_->stopActionByTag(3);                                           // updateBossHealthBar: scaleX = vida/vidaMax y destello de tinte
            bossBar_->setScaleX(bossBarScale_ * r); bossBar_->setOpacity(255);
            auto tint = Sequence::create(TintTo::create(0.05f, 150, 255, 150), TintTo::create(0.05f, 0, 200, 0), nullptr);   // CCTintTo (150,255,150) -> (0,200,0), 0,05 s cada uno [V: desensamblado]
            tint->setTag(3);
            bossBar_->runAction(tint);
        };
        enemies_.setLayerZ(world_, &lastIndexOfLayer_);
        enemies_.build(level_, npcLayer, &collision_, hk);
        projectiles_.init(world_, &collision_);
        projectiles_.setSound([this](const std::string& n, const Vec2& p) { sfx(n, p); });
        // los proyectiles hostiles (trampas y lanzadores) danan al jugador; el jugador decide si su postura los ignora
        projectiles_.setPlayerHit([this](const fl::Box& b, int dmg, int type, const Vec2& from, const Vec2& kick) {
            const fl::Box pb = player_.box();
            if (!(b.l < pb.r && b.r > pb.l && b.b < pb.t && b.t > pb.b)) return false;
            if (player_.takeDamage(from, kick, dmg, type)) { LOGI("JUGADOR herido por proyectil (tipo %d): salud=%d/%d", type, player_.health(), fl::Player::kMaxHealth); updateHearts(); }
            return true;
        });
        {
            fl::TrapSystem::Hooks th;
            th.fire = [this](const fl::ProjectileSystem::HostileSpec& s) { projectiles_.spawnHostile(s); };
            th.damagePlayer = [this](const Vec2& from, const Vec2& kick, int dmg, int type) {
                if (player_.takeDamage(from, kick, dmg, type)) { LOGI("JUGADOR herido por bloque danino: salud=%d/%d", player_.health(), fl::Player::kMaxHealth); updateHearts(); }
            };
            th.setVisible = [this](const fl::BlockDef* d, bool v) { auto it = spriteOf_.find(d); if (it != spriteOf_.end() && it->second) it->second->setVisible(v); };
            th.frameSize = frameSz;
            th.spriteState = [this](const fl::BlockDef* d, Vec2* pos, bool* vis) {
                auto it = spriteOf_.find(d);
                if (it == spriteOf_.end() || !it->second) return false;
                *pos = it->second->getPosition(); *vis = it->second->isVisible();
                return true;
            };
            th.setOffset = [this](const fl::BlockDef* d, const Vec2& delta) { auto it = spriteOf_.find(d); if (it != spriteOf_.end() && it->second) it->second->setPosition(d->pos + delta); };
            th.setFrame = [this](const fl::BlockDef* d, const std::string& name) {
                auto it = spriteOf_.find(d);
                if (it == spriteOf_.end() || !it->second) return;
                if (auto fr = SpriteFrameCache::getInstance()->getSpriteFrameByName(name)) it->second->setSpriteFrame(fr);
            };
            th.solidAt = [this](const fl::Box& b) { return collision_.overlapsSolid(b); };
            traps_.setParent(world_);
            traps_.build(level_, th);
        }
        {
            fl::ItemSystem::Hooks ih;
            ih.addCoins = [this](int n) { progress_.coins += n; progress_.save(); updateCoins(); fl::Audio::get().effect("gem01", 0.7f); };      // PlayLayer::pickupCoinAtPosition: gem01 con ganancia 0,7
            ih.heal = [this](int n) { player_.heal(n); updateHearts(); };
            ih.health = [this]() { return player_.health(); };
            ih.maxHealth = []() { return fl::Player::kMaxHealth; };
            ih.unique = [this](const std::string& type, const std::string& title) {        // ItemManager::itemSpecificEvent:
                if (type == "kItemFireStance") { progress_.fire = true; if (controls_) controls_->setStanceAvailable(true); }
                else if (type == "kItemMelee") progress_.melee = true;
                else if (type == "kItemMelee3") { progress_.melee3 = true; fl::Player::melee3Unlocked = true; }
                else if (type == "kItemHeartPiece") ++progress_.heartPieces;
                progress_.save();
                LOGI("OBJETO unico %s: fuego=%d melee=%d", type.c_str(), progress_.fire ? 1 : 0, progress_.melee ? 1 : 0);
            };
            ih.callGroup = [this](const std::string& g) { triggers_.callGroup(g); };
            ih.isPicked = [this](const std::string& k) { return progress_.unique.count(k) > 0; };
            ih.markPicked = [this](const std::string& k) { progress_.unique.insert(k); progress_.save(); };
            ih.frameSize = frameSz;
            ih.fadeSprite = [this](const fl::BlockDef* d, float dur) {
                auto it = spriteOf_.find(d);
                if (it == spriteOf_.end() || !it->second) return;
                it->second->runAction(Sequence::create(FadeOut::create(dur), Hide::create(), nullptr));
            };
            ih.log = [](const std::string& m) { LOGI("OBJETOS %s", m.c_str()); };
            ih.sound = [this](const std::string& n, const Vec2& p) { sfx(n, p); };
            items_.build(level_, world_, &collision_, ih);
        }
        {
            fl::CheckpointSystem::Hooks ch;
            ch.spriteOf = [this](const fl::BlockDef* d) -> Sprite* { auto it = spriteOf_.find(d); return it == spriteOf_.end() ? nullptr : it->second; };
            ch.frameSize = frameSz;
            ch.activated = [this](const Vec2& spawn, const std::string&) {          // Player::setSpawnPosition: / setLastStance:
                respawnPos_ = spawn;
                respawnStance_ = player_.stance() == fl::Stance::Fire ? 1 : 0;
            };
            ch.callGroup = [this](const std::string& g) { triggers_.callGroup(g); };
            ch.log = [](const std::string& m) { LOGI("CHECKPOINT %s", m.c_str()); };
            checkpoints_.build(level_, world_, levelName, ch, fl::Player::kHeight);
        }
        for (const auto& t : level_.triggers) if (t.type == "TriggerShop" && !t.calledByEvent) shops_.push_back(&t);
        if (!shops_.empty()) {
            actionBtn_ = Sprite::createWithSpriteFrameName("ActionButton_Shop.png");
            if (actionBtn_) { actionBtn_->setVisible(false); world_->addChild(actionBtn_, 20000); }
        }
        triggers_.setGroupHandler([this](const std::string& g, int mode) { enemies_.groupCall(g, mode); moving_.groupCall(g, mode); shaky_.groupCall(g, mode); traps_.groupCall(g, mode); spawnGroupCall(g, mode); });
    }
    // corazones (UISheet: FLHeart_00..04_001 = 0..4 cuartos): playerHealth/4 corazones, escala 0.8, filas de 5 (indice % 5), a partir de x = 60
    // con paso ancho*0.8+2 [verificado]. La altura de la primera fila (alto-18) y el paso entre filas son medidos/supuestos de la captura.
    {
        const int nHearts = fl::Player::kMaxHealth / 4;
        for (int i = 0; i < nHearts; ++i) {
            auto h = Sprite::createWithSpriteFrameName("FLHeart_04_001.png");
            if (!h) h = Sprite::create();
            h->setScale(0.8f);
            h->setPosition(Vec2(60.0f + (i % 5) * (26.0f * 0.8f + 2.0f), vs.height - 18.0f - (i / 5) * 18.0f));
            addChild(h, 70);
            hearts_.push_back(h);
        }
    }
    updateHearts();
    // contador de oro (ControlLayer::goldLabel_ / coinSprite_): fuente goldFont.fnt anclada a la derecha (1,0.5), escala 0.8, 6 puntos a la izquierda
    // de la gema verde [verificado]; posicion de la gema arriba a la derecha medida de la captura (centro en x = ancho-69)
    {
        const Vec2 gemPos(vs.width - 69.0f, vs.height - 18.0f);
        coinIcon_ = Sprite::createWithSpriteFrameName("gem_green.png");
        if (coinIcon_) { coinIcon_->setPosition(gemPos); addChild(coinIcon_, 70); }
        const float gemHalf = coinIcon_ ? coinIcon_->getContentSize().width * 0.5f : 9.0f;
        for (const char* fnt : {"goldFont-hd.fnt", "goldFont.fnt"}) {
            if (!FileUtils::getInstance()->isFileExist(fnt)) continue;
            coinLabel_ = Label::createWithBMFont(fnt, "0");
            if (coinLabel_) break;
        }
        if (!coinLabel_) { coinLabel_ = Label::createWithSystemFont("0", "sans-serif", 14); coinLabel_->setColor(Color3B(255, 200, 80)); }   // defensivo
        coinLabel_->setAnchorPoint(Vec2(1.0f, 0.5f));
        coinLabel_->setScale(0.8f);
        coinLabel_->setPosition(Vec2(gemPos.x - gemHalf - 6.0f, gemPos.y));
        addChild(coinLabel_, 70);
    }
    updateCoins();
    // PlayLayer::enterPlayer: -> showIntroText:WithColor: = nombre del nivel (settings introLevelText, color textRed/Green/Blue) con softFont.fnt:
    // centrado en (ancho/2, ~220), aparece con un fundido de 1 s, se mantiene y desaparece (CCActionTween 1 s x2). Tiempos de espera: supuestos.
    if (!level_.introText.empty() && !backdropNext_) {
        Label* intro = nullptr;
        for (const char* fnt : {"softFont-hd.fnt", "softFont.fnt"}) {
            if (!FileUtils::getInstance()->isFileExist(fnt)) continue;
            // softFont solo trae mayusculas: el original pasa el texto por uppercaseString y lo escala 0,8 (rama de showIntroText:WithColor:) [V]
            std::string up = level_.introText;
            for (auto& ch : up) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            intro = Label::createWithBMFont(fnt, up);
            if (intro) break;
        }
        if (intro) {
            intro->setScale(0.8f);
            intro->setColor(level_.introColor);
            intro->setPosition(Vec2(vs.width / 2, 230.0f));
            intro->setOpacity(0);
            addChild(intro, 72);
            intro->runAction(Sequence::create(DelayTime::create(0.5f), FadeIn::create(1.0f), DelayTime::create(1.5f), FadeOut::create(1.0f), RemoveSelf::create(), nullptr));
            LOGI("INTRO texto de nivel '%s' (softFont, color %d,%d,%d)", level_.introText.c_str(), level_.introColor.r, level_.introColor.g, level_.introColor.b);
        }
    }
    {   // barras negras de las cinematicas (ControlLayer::showBlackBars:) y boton de saltar (showSkipButton)
        barTop_ = LayerColor::create(Color4B(0, 0, 0, 255), vs.width, 40.0f); barTop_->setPosition(Vec2(0, vs.height)); barTop_->setVisible(false);
        barBottom_ = LayerColor::create(Color4B(0, 0, 0, 255), vs.width, 40.0f); barBottom_->setPosition(Vec2(0, -40.0f)); barBottom_->setVisible(false);
        addChild(barTop_, 90); addChild(barBottom_, 90);
        for (const char* fnt : {"goldFont-hd.fnt", "goldFont.fnt"}) {
            if (!FileUtils::getInstance()->isFileExist(fnt)) continue;
            skipBtn_ = Label::createWithBMFont(fnt, "Skip >>");
            if (skipBtn_) break;
        }
        if (skipBtn_) {
            skipBtn_->setScale(0.7f); skipBtn_->setPosition(Vec2(vs.width - 50.0f, 22.0f)); skipBtn_->setVisible(false);
            addChild(skipBtn_, 96);
            auto sl = EventListenerTouchOneByOne::create();
            sl->setSwallowTouches(true);
            sl->onTouchBegan = [this](Touch* t, Event*) {
                if (!skipBtn_ || !skipBtn_->isVisible() || !camMove_.active) return false;
                Rect r = skipBtn_->getBoundingBox(); r.origin -= Vec2(20, 20); r.size = Size(r.size.width + 40, r.size.height + 40);
                if (!r.containsPoint(t->getLocation())) return false;
                skipCamMove();
                return true;
            };
            _eventDispatcher->addEventListenerWithSceneGraphPriority(sl, skipBtn_);
        }
    }
    // aviso al recoger un objeto unico (texto del grupo 'itemText')
    itemText_ = Label::createWithSystemFont("", "sans-serif", 16);
    itemText_->setPosition(Vec2(vs.width / 2, vs.height - 74.0f));
    itemText_->setOpacity(0);
    addChild(itemText_, 90);
    // barra de vida del jefe (ControlLayer::showBossHealthBar: sprite anclado a la izquierda en (170, 306) de 480x320)
    // [V] bossHealthBar.png (mosaico de 16x16) con textureRect (0,0,180,alto) y GL_REPEAT, ancla (0, 0.5), posicion (170, 306), z 10 en la ControlLayer
    bossBar_ = Sprite::create("bossHealthBar.png");
    if (bossBar_) {
        const Size c0 = bossBar_->getContentSize();
        bossBarScale_ = c0.height > 0 ? 16.0f / c0.height : 1.0f;                   // el mosaico mide 16 puntos de alto; con textura sd se ve a la mitad: se normaliza
        if (auto tex = bossBar_->getTexture()) tex->setTexParameters(Texture2D::TexParams{backend::SamplerFilter::LINEAR, backend::SamplerFilter::LINEAR, backend::SamplerAddressMode::REPEAT, backend::SamplerAddressMode::REPEAT});
        bossBar_->setTextureRect(Rect(0, 0, 180.0f / bossBarScale_, c0.height));
        bossBar_->setScale(bossBarScale_);
        bossBar_->setAnchorPoint(Vec2(0.0f, 0.5f));
        bossBar_->setPosition(Vec2(170.0f, 306.0f));
        bossBar_->setVisible(false);
        addChild(bossBar_, 71);
    }

    // ---- HUD y entrada
    hud_ = Label::createWithSystemFont("", "sans-serif", 13);
    hud_->setAnchorPoint(Vec2(0, 1));
    hud_->setPosition(Vec2(6, vs.height - 4));
    hud_->setColor(Color3B(255, 240, 180));
    hud_->setVisible(false);                                   // texto de depuracion: solo con debug.fl.col o el interruptor superior
    addChild(hud_, 100);

    // propiedades de depuracion (solo para inspeccionar sin tocar la pantalla):
    //   debug.fl.cam "x,y,zoom"   camara inicial      debug.fl.col 1   muestra colision/NPC/triggers
    Vec2 startCam = player_.position();
    float startZoom = 1.0f;
    char prop[PROP_VALUE_MAX] = {0};
    if (fl::dbgProp("debug.fl.cam", prop) > 0) {
        float cx, cy, cz = 1.0f;
        if (sscanf(prop, "%f,%f,%f", &cx, &cy, &cz) >= 2) {
            startCam = Vec2(cx, cy); startZoom = std::max(0.12f, std::min(2.5f, cz));
            freeCam_ = true;                              // camara libre: el jugador no la arrastra (capturas, inspeccion)
        }
    }
    char script[PROP_VALUE_MAX] = {0};
    if (fl::dbgProp("debug.fl.script", script) > 0 && script[0] && strcmp(script, "none") != 0) {
        std::string full = script;                                           // las propiedades de Android caben 92 bytes: debug.fl.script2/3 continuan el guion
        for (const char* more : {"debug.fl.script2", "debug.fl.script3"}) {
            char extra[PROP_VALUE_MAX] = {0};
            if (fl::dbgProp(more, extra) > 0 && extra[0] && strcmp(extra, "none") != 0) full += std::string(",") + extra;
        }
        parseBot(full);
    }
    safeSpot_ = player_.position();
    // debug.fl.explore 1: bot de alcanzabilidad (busqueda con la fisica y colision reales) -> log EXPLORA + archivo JSON
    {
        char ex[PROP_VALUE_MAX] = {0};
        if (fl::dbgProp("debug.fl.explore", ex) > 0 && (ex[0] == '1' || ex[0] == '2')) {
            std::vector<fl::Box> fall, exitb;
            for (const auto& t : level_.triggers) {
                const float hw = 57.0f * t.scale.x * 0.5f, hh = 57.0f * t.scale.y * 0.5f;
                const fl::Box b = {t.pos.x - hw, t.pos.y - hh, t.pos.x + hw, t.pos.y + hh};
                if (t.type == "TriggerEventFallDeath") fall.push_back(b);
                else if (t.type == "TriggerExitLevel") exitb.push_back(b);
            }
            const std::string out = FileUtils::getInstance()->getWritablePath() + "explore_" + levelName + ".json";
            fl::CollisionWorld ew = collision_;
            // debug.fl.explore 2: como si el jefe ya estuviera derrotado (su grupo BBlock desactivado: paredes de la arena)
            if (ex[0] == '2') for (size_t i = 0; i < level_.blocks.size(); ++i) if (level_.blocks[i].groupID == "BBlock") ew.setBlockEnabled(static_cast<int>(i), false);
            for (const auto& eb : moving_.endpointBoxes()) ew.addStaticSolid(eb.first, eb.second);
            const fl::ExploreResult er = fl::exploreLevel(level_, ew, player_, player_.position(), fall, exitb, out);
            explorePts_ = er.points;
            LOGI("EXPLORA %s: nodos=%zu xmax=%.0f ymin=%.0f salida=%s caidas=%d tiempo=%.1fs%s archivo=%s", levelName.c_str(), er.nodes, er.maxX, er.minY,
                 er.exitReached ? "ALCANZADA" : "NO alcanzada", er.fallsInto, er.seconds, er.timedOut ? " (TIEMPO AGOTADO)" : "", out.c_str());
        }
    }
    camBL_ = startCam - Vec2(vs.width, vs.height) * 0.5f;
    if (!freeCam_) updateCamera(1.0f, true); else setCamera(startCam, startZoom);
    // propiedades de depuracion del clima: debug.fl.weather snow|gentleSnow|windySnow|rain|emberRain (activa sin fundido),
    // debug.fl.storm 1 (tormenta de rayos), debug.fl.fx 1 (registro periodico de particulas)
    char wprop[PROP_VALUE_MAX] = {0};
    if (fl::dbgProp("debug.fl.weather", wprop) > 0 && wprop[0] && strcmp(wprop, "none") != 0) {
        const int wt = fl::weatherFromString(wprop);
        weather_.load(wt);
        weather_.activate(wt, false, currentView());
    }
    char sprop[PROP_VALUE_MAX] = {0};
    if (fl::dbgProp("debug.fl.storm", sprop) > 0 && sprop[0] == '1') weather_.startStorm(3.0f, 4.0f);
    char fprop[PROP_VALUE_MAX] = {0};
    fxLog_ = fl::dbgProp("debug.fl.fx", fprop) > 0 && fprop[0] == '1';
    buildDebugOverlay();
    char col[PROP_VALUE_MAX] = {0};
    if (fl::dbgProp("debug.fl.col", col) > 0 && col[0] == '1') {
        showDebug_ = true;
        debug_->setVisible(true);
        hud_->setVisible(true);
        updateHud();
    }

    auto listener = EventListenerTouchAllAtOnce::create();
    listener->onTouchesMoved = [this](const std::vector<Touch*>& ts, Event*) {
        if (!freeCam_ || backdrop_) return;          // en juego los dedos son los controles; arrastrar/pellizcar solo en camara libre
        if (ts.size() == 1) {
            const Vec2 d = ts[0]->getLocation() - ts[0]->getPreviousLocation();
            setCamera(cam_ - d / zoom_, zoom_);
        } else if (ts.size() >= 2) {
            const float dNow = ts[0]->getLocation().distance(ts[1]->getLocation());
            const float dPrev = ts[0]->getPreviousLocation().distance(ts[1]->getPreviousLocation());
            if (dPrev > 1.0f) setCamera(cam_, std::max(0.12f, std::min(2.5f, zoom_ * dNow / dPrev)));
        }
    };
    listener->onTouchesEnded = [this](const std::vector<Touch*>& ts, Event*) {
        if (ts.size() == 1 && !paused_) {          // toque en el centro del borde superior: alterna depuracion (la esquina izquierda es el boton de pausa)
            const Vec2 p = ts[0]->getLocation();
            const Size v = Director::getInstance()->getVisibleSize();
#ifdef FL_DEBUG_HOOKS
            if (p.x > 190 && p.x < 290 && p.y > v.height - 24 && ts[0]->getStartLocation().distance(p) < 12) {
                showDebug_ = !showDebug_;
                if (debug_) debug_->setVisible(showDebug_);
                if (hud_) hud_->setVisible(showDebug_);
                updateHud();
            }
#else
            (void)p; (void)v;
#endif
        }
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);
    scheduleUpdate();
#ifdef FL_DEBUG_HOOKS
    {   // debug.fl.hide "mbws": oculta capas para medir cual limita los FPS (m = midground, b = fondo, w = mundo, s = sombra de pantalla)
        char h[PROP_VALUE_MAX] = {0};
        if (fl::dbgProp("debug.fl.hide", h) > 0 && h[0]) {
            const std::string s = h;
            if (s.find('m') != std::string::npos && mgLayer_) mgLayer_->setVisible(false);
            if (s.find('w') != std::string::npos && world_) world_->setVisible(false);
            for (auto* c : getChildren()) {
                if (s.find('b') != std::string::npos && c->getLocalZOrder() == -10) c->setVisible(false);
                if (s.find('s') != std::string::npos && c->getLocalZOrder() == 50) c->setVisible(false);
            }
            LOGI("DEBUG capas ocultas: %s", h);
        }
    }
#endif

    loadMs_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    LOGI("LEVEL cargado %s: tamano=%.0fx%.0f lotes=%zu bloques=%zu fondos=%zu npcs=%zu triggers=%zu sprites=%d "
         "frames_faltantes=%d hojas_faltantes=%d particulas=%d particulas_sin_plist=%d aviso_textura_particula=%d clima=%s "
         "sin_hoja=%d lotes_no_declarados=%d anomalias=%d tiempo=%.0fms rss=%.1fMB",
         levelName.c_str(), level_.size.width, level_.size.height, level_.batches.size(), level_.blocks.size(),
         level_.bgElements.size(), level_.npcs.size(), level_.triggers.size(), sprites_, missingFrames_, missingSheets_,
         pblocks_.count(), pblocks_.missing(), fl::particleTextureWarnings(), level_.weather.empty() ? "-" : level_.weather.c_str(),
         skippedNoSheet_, unmappedBatches_, level_.anomalies, loadMs_, rssMB());
    backdrop_ = backdropNext_;
    if (backdrop_) applyBackdrop();
    return true;
}

void LevelScene::parseBot(const std::string& full) {
    // sufijo "|xN": repite todo el guion N veces (los guiones largos no caben en una propiedad de Android: 92 bytes)
    std::string s = full;
    const size_t bar = full.find("|x");
    if (bar != std::string::npos) {
        const int n = std::max(1, std::min(200, atoi(full.c_str() + bar + 2)));
        const std::string one = full.substr(0, bar);
        s.clear();
        for (int i = 0; i < n; ++i) { if (i) s += ","; s += one; }
    }
    // formato: segmentos separados por ',' ; cada segmento une acciones con '+' ; accion = letra + fotogramas
    //   R = mantener derecha, L = izquierda, J = mantener salto (pulsa al inicio), A = ataque, W = esperar
    // ejemplo: "R60+J12,W30,L40"
    size_t i = 0;
    while (i < s.size()) {
        BotSeg seg;
        float maxF = 0;
        while (i < s.size() && s[i] != ',') {
            if (s[i] == '+') { ++i; continue; }
            const char c = s[i++];
            float n = 0;
            while (i < s.size() && s[i] >= '0' && s[i] <= '9') n = n * 10 + (s[i++] - '0');
            maxF = std::max(maxF, n);
            if (c == 'R') seg.r = true; else if (c == 'L') seg.l = true; else if (c == 'J') seg.j = true; else if (c == 'A') seg.a = true; else if (c == 'S') seg.s = true; else if (c == 'D') seg.dash = 1; else if (c == 'E') seg.dash = -1; else if (c == 'G') seg.ah = true;
            else if (c == 'H') seg.h = true; else if (c == 'K') seg.k = static_cast<int>(n);
            else if (c == 'T') seg.tapTag = static_cast<int>(n); else if (c == 'I') seg.i = true; else if (c == 'M') seg.m = true; else if (c == 'F') seg.f = true; else if (c == 'B') seg.b = true;
        }
        if (i < s.size()) ++i;                                     // ','
        seg.frames = maxF;
        bot_.push_back(seg);
    }
    LOGI("BOT script con %zu segmentos: %s", bot_.size(), s.c_str());
}

void LevelScene::update(float dt) {
#ifdef FL_DEBUG_HOOKS
    struct UpdTimer {   // mide cuanto dura update() (logica del juego) frente al fotograma completo
        std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
        float dt; static double& upd() { static double u = 0; return u; }
        explicit UpdTimer(float d) : dt(d) {}
        ~UpdTimer() {
            static float acc = 0; static int n = 0;
            upd() += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            acc += dt; ++n;
            if (acc >= 3.0f) { LOGI("FPS_DIAG media=%.1f ms (%.1f FPS) update=%.1f ms en %d fotogramas", acc * 1000.0f / n, n / acc, upd() / n, n); acc = 0; n = 0; upd() = 0; }
        }
    } updTimer_(dt);
#endif
    dt *= fanScale_;                                                          // abanico abierto: tiempo del juego a 0,3 (setTimeScale)
    ++frame_;
    fl::Audio::get().update(std::min(0.1f, dt));
    if (!playerReady_) return;
    if (paused_) { botModal(std::min(5.0f, dt * 60.0f)); return; }             // pausa (menuIcon) o tienda abierta: el mundo no avanza (PlayLayer::pauseGame)
    fl::PlayerInput in = controls_ ? controls_->poll() : fl::PlayerInput();
    if (botIdx_ < bot_.size()) {
        BotSeg& sg = bot_[botIdx_];
        if (!botStarted_) {
            botStarted_ = true; botT_ = 0;
            if (sg.dash) in.dashDir = sg.dash;
            if (sg.j) in.jumpPressed = true; if (sg.a) in.attackPressed = true; if (sg.s) in.stancePressed = true;
            // toques sinteticos por el despachador de eventos real (adb input esta bloqueado en el dispositivo de pruebas):
            // M = retrato (pausa), F = zona libre (postura), B = boton de accion del mundo
            if (sg.m && controls_) syntheticTap(controls_->menuCenter());
            if (sg.f) syntheticTap(Vec2(240.0f, 215.0f));
            if (sg.i && controls_) syntheticTap(controls_->itemCenter());
            if (sg.h && controls_) syntheticTouch(controls_->itemCenter(), true);       // H: mantener pulsado el hueco de objeto hasta el final del segmento (K<n>: soltar sobre la ranura n)
            if (sg.tapTag >= 0 && tut_) {                                      // T<n> sobre la ventana de tutorial (el mundo no esta en pausa)
                Node* found = nullptr;
                std::function<void(Node*)> dfs = [&](Node* n) { if (found || !n) return; if (n->getTag() == sg.tapTag && n->isVisible()) { found = n; return; } for (Node* ch : n->getChildren()) dfs(ch); };
                dfs(tut_);
                if (found && found->getParent()) { const Rect r = found->getBoundingBox(); syntheticTap(found->getParent()->convertToWorldSpace(r.origin + r.size * 0.5f)); }
            }
            if (sg.b && actionBtn_ && actionBtn_->isVisible()) syntheticTap(actionBtn_->getParent()->convertToWorldSpace(actionBtn_->getPosition()));
        }
        in.left = in.left || sg.l; in.right = in.right || sg.r; in.jumpHeld = in.jumpHeld || sg.j; in.attackHeld = in.attackHeld || sg.ah;
        botT_ += std::min(5.0f, dt * 60.0f);
        if (botT_ >= sg.frames) {
            if (sg.h && controls_) syntheticTouch(sg.k >= 1 && sg.k <= 3 ? fanTarget(sg.k) : controls_->itemCenter(), false);
            LOGI("BOT segmento %zu fin: pos=(%.1f,%.1f) v=(%.2f,%.2f) suelo=%d subida_max=%.1f", botIdx_, player_.position().x, player_.position().y,
                 player_.vx(), player_.vy(), player_.onGround() ? 1 : 0, player_.lastApexY() - player_.groundY());
            ++botIdx_; botStarted_ = false;
        }
    }
    {   // Player::lookForEnemy -> PlayLayer::willHitEnemy: enemigos activos y objetos del registro especial (interruptores y destructibles)
        const fl::Box mr = player_.meleeRect();
        bool near = enemies_.willHit(mr) || items_.willHit(mr) || locks_.willHit(mr);
        for (const auto& sw : switches_) if (!near && mr.l < sw.box.r && mr.r > sw.box.l && mr.b < sw.box.t && mr.t > sw.box.b) near = true;
        in.enemyNear = progress_.melee && near;
    }   // Player::lookForEnemy: golpe cuerpo a cuerpo (si ya tiene la espada elemental) o disparo
    if (!progress_.fire) in.stancePressed = false;                            // sin el Corazon de Fuego solo existe la postura de Hielo
    if (controls_) {
        if (controls_->consumeMenuTap()) { openPause(); return; }
        if (controls_->consumeItemTap()) useQuickItem();
        if (controls_->consumeFanOpen()) openFan();
        Vec2 fanRel;
        if (controls_->consumeFanRelease(fanRel)) { if (fanOpen_) fanSel_ = fanPick(fanRel); closeFan(true); }
        else if (fanOpen_ && !controls_->fanOpen()) closeFan(false);          // el abanico se cancela (pausa, tienda...)
        updateFan();
        if (controls_->consumeActionTap()) { if (actionTap()) return; }
    }
    updateActionButton();
    updateQuickSlotHud();
    if (warpT_ > 0) { warpT_ -= dt; if (warpT_ <= 0) { warpT_ = 0; warpScale_ = 1.0f; player_.setGhost(false); LOGI("OBJETO TimeWarp termina"); } }
    const float wdt = dt * warpScale_;                                        // el mundo va mas lento; el jugador no (setGlobalTimeWarpImmune:)
    if (!levelDone_) moving_.update(std::min(0.1f, wdt), player_, fl::Box{0, 0, 0, 0});
    if (!levelDone_) {
        const fl::ViewInfo sv = currentView();
        shaky_.update(wdt, player_.onGround() && !player_.dead() ? collision_.groundBlock(player_.position(), fl::Player::kWidth, fl::Player::kHeight, 3.0f) : -1);
        rolling_.update(wdt, fl::Box{sv.bottomLeft.x, sv.bottomLeft.y, sv.bottomLeft.x + sv.size.width, sv.bottomLeft.y + sv.size.height}, player_.box(), player_.dead());
    }
    if (!levelDone_ && !player_.dead()) { const fl::ViewInfo tv = currentView(); traps_.update(wdt, fl::Box{tv.bottomLeft.x, tv.bottomLeft.y, tv.bottomLeft.x + tv.size.width, tv.bottomLeft.y + tv.size.height}, player_.box()); }
    player_.setQuickBoots(progress_.inventory.count("kItemQuickBoots") && progress_.inventory["kItemQuickBoots"] > 0 ? 1 : 0);      // rango 1 (getRankForItem: sin resolver)
    in.airDashAllowed =progress_.inventory.count("kItemWings") && progress_.inventory["kItemWings"] > 0;      // Player::dodge: en el aire exige kItemWings
    if (!playerLocked_ && !levelDone_ && !camFrozen()) {
        if (!player_.dead()) movables_.update(std::min(5.0f, dt * 60.0f), player_, in);       // gravedad, empujar y tirar de bloques 'movable'
        player_.step(dt, in, collision_);
    }
    if (player_.stance() != lastStance_) {
        lastStance_ = player_.stance(); LOGI("POSTURA ahora %s", lastStance_ == fl::Stance::Fire ? "Fuego" : "Hielo");
        sfx(lastStance_ == fl::Stance::Fire ? "FL_Firestance" : "FL_Froststance", player_.position());       // Player::switchStance
        stanceSwitchEffect(lastStance_);
    }
    {   // aterrizaje (Player::hitGround: Land1 / Land2 alternados) y pasos (PlayerEffectsManager: material del suelo, cada 0,32 s al correr)
        if (!player_.onGround()) ++airFrames_;
        else {
            if (airFrames_ > 3 && !player_.dead()) { landIdx_ = landIdx_ % 2 + 1; sfx(landIdx_ == 1 ? "Land1" : "Land2", player_.position()); }
            airFrames_ = 0;
        }
        const bool running = !player_.dead() && !levelDone_ && !playerLocked_ && player_.onGround() && (in.left || in.right) && std::fabs(player_.vx()) > 0.5f;
        if (running) {
            const int bi = collision_.groundBlock(player_.position(), fl::Player::kWidth, fl::Player::kHeight, 3.0f);
            if (bi >= 0 && bi < static_cast<int>(level_.blocks.size())) fl::Audio::get().setFootstepMaterial(level_.blocks[bi].mType);
            fl::Audio::get().footstepsStart();
        } else fl::Audio::get().footstepsStop();
    }
    if (!playerLocked_ && !levelDone_ && !player_.dead()) {
        Vec2 bv;
        const Vec2 bp = player_.position();
        // PlayLayer::collisionCheckObject (bloque tipo 0xe): solo rebota si Player::collisionReact: devuelve 4 = el jugador ATERRIZA ENCIMA del bloque
        // (no esta saltando hacia arriba: isJumping) y propellActor:(bounceX, bounceY) [V]. Tocar el lateral o pasar por debajo no lo activa.
        fl::Box zone;
        const fl::Box pbb = player_.box();
        if (bounceCd_ <= 0 && collision_.bounceAt(pbb, &bv, &zone) && !player_.jumping() && player_.vy() <= 0.5f && pbb.b >= zone.t - 0.5f * (zone.t - zone.b)) {
            player_.propel(bv.x, bv.y);
            bounceCd_ = 0.3f;
            LOGI("REBOTE bouncy: v=(%.1f,%.1f)", bv.x, bv.y);
        }
        if (bounceCd_ > 0) bounceCd_ -= dt;
    }
    {
        fl::Box sw; int dmg = 1;
        if (player_.consumeSwing(&sw, &dmg)) {
            sfx(player_.stance() == fl::Stance::Frost ? "frostblade06" : "fireblade01", player_.position());      // Player::performMeleeAttack
            hitSwitches(sw);
            const int n = enemies_.hit(sw, dmg, player_.facingLeft() ? -1 : 1, player_.meleeType(), player_.swingKnock(), player_.comboStage() == 3 ? 0.4f : 0.7f);
            LOGI("COMBATE golpe del jugador (combo %d): %d enemigo(s) alcanzado(s)", player_.comboStage(), n);
            const int nItems = items_.hit(sw, dmg, player_.meleeType(), false);                  // tarros y demas bloques destructibles
            locks_.hit(sw, player_.meleeType());                                                // cerraduras de combinacion: golpe de espada 2 (fuego) / 3 (hielo)
            if (n > 0 || nItems == 1) {                                          // Player::performSwingAttack (swingAttack devolvio YES): parada de tiempo, flotar en el aire, sacudida
                player_.onSwingHit();
                if (player_.comboStage() == 2) cameraShake(0.1f, Vec2(2.0f, 2.0f));
                else if (player_.comboStage() == 3) cameraShake(0.1f, Vec2(5.0f, 5.0f));
                LOGI("COMBATE impacto: parada de tiempo x%.1f (golpe %d)", player_.comboStage() == 3 ? 0.4f : 0.7f, player_.comboStage());
            }
        }
        if (!levelDone_) items_.update(std::min(5.0f, dt * 60.0f), player_.box());
        { fl::Player::Shot sh; if (player_.consumeShot(&sh)) { projectiles_.spawn(sh.pos, sh.dir, sh.type); sfx(sh.type == 0 ? "Fireball_cast" : "Frostbolt_cast", player_.position()); } }
        projectiles_.update(std::min(5.0f, wdt * 60.0f), [this](const fl::Box& b, int dmg, int type, const Vec2& from) {
            int r = enemies_.hitRanged(b, dmg, type, from);
            if (r == 0) r = items_.hit(b, dmg, type, true);
            if (r == 0 && locks_.hit(b, type)) r = 1;
            if (r == 0 && hitSwitches(b, true)) r = 1;                                      // interruptores: tambien reaccionan a los proyectiles                                       // cerraduras: bola de fuego 0 / hielo 1
            return r;
        });
        const Vec2 pp = player_.position();
        const fl::ViewInfo vw = currentView();
        enemies_.update(std::min(5.0f, wdt * 60.0f), pp, fl::Box{pp.x - fl::Player::kWidth / 2, pp.y - fl::Player::kHeight / 2, pp.x + fl::Player::kWidth / 2, pp.y + fl::Player::kHeight / 2},
                        fl::Box{vw.bottomLeft.x, vw.bottomLeft.y, vw.bottomLeft.x + vw.size.width, vw.bottomLeft.y + vw.size.height});
        updateHearts();
        // muerte: cuando acaba la animacion, funde y reaparece en el ultimo punto de reaparicion con la salud restaurada
        if (player_.dead() && player_.deadTime() > 1.2f && !playerLocked_) {
            playerLocked_ = true;
            LOGI("JUGADOR muerto: reaparece en (%.0f,%.0f)", respawnPos_.x, respawnPos_.y);
            fadeAndRun(0.5f, 0.5f, [this]() {
                resetWorld();
                player_.restoreHealth();
                player_.respawn(respawnPos_);
                if (respawnStance_ >= 0) player_.setStance(respawnStance_ == 1 && progress_.fire ? fl::Stance::Fire : fl::Stance::Frost);
                safeSpot_ = respawnPos_;
                camLocked_ = false;
                updateCamera(1.0f, true);
                updateHearts();
                playerLocked_ = false;
            });
        }
    }

    if (!levelDone_ && !player_.dead()) { const fl::ViewInfo fv = currentView(); fireflies_.update(std::min(5.0f, dt * 60.0f), player_.position(), Rect(fv.bottomLeft.x, fv.bottomLeft.y, fv.size.width, fv.size.height)); }
    updateCamMove(std::min(0.1f, dt));
    if (!freeCam_) updateCamera(std::min(5.0f, dt * 60.0f), false);
    updatePlayerShadow();
    if (spot_.enabled()) spot_.update(dt, world_->getPosition(), world_->getScale(), player_.position(), !player_.dead());
    const fl::ViewInfo view = currentView();
    pblocks_.update(view);
    if (!playerLocked_ && !levelDone_ && !player_.dead()) checkpoints_.update(dt, player_.box(), player_.stance() == fl::Stance::Fire);
    if (!playerLocked_ && !levelDone_) {
        const Vec2 pp = player_.position();
        triggers_.update(dt, fl::Box{pp.x - fl::Player::kWidth / 2, pp.y - fl::Player::kHeight / 2, pp.x + fl::Player::kWidth / 2, pp.y + fl::Player::kHeight / 2});
    }
    weather_.update(view, dt);
    if (fxLog_ && frame_ % 120 == 0)
        LOGI("FX f=%u particulas_bloque_activas=%d/%d clima_activos=%d particulas_clima=%d", frame_, pblocks_.activeCount(), pblocks_.count(),
             weather_.activeCount(), weather_.particleCount());
    if (botIdx_ < bot_.size() && frame_ % 10 == 0)
        LOGI("BOT f=%u p=(%.1f,%.1f) v=(%.2f,%.2f) suelo=%d", frame_, player_.position().x, player_.position().y, player_.vx(), player_.vy(),
             player_.onGround() ? 1 : 0);
}

fl::ViewInfo LevelScene::currentView() const {
    const Size vs = Director::getInstance()->getVisibleSize();
    fl::ViewInfo v;
    v.size = Size(vs.width / zoom_, vs.height / zoom_);
    v.bottomLeft = cam_ - Vec2(v.size.width * 0.5f, v.size.height * 0.5f);
    return v;
}


// ------------------------------------------------------------------------------------------------ camara y host
float LevelScene::tweenStep(Tween& tw, float cur, float dtSec) {
    if (!tw.active) return cur;
    tw.t += dtSec;
    const float u = tw.dur <= 0 ? 1.0f : std::min(1.0f, tw.t / tw.dur);
    if (u >= 1.0f) { tw.active = false; return tw.to; }
    const float e = u * u * (3.0f - 2.0f * u);                 // InOut suave (el original usa CCEaseInOut por defecto)
    return tw.from + (tw.to - tw.from) * e;
}

void LevelScene::updateCamera(float dtFrames, bool snap) {
    const Size vs = Director::getInstance()->getVisibleSize();
    const float dtSec = dtFrames / 60.0f;
    zoomLevel_ = tweenStep(zoomTw_, zoomLevel_, dtSec);
    offX_ = tweenStep(offXTw_, offX_, dtSec);
    offY_ = tweenStep(offYTw_, offY_, dtSec);
    const float scale = std::max(0.2f, 1.0f - 0.00313f * zoomLevel_);
    const float W = vs.width / scale, H = vs.height / scale;

    // centro deseado: jugador + desplazamiento; el bloqueo fija x, y o ambos
    Vec2 want = player_.position() + Vec2(offX_, offY_);
    if (camMove_.active) want = camMove_.pos;                  // camara guiada: sigue al 'cameraTarget' en lugar de al jugador
    else if (camLocked_) {
        if (camLockType_ == 1) want.x = camLockPos_.x;
        else if (camLockType_ == 2) want.y = camLockPos_.y;
        else want = camLockPos_;
    }
    Vec2 tgt(want.x - W * 0.5f, want.y - H * 0.5f);
    // limites: izquierdo/inferior siempre; derecho/superior solo si no son 0 (initVars los pone a 0)
    tgt.x = std::max(tgt.x, limL_);
    tgt.y = std::max(tgt.y, limB_);
    if (limR_ != 0.0f) tgt.x = std::min(tgt.x, limR_ - W);
    if (limT_ != 0.0f) tgt.y = std::min(tgt.y, limT_ - H);
    if (snap || !camInit_) { camBL_ = tgt; camInit_ = true; }
    else {
        // suavizado por fotograma: cameraPos += (objetivo - cameraPos) / easing  (x: 5, y: 20)
        const float fx = 1.0f - std::pow(1.0f - 1.0f / 5.0f, dtFrames);
        const float fy = 1.0f - std::pow(1.0f - 1.0f / 20.0f, dtFrames);
        camBL_.x += (tgt.x - camBL_.x) * fx;
        camBL_.y += (tgt.y - camBL_.y) * fy;
    }
    camBL_.x = std::max(camBL_.x, limL_);
    camBL_.y = std::max(camBL_.y, limB_);
    if (limR_ != 0.0f) camBL_.x = std::min(camBL_.x, limR_ - W);
    if (limT_ != 0.0f) camBL_.y = std::min(camBL_.y, limT_ - H);

    Vec2 center = camBL_ + Vec2(W * 0.5f, H * 0.5f);
    if (shakeT_ > 0) {                                         // PlayLayer::shakeCamera:: -> desplazamiento aleatorio por fotograma
        shakeT_ -= dtSec;
        center.x += (CCRANDOM_0_1() * 2.0f - 1.0f) * shakeStr_.x;
        center.y += (CCRANDOM_0_1() * 2.0f - 1.0f) * shakeStr_.y;
    }
    setCamera(center, scale);
}

void LevelScene::cameraZoom(int level, bool instant, float duration) {
    if (static_cast<int>(zoomTarget_) == level) return;
    zoomTarget_ = static_cast<float>(level);
    if (instant) { zoomLevel_ = zoomTarget_; zoomTw_.active = false; return; }
    zoomTw_.from = zoomLevel_; zoomTw_.to = zoomTarget_; zoomTw_.t = 0; zoomTw_.dur = duration > 0 ? duration : 2.0f; zoomTw_.active = true;
}

void LevelScene::cameraOffset(const Vec2& off, bool instant, float duration) {
    auto set = [&](Tween& tw, float& cur, float target) {
        if (cur == target && !tw.active) return;
        if (instant) { cur = target; tw.active = false; return; }
        tw.from = cur; tw.to = target; tw.t = 0; tw.dur = duration > 0 ? duration : 2.0f; tw.active = true;
    };
    set(offXTw_, offX_, off.x);
    set(offYTw_, offY_, off.y);
}

void LevelScene::cameraLock(const Vec2& pos, int type, bool instantMove) {
    camLocked_ = true; camLockType_ = type; camLockPos_ = pos;
    if (instantMove) updateCamera(1.0f, true);
}

void LevelScene::cameraUnlock(bool instantMove) {
    camLocked_ = false;
    if (instantMove) updateCamera(1.0f, true);
}

void LevelScene::cameraLimit(int which, float value) {
    switch (which) {
        case 1: limT_ = value; break;
        case 2: limB_ = value; break;
        case 3: limL_ = value; break;
        case 4: limR_ = value; break;
        default: break;
    }
}

void LevelScene::cameraShake(float duration, const Vec2& strength) {
    if (duration <= 0) return;
    shakeT_ = duration; shakeStr_ = strength;
}

void LevelScene::setSafeSpot(const Vec2& p) { safeSpot_ = p; }

// Pantalla en negro: sale (outSec), ejecuta 'mid' con la pantalla tapada y vuelve (inSec).
void LevelScene::fadeAndRun(float outSec, float inSec, const std::function<void()>& mid) {
    if (!fade_) {
        fade_ = LayerColor::create(Color4B(0, 0, 0, 0));
        addChild(fade_, 95);
    }
    fade_->stopAllActions();
    auto cb = CallFunc::create([mid]() { if (mid) mid(); });
    fade_->runAction(Sequence::create(FadeTo::create(outSec, 255), cb, FadeTo::create(inSec, 0), nullptr));
}

// Player::playerFell: congela la camara, funde a negro y reaparece en el ultimo punto seguro.
void LevelScene::playerFell() {
    if (playerLocked_ || levelDone_ || player_.dead()) return;
    // Player::playerFell: si salud - 2 < 1 -> playerDeath; si no, funde y reaparece (aqui se descuentan 2 cuartos: suposicion)
    if (player_.health() - 2 < 1) { player_.loseHealth(player_.health()); updateHearts(); return; }
    player_.loseHealth(2);
    updateHearts();
    playerLocked_ = true;
    camLocked_ = true; camLockType_ = 0; camLockPos_ = cam_;
    LOGI("CAIDA: reaparece en (%.0f,%.0f) salud=%d", safeSpot_.x, safeSpot_.y, player_.health());
    fadeAndRun(0.5f, 0.5f, [this]() {
        player_.respawn(safeSpot_);
        camLocked_ = false;
        updateCamera(1.0f, true);
        playerLocked_ = false;
    });
}

void LevelScene::teleport(const Vec2& p, bool fade) {
    if (playerLocked_ || levelDone_) return;
    if (!fade) { player_.respawn(p); updateCamera(1.0f, true); return; }
    playerLocked_ = true;
    fadeAndRun(0.5f, 0.5f, [this, p]() {
        player_.respawn(p);
        updateCamera(1.0f, true);
        playerLocked_ = false;
    });
}

// TriggerAICommand::activateTrigger: a cada NPC del grupo objetivo le vacia el cerebro, le encola los comandos del grupo y lo activa.
void LevelScene::aiCommand(const std::string& targetGroup, const std::string& commandGroup) {
    auto it = level_.commandGroups.find(commandGroup);
    if (it == level_.commandGroups.end()) { LOGI("IA aviso: no existe el grupo de comandos '%s'", commandGroup.c_str()); return; }
    const int n = enemies_.runCommands(targetGroup, it->second);
    LOGI("IA comandos '%s' (%zu) -> grupo '%s': %d NPC", commandGroup.c_str(), it->second.size(), targetGroup.c_str(), n);
}

// AIBrain::runDialogCommand: el primer texto del grupo aparece con fundido (0.4 s), se mantiene 'duration' s y se desvanece (0.3 s).
void LevelScene::showDialog(const std::string& textGroup, float duration) {
    const fl::TextDef* td = nullptr;
    for (const auto& t : level_.texts) if (t.group == textGroup) { td = &t; break; }
    if (!td) { LOGI("IA aviso: no existe el texto '%s'", textGroup.c_str()); return; }
    // BlockTextArea (textContainer): texto con chatFont (marcas de color <cr>, <cg>...) y, si 'chat', una burbuja FLChatBubble: 9 trozos de BubbleSheet (cuatro
    // bubbleCorner con giros, cuatro bubbleSide, bubbleMiddle) + bubbleTip, fondo NEGRO con borde blanco fino; flipBubble la refleja en X (scaleX -1) [V]. Relleno
    // alrededor del texto (16 x 12) y posicion de la punta: supuestos [?].
    std::string raw = td->text;
    for (size_t i = 0; i + 1 < raw.size(); ++i) if (raw[i] == '\\' && raw[i + 1] == 'n') { raw.replace(i, 2, "\n"); }
    Label* label = fl::makeRichLabel(raw, "chatFont", td->maxWidth > 0 ? td->maxWidth : 200.0f, Color3B::WHITE, TextHAlignment::CENTER);
    if (!label) return;
    auto cache = SpriteFrameCache::getInstance();
    for (const char* sh : {"BubbleSheet-hd.plist", "BubbleSheet.plist"})
        if (FileUtils::getInstance()->isFileExist(sh)) { cache->addSpriteFramesWithFile(sh); break; }
    const Size ls = label->getContentSize();
    auto root = Node::create();
    root->setCascadeOpacityEnabled(true);
    float topY = ls.height * 0.5f;
    if (td->chat && cache->getSpriteFrameByName("bubbleCorner.png")) {
        const float W = ls.width + 16.0f, H = ls.height + 12.0f;
        auto bubble = Node::create();
        bubble->setCascadeOpacityEnabled(true);
        auto mk = [&](const char* fr) { auto s = Sprite::createWithSpriteFrameName(fr); bubble->addChild(s); return s; };
        const Size cs = cache->getSpriteFrameByName("bubbleCorner.png")->getOriginalSize();
        const float c = cs.width, hw = W * 0.5f, hh = H * 0.5f;
        auto tl = mk("bubbleCorner.png"); tl->setPosition(Vec2(-hw + c * 0.5f, hh - c * 0.5f));
        auto tr = mk("bubbleCorner.png"); tr->setFlippedX(true); tr->setPosition(Vec2(hw - c * 0.5f, hh - c * 0.5f));
        auto bl = mk("bubbleCorner.png"); bl->setFlippedY(true); bl->setPosition(Vec2(-hw + c * 0.5f, -hh + c * 0.5f));
        auto br = mk("bubbleCorner.png"); br->setFlippedX(true); br->setFlippedY(true); br->setPosition(Vec2(hw - c * 0.5f, -hh + c * 0.5f));
        const Size ss = cache->getSpriteFrameByName("bubbleSide.png")->getOriginalSize();       // 8 x 16: el borde blanco esta en el lado superior
        auto top = mk("bubbleSide.png"); top->setScaleX((W - 2 * c + 0.5f) / ss.width); top->setPosition(Vec2(0, hh - ss.height * 0.5f));
        auto bot = mk("bubbleSide.png"); bot->setFlippedY(true); bot->setScaleX((W - 2 * c + 0.5f) / ss.width); bot->setPosition(Vec2(0, -hh + ss.height * 0.5f));
        auto lef = mk("bubbleSide.png"); lef->setRotation(-90.0f); lef->setScaleX((H - 2 * c + 0.5f) / ss.width); lef->setPosition(Vec2(-hw + ss.height * 0.5f, 0));
        auto rig = mk("bubbleSide.png"); rig->setRotation(90.0f); rig->setScaleX((H - 2 * c + 0.5f) / ss.width); rig->setPosition(Vec2(hw - ss.height * 0.5f, 0));
        auto mid = mk("bubbleMiddle.png"); const Size ms = cache->getSpriteFrameByName("bubbleMiddle.png")->getOriginalSize();
        mid->setScale((W - 2 * c + 1.0f) / ms.width, (H - 2 * c + 1.0f) / ms.height);
        auto tip = Sprite::createWithSpriteFrameName("bubbleTip.png");
        const Size ts = tip->getContentSize();
        tip->setPosition(Vec2(-hw + c + ts.width * 0.5f, -hh - ts.height * 0.5f + 1.0f));
        bubble->addChild(tip, -1);
        if (td->flipBubble) bubble->setScaleX(-1.0f);                                          // BlockTextArea::flipBubble: scaleX = -1
        root->addChild(bubble, 0);
        topY = hh;
        label->setLocalZOrder(5);
        root->addChild(label, 5);
        root->setPosition(td->pos + Vec2(0, hh + 12.0f));                                     // la punta queda en la posicion del texto
    } else {
        root->addChild(label, 5);
        root->setPosition(td->pos + Vec2(0, ls.height * 0.5f));
    }
    (void)topY;
    label->setPosition(Vec2::ZERO);
    root->setOpacity(0);
    world_->addChild(root, 30000);
    root->runAction(Sequence::create(FadeIn::create(0.4f), DelayTime::create(std::max(0.0f, duration)), FadeOut::create(0.3f), RemoveSelf::create(), nullptr));
    LOGI("DIALOGO '%s' (%.1f s, burbuja=%d, volteada=%d): %s", textGroup.c_str(), duration, td->chat ? 1 : 0, td->flipBubble ? 1 : 0, raw.c_str());
}

void LevelScene::exitLevel(bool dontMove) {
    (void)dontMove;
    if (levelDone_) return;
    levelDone_ = true;
    fl::CheckpointSystem::clearSaved(levelName_);                              // nivel terminado: el siguiente empieza de cero
    fl::slotRecordLevel(levelNumber());                                        // GameManager.highestLevelCompleted / lastLevelCompleted
    LOGI("NIVEL COMPLETADO (%s)", level_.name.c_str());
    showEndLevel();
}

int LevelScene::levelNumber() const {
    int n = 0;
    if (levelName_.size() >= 8 && levelName_.compare(0, 5, "Level") == 0) n = std::atoi(levelName_.c_str() + 5);
    return n;
}

// EndLevelLayer (initEndLevelLayer): capa negra alfa 200 con tres botones Menu / Replay / Next (Menu_Btn, Replay_Btn, Next_Btn de UISheet)
// y onNext / onQuit / onRestart. NO verificado: posiciones y el texto "Level Complete" (propios). forlornStatue.png no esta en el IPA.
void LevelScene::showEndLevel() {
    if (modal_) return;
    paused_ = true;
    if (controls_) controls_->setEnabled(false);
    fl::Audio::get().pauseAll();
    const Size vs = Director::getInstance()->getVisibleSize();
    auto layer = LayerColor::create(Color4B(0, 0, 0, 200), vs.width, vs.height);
    modal_ = layer;
    addChild(layer, 220);
    auto t = Label::createWithSystemFont("Level Complete", "sans-serif", 28);
    t->setPosition(Vec2(vs.width / 2, vs.height / 2 + 40.0f));
    t->setColor(Color3B(255, 240, 180));
    layer->addChild(t, 1);
    const int n = levelNumber();
    const bool hasNext = n >= 1 && n < 5;
    const struct { const char* f; float x; int tag; } b[3] = {{"Menu_Btn.png", vs.width / 2 - 100.0f, 3}, {"Replay_Btn.png", vs.width / 2, 2}, {"Next_Btn.png", vs.width / 2 + 100.0f, 1}};
    for (const auto& e : b) {
        if (e.tag == 1 && !hasNext) continue;
        if (auto s = Sprite::createWithSpriteFrameName(e.f)) { s->setPosition(Vec2(e.x, vs.height / 2 - 40.0f)); layer->addChild(s, 1, e.tag); }
    }
    auto l = EventListenerTouchOneByOne::create();
    l->setSwallowTouches(true);
    l->onTouchBegan = [](Touch*, Event*) { return true; };
    l->onTouchEnded = [this, layer, n](Touch* t, Event*) {
        const Vec2 p = layer->convertToNodeSpace(t->getLocation());
        for (int tag = 1; tag <= 3; ++tag) {
            auto btn = layer->getChildByTag(tag);
            if (!btn || !btn->getBoundingBox().containsPoint(p)) continue;
            fl::Audio::get().effect("PauseMenu_Quit", 1.0f);
            if (tag == 1) { char nm[16]; std::snprintf(nm, sizeof(nm), "Level%03d", n + 1); LOGI("FIN DE NIVEL: siguiente %s", nm); fl::menus::goTo(fl::menus::loadingScene(nm)); }
            else if (tag == 2) { LOGI("FIN DE NIVEL: repetir"); fl::menus::goTo(fl::menus::loadingScene(levelName_)); }
            else { LOGI("FIN DE NIVEL: al mapa"); fl::menus::goTo(fl::menus::mapScene()); }
            return;
        }
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(l, layer);
    fl::menus::attachBot(this);                                                // pruebas: debug.fl.mbot sigue tocando botones aqui
}

void LevelScene::applyBackdrop() {
    freeCam_ = true;
    playerLocked_ = true;
    player_.setVisible(false);
    if (controls_) { controls_->setEnabled(false); controls_->setVisible(false); }
    for (auto hs : hearts_) if (hs) hs->setVisible(false);
    if (coinLabel_) coinLabel_->setVisible(false);
    if (coinIcon_) coinIcon_->setVisible(false);
    if (hud_) hud_->setVisible(false);
    if (debug_) debug_->setVisible(false);
    setCamera(Vec2(240.0f, 160.0f), 1.0f);                                     // MenuSceneBackground: sin camara, se ve el cuadrante (0..480, 0..320) del nivel
}

void LevelScene::setCamera(const Vec2& center, float zoom) {
    zoom_ = zoom;
    const Size vs = Director::getInstance()->getVisibleSize();
    // el centro se limita para no mostrar fuera del nivel (si el nivel cabe en pantalla, se centra)
    const float hx = vs.width / (2 * zoom), hy = vs.height / (2 * zoom);
    float cx = center.x, cy = center.y;
    if (freeCam_) {   // solo la camara libre de inspeccion se limita al nivel; en juego mandan los limites de los triggers
        cx = level_.size.width <= 2 * hx ? level_.size.width / 2 : std::max(hx, std::min(level_.size.width - hx, center.x));
        cy = level_.size.height <= 2 * hy ? level_.size.height / 2 : std::max(hy, std::min(level_.size.height - hy, center.y));
    }
    cam_ = Vec2(cx, cy);
    CullSprite::s_view = Rect(cx - hx - 64.0f, cy - hy - 64.0f, 2 * hx + 128.0f, 2 * hy + 128.0f);       // vista actual para el recorte de decorado
    world_->setScale(zoom_);
    world_->setPosition(Vec2(vs.width / 2, vs.height / 2) - cam_ * zoom_);
    updateParallax();
    if (hud_) updateHud();
}

// SwitchBlock: el golpe cuerpo a cuerpo (damageType Physical) lo activa; 'isPermanent' lo deja encendido. Llama a switchGroupID.
bool LevelScene::hitSwitches(const fl::Box& r, bool ranged) {
    bool any = false;
    for (auto& sw : switches_) {
        if (sw.on) continue;
        if (!(r.l < sw.box.r && r.r > sw.box.l && r.b < sw.box.t && r.t > sw.box.b)) continue;
        // PlayLayer::collisionCheckObject (tipo 0xc): el proyectil llama a activateSwitch: y se consume; Switch::activateSwitch: ignora los de rango si immuneToRanged [V].
        // Sin la espada (kItemMelee esta en Level002 a x = 10074, despues del primer interruptor) solo se puede disparar.
        if (ranged && sw.def->immuneToRanged) continue;
        any = true;
        sw.on = true;
        auto it = spriteOf_.find(sw.def);
        if (it != spriteOf_.end() && it->second) {
            std::string name = sw.def->texture;
            const size_t k = name.find("_off");
            if (k != std::string::npos) name.replace(k, 4, "_on");
            if (auto fr = SpriteFrameCache::getInstance()->getSpriteFrameByName(name)) it->second->setSpriteFrame(fr);
        }
        { const std::string& tx = sw.def->texture; sfx(tx.find("fire") != std::string::npos ? "switch_fire_on" : (tx.find("frost") != std::string::npos ? "switch_frost_on" : "switch_on"), sw.def->pos); }
        LOGI("INTERRUPTOR activado -> grupo '%s'", sw.def->switchGroupID.c_str());
        triggers_.callGroup(sw.def->switchGroupID);
    }
    return any;
}

void LevelScene::spawnGroupCall(const std::string& g, int mode) {
    auto it = spawnGroups_.find(g);
    if (it == spawnGroups_.end()) return;
    const bool on = (mode == 0 || mode == 2);
    if (!on && mode != 1) return;
    for (int idx : it->second) {
        const auto& b = level_.blocks[idx];
        collision_.setBlockEnabled(idx, on);
        auto sp = spriteOf_.find(&b);
        if (sp != spriteOf_.end() && sp->second) sp->second->setVisible(on && !b.invisible);
    }
    LOGI("GRUPO '%s': %zu bloques %s", g.c_str(), it->second.size(), on ? "aparecen" : "desaparecen");
}

// ---- pausa: PauseLayer de la 1.9c (src/PauseMenu.cpp): pestanas Items/Character/Quests, ranuras rapidas, tira de objetos, OptionsLayer de volumenes.
void LevelScene::openPause() {
    if (paused_ || levelDone_) return;
    paused_ = true;
    if (fanOpen_) closeFan(false);
    fl::Audio::get().pauseAll();                                              // PlayLayer::pauseGame: pausa la musica y los bucles
    fl::Audio::get().effect("PauseMenu_Open", 1.0f);
    if (controls_) controls_->setEnabled(false);
    fl::PauseMenu::Hooks h;
    h.resume = [this]() { closePause(); };
    h.restart = [this]() {                                                    // PauseLayer::onRestart -> resetToStart (el original no recarga la escena; aqui si)
        LOGI("PAUSA reiniciar nivel %s", levelName_.c_str());
        fl::CheckpointSystem::clearSaved(levelName_);                         // Reiniciar empieza el nivel de cero (supuesto)
        if (auto sc = LevelScene::createScene(levelName_)) Director::getInstance()->replaceScene(sc);
    };
    h.quit = [this]() {                                                       // PauseLayer::onQuit -> PlayLayer::onEnd: vuelve al mapa del mundo
        LOGI("PAUSA salir al mapa");
        fl::Audio::get().stopAll();
        fl::menus::goTo(fl::menus::mapScene());
    };
    h.toggleUI = [this]() {                                                   // PauseLayer::hideUI: conmuta el ControlLayer (aqui: controles y HUD)
        const bool vis = !(controls_ && controls_->isVisible());
        if (controls_) controls_->setVisible(vis);
        for (auto hs : hearts_) if (hs) hs->setVisible(vis);
        if (coinLabel_) coinLabel_->setVisible(vis);
        if (slotIcon_) slotIcon_->setVisible(vis && !slotShown_.empty());
        if (slotCount_) slotCount_->setVisible(vis && !slotShown_.empty());
        LOGI("PAUSA UI %s", vis ? "visible" : "oculta");
    };
    h.slotsChanged = [this]() { updateQuickSlotHud(); };
    auto pm = fl::PauseMenu::create(&progress_, [this](const std::string& id) { return iconForItem(id); }, h);
    if (!pm) { paused_ = false; if (controls_) controls_->setEnabled(true); fl::Audio::get().resumeAll(); return; }
    modal_ = pm;
    addChild(modal_, 200);
    LOGI("PAUSA abierta");
}

void LevelScene::closePause() {
    if (!paused_) return;
    paused_ = false;
    fl::Audio::get().saveSettings();
    fl::Audio::get().resumeAll();
    fl::Audio::get().effect("PauseMenu_Close", 1.0f);                         // PauseLayer::onResume:
    if (modal_) { modal_->removeFromParent(); modal_ = nullptr; }
    if (controls_) controls_->setEnabled(true);
    LOGI("PAUSA cerrada");
}

// Toque sintetico por el despachador de eventos de cocos (coordenadas GL del diseno 480x320, origen abajo a la izquierda)
void LevelScene::syntheticTap(const Vec2& gl) {
    const Size v = Director::getInstance()->getVisibleSize();
    Touch touch;
    touch.setTouchInfo(99, gl.x, v.height - gl.y);
    std::vector<Touch*> ts{&touch};
    EventTouch ev;
    ev.setTouches(ts);
    ev.setEventCode(EventTouch::EventCode::BEGAN);
    _eventDispatcher->dispatchEvent(&ev);
    ev.setEventCode(EventTouch::EventCode::ENDED);
    _eventDispatcher->dispatchEvent(&ev);
    LOGI("UI toque sintetico en (%.0f,%.0f)", gl.x, gl.y);
}

// Guion de pruebas con una ventana modal abierta: T<n> toca el hijo con etiqueta n de la ventana (mismo despachador de eventos que un dedo)
void LevelScene::botModal(float dtFrames) {
    if (botIdx_ >= bot_.size()) return;
    BotSeg& sg = bot_[botIdx_];
    if (!botStarted_) {
        botStarted_ = true; botT_ = 0;
        if (sg.tapTag >= 0 && modal_) {
            Node* found = nullptr;
            std::function<void(Node*)> dfs = [&](Node* n) {              // busqueda recursiva por etiqueta (enumerateChildren("//*") no es un patron valido)
                if (found || !n) return;
                if (n->getTag() == sg.tapTag && n->isVisible()) { found = n; return; }
                for (Node* ch : n->getChildren()) dfs(ch);
            };
            dfs(modal_);
            if (found && found->getParent()) {
                const Rect r = found->getBoundingBox();
                syntheticTap(found->getParent()->convertToWorldSpace(r.origin + r.size * 0.5f));
            } else LOGI("BOT modal: no hay hijo con etiqueta %d", sg.tapTag);
        }
    }
    botT_ += dtFrames;
    if (botT_ >= sg.frames) { ++botIdx_; botStarted_ = false; }
}

// ---- boton de accion (ActionButton) y tienda de la bruja (TriggerShop -> PlayLayer::showShop: -> FLShopLayer)
// PlayLayer::registerActionTrigger: al tocar la caja del jugador un ActionTrigger aparece el boton en 'buttonPosition' (sprite de tienda para TriggerShop);
// al salir de la caja se desvanece. Tocar el boton -> pushActionButton -> showShop. Fundido y vaiven del boton: aproximados (el original usa tres acciones).
void LevelScene::updateActionButton() {
    if (backdrop_) return;
    if (!actionBtn_ || shops_.empty()) return;
    const Vec2 pp = player_.position();
    const fl::Box pb{pp.x - fl::Player::kWidth / 2, pp.y - fl::Player::kHeight / 2, pp.x + fl::Player::kWidth / 2, pp.y + fl::Player::kHeight / 2};
    const fl::TriggerDef* inside = nullptr;
    if (!player_.dead() && !levelDone_) {
        for (const fl::TriggerDef* t : shops_) {
            const float hw = 57.0f * t->scale.x * 0.5f, hh = 57.0f * t->scale.y * 0.5f;
            if (pb.l < t->pos.x + hw && pb.r > t->pos.x - hw && pb.b < t->pos.y + hh && pb.t > t->pos.y - hh) { inside = t; break; }
        }
    }
    if (inside && activeShop_ != inside) {
        activeShop_ = inside;
        actionBtn_->stopAllActions();
        actionBtn_->setPosition(inside->buttonPos);
        actionBtn_->setVisible(true);
        actionBtn_->setOpacity(0); actionBtn_->setScale(0.3f);
        actionBtn_->runAction(FadeIn::create(0.4f));
        actionBtn_->runAction(ScaleTo::create(0.3f, 1.0f));
        actionBtn_->runAction(RepeatForever::create(Sequence::create(EaseInOut::create(MoveBy::create(0.6f, Vec2(0, 6.0f)), 2.0f), EaseInOut::create(MoveBy::create(0.6f, Vec2(0, -6.0f)), 2.0f), nullptr)));
        LOGI("ACCION boton de tienda mostrado en (%.0f,%.0f)", inside->buttonPos.x, inside->buttonPos.y);
    } else if (!inside && activeShop_) {
        activeShop_ = nullptr;
        actionBtn_->stopAllActions();
        actionBtn_->runAction(Sequence::create(FadeOut::create(0.3f), Hide::create(), nullptr));
        LOGI("ACCION boton de tienda oculto");
    }
    if (controls_) {
        if (activeShop_ && actionBtn_->isVisible()) {
            const Rect bb = actionBtn_->getBoundingBox();
            const Vec2 o = world_->convertToWorldSpace(bb.origin);
            controls_->setActionRect(Rect(o.x - 8.0f, o.y - 8.0f, bb.size.width * zoom_ + 16.0f, bb.size.height * zoom_ + 16.0f), true);
        } else controls_->setActionRect(Rect::ZERO, false);
    }
}

// PlayLayer::pushActionButton: tipo 3 (tienda) -> showShop:
bool LevelScene::actionTap() {
    if (!activeShop_ || paused_) return false;
    openShop(*activeShop_);
    return true;
}

void LevelScene::openShop(const fl::TriggerDef& t) {
    if (paused_) return;
    paused_ = true;                                               // showShop: -> onExit del PlayLayer: el mundo se detiene
    if (controls_) controls_->setEnabled(false);
    fl::ShopLayer::Host h;
    h.coins = [this]() { return progress_.coins; };
    h.withdraw = [this](int n) {                                  // GameManager::withdrawGold:
        if (n > progress_.coins) return false;
        progress_.coins -= n; progress_.save(); updateCoins();
        return true;
    };
    h.itemCount = [this](const std::string& id) { return progress_.itemCount(id); };
    h.isPicked = [this](const std::string& k) { return progress_.unique.count(k) > 0; };
    h.addToInventory = [this](const fl::ShopEntry& e) {           // ItemManager::addToInventory:
        ++progress_.inventory[e.itemID];
        progress_.autoSlot(e.itemID);                                 // ItemManager::pickedUpNewItem:
        if (!e.uniqueID.empty() && e.uniqueID != "0") progress_.unique.insert(e.uniqueID);
        progress_.save();
        LOGI("TIENDA inventario: %s x%d", e.itemID.c_str(), progress_.itemCount(e.itemID));
    };
    h.closed = [this]() {                                         // FLShopLayer::closeShop: resumeGame
        modal_ = nullptr;
        paused_ = false;
        if (controls_) controls_->setEnabled(true);
        updateCoins();
        LOGI("TIENDA cerrada: oro=%d", progress_.coins);
        if (!progress_.itemTutShown) {                                // GameManager::showItemTut: una sola vez (el valor inicial de la bandera es un supuesto)
            progress_.itemTutShown = true; progress_.save();
            showTutorial("tutorial_item.png", "0");
        }
    };
    h.log = [](const std::string& m) { LOGI("TIENDA %s", m.c_str()); };
    h.sound = [](const std::string& n) { fl::Audio::get().effect(n, 1.0f); };
    auto layer = fl::ShopLayer::create(t, fl::buildShopEntries(t, progress_.inventory), h);
    if (!layer) { paused_ = false; if (controls_) controls_->setEnabled(true); return; }
    modal_ = layer;
    addChild(layer, 250);
}

// PlayLayer::playerDied: -> resetLevel: -> resetObject de cada objeto del nivel que no tenga skipReset (los puntos de control ya activados lo tienen):
// enemigos (vida, posicion, orden), bloques que aparecen por grupo, plataformas moviles, interruptores, trampas, objetos y destructibles, y triggers.
// Los puntos de control, el oro, los objetos unicos recogidos, el clima y los limites de camara no se tocan.
void LevelScene::resetWorld() {
    auto cache = SpriteFrameCache::getInstance();
    for (auto& kv : spriteOf_) {                                   // aspecto inicial de cada bloque (BaseGameEntity::resetObject)
        const fl::BlockDef* b = kv.first; Sprite* sp = kv.second;
        if (!sp || b->type == "checkpoint") continue;
        sp->stopAllActions();
        sp->setPosition(b->pos);
        if (auto fr = cache->getSpriteFrameByName(b->texture)) sp->setSpriteFrame(fr);
        sp->setVisible(!b->invisible);
        sp->setOpacity(b->hasTint ? b->opacity : 255);
    }
    collision_.resetEnabled(level_);
    for (const auto& g : spawnGroups_)                             // los bloques que aparecen por grupo vuelven a estar ocultos
        for (int idx : g.second) {
            const auto& b = level_.blocks[idx];
            if (!b.spawnedByTrigger) continue;
            auto it = spriteOf_.find(&b);
            if (it != spriteOf_.end() && it->second) it->second->setVisible(false);
        }
    moving_.resetAll();
    movables_.reset();
    locks_.reset();
    shaky_.reset();
    rolling_.reset();
    fireflies_.reset();
    if (camMove_.active) { const bool cine = camMove_.d && camMove_.d->cinematic; camMove_ = CamMove(); if (cine) { showBars(false); if (controls_) { controls_->setEnabled(true); controls_->setVisible(true); } } if (skipBtn_) skipBtn_->setVisible(false); }
    for (auto& sw : switches_) sw.on = false;
    projectiles_.clear();
    traps_.reset(level_);
    items_.reset(level_);
    enemies_.reset(level_);
    triggers_.reset();
    if (bossBar_) { bossBar_->stopAllActions(); bossBar_->setVisible(false); bossBar_->setScaleX(bossBarScale_); }
    fl::Audio::get().stopAllLoops();                               // PlayLayer::playerDied: stopAllLoopedSounds
    fl::Audio::get().fadeMusic(true);
    LOGI("MUNDO reiniciado: enemigos=%d objetos=%d trampas=%zu", enemies_.count(), items_.itemCount(), traps_.count());
}

// ---- DialogLayer (verificado en el binario): paginas del grupo 'passGroup' ordenadas por 'order'; barra negra de 420x100 con opacidad 150; texto a (240,110) que aparece
// en 0.5 s; indicador azul abajo en (240,20) (flecha si hay mas paginas, cuadrado en la ultima). Un toque mientras el texto aparece lo muestra entero; con el texto completo
// pasa a la pagina siguiente (FL_Dialog_Next) o termina (OOT_Dialogue_Done), y entonces llama a 'endCall' y al grupo del trigger. Traga todos los toques; el mundo sigue corriendo.
// Aproximado: posicion y color de la barra, tipo de letra (bigFont salvo 'chat'), anchura (400) y movimiento de la flecha.
void LevelScene::startDialog(const fl::TriggerDef& d) {
    if (dlg_.root || d.passGroup.empty() || d.passGroup == "0") return;
    std::vector<const fl::TextDef*> ts;
    for (const auto& t : level_.texts) if (t.group == d.passGroup) ts.push_back(&t);
    if (ts.empty()) { LOGI("DIALOGO sin textos en el grupo '%s'", d.passGroup.c_str()); return; }
    std::stable_sort(ts.begin(), ts.end(), [](const fl::TextDef* a, const fl::TextDef* b) { return a->order < b->order; });
    dlg_ = Dialog();
    for (auto t : ts) dlg_.pages.push_back((t->chat ? "c:" : "b:") + t->text);
    dlg_.endCall = d.endCall; dlg_.callGroup = d.spawnGroupID;
    const Size vs = Director::getInstance()->getVisibleSize();
    dlg_.root = Node::create();
    addChild(dlg_.root, 300);
    auto bar = LayerColor::create(Color4B(0, 0, 0, 150), 420.0f, 100.0f);
    bar->setIgnoreAnchorPointForPosition(false);
    bar->setAnchorPoint(Vec2(0.5f, 0.5f));
    bar->setPosition(Vec2(vs.width / 2, 110.0f));
    bar->setOpacity(0);
    bar->runAction(FadeTo::create(0.5f, 150));
    dlg_.root->addChild(bar, -1);
    for (const char* n : {"bluearrow.png", "bluesquare.png"}) {
        Sprite* s = Sprite::create(n);
        if (!s) continue;
        s->setScale(2.0f);                                           // los dos archivos existen solo en sd (en el original, 1x); con factor de contenido 2 salen a mitad de tamano
        s->setPosition(Vec2(vs.width / 2, 20.0f));
        s->setOpacity(0);
        dlg_.root->addChild(s);
        if (n[4] == 'a') dlg_.arrow = s; else dlg_.square = s;
    }
    auto l = EventListenerTouchOneByOne::create();
    l->setSwallowTouches(true);
    l->onTouchBegan = [](Touch*, Event*) { return true; };
    l->onTouchEnded = [this](Touch*, Event*) { dialogTap(); };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(l, dlg_.root);
    if (controls_) controls_->setEnabled(false);                       // el dialogo traga los toques (prioridad -1)
    LOGI("DIALOGO abierto: %zu paginas (grupo '%s')", dlg_.pages.size(), d.passGroup.c_str());
    if (d.startCall != "0" && !d.startCall.empty()) triggers_.callGroup(d.startCall);
    dialogShowPage();
}

void LevelScene::dialogShowPage() {
    if (!dlg_.root || dlg_.idx >= dlg_.pages.size()) return;
    const std::string& raw = dlg_.pages[dlg_.idx];
    const bool chat = raw.compare(0, 2, "c:") == 0;
    const std::string text = raw.substr(2);
    if (dlg_.text) dlg_.text->removeFromParent();
    dlg_.text = fl::makeRichLabel(text, chat ? "chatFont" : "bigFont", 400.0f, Color3B::WHITE, TextHAlignment::CENTER);
    dlg_.fadeDone = false;
    if (dlg_.text) {
        const Size vs = Director::getInstance()->getVisibleSize();
        dlg_.text->setPosition(Vec2(vs.width / 2, 110.0f));
        dlg_.text->setOpacity(0);
        dlg_.text->runAction(Sequence::create(FadeIn::create(0.5f), CallFunc::create([this]() { dlg_.fadeDone = true; }), nullptr));
        dlg_.root->addChild(dlg_.text);
    } else dlg_.fadeDone = true;
    const bool last = dlg_.idx + 1 >= dlg_.pages.size();
    for (Sprite* s : {dlg_.arrow, dlg_.square}) if (s) { s->stopAllActions(); s->setOpacity(0); }
    if (Sprite* ind = last ? dlg_.square : dlg_.arrow) ind->runAction(Sequence::create(DelayTime::create(0.5f), FadeIn::create(0.3f), nullptr));
    if (dlg_.idx > 0) fl::Audio::get().effect("FL_Dialog_Next", 1.0f);
}

void LevelScene::dialogTap() {
    if (!dlg_.root) return;
    if (!dlg_.fadeDone) {                                               // TextArea::showAll
        if (dlg_.text) { dlg_.text->stopAllActions(); dlg_.text->setOpacity(255); }
        dlg_.fadeDone = true;
        return;
    }
    if (dlg_.idx + 1 >= dlg_.pages.size()) { fl::Audio::get().effect("OOT_Dialogue_Done", 1.0f); dialogClose(); return; }
    ++dlg_.idx;
    dialogShowPage();
}

void LevelScene::dialogClose() {
    const std::string endCall = dlg_.endCall, cg = dlg_.callGroup;
    if (dlg_.root) { dlg_.root->removeFromParent(); }
    dlg_ = Dialog();
    if (controls_ && !paused_) controls_->setEnabled(true);
    LOGI("DIALOGO cerrado");
    if (!endCall.empty() && endCall != "0") triggers_.callGroup(endCall);
    if (!cg.empty() && cg != "0") triggers_.callGroup(cg);
}

// ---- TutorialPopup (verificado): capa negra de opacidad 150, imagen al centro, boton de cerrar (Button_Exit) en la esquina superior izquierda de la imagen
// (-190, alto/2 - 35 respecto al centro); FLAlertLayer::show la hace aparecer con escala 0,1 -> 1 y rebote elastico. Al cerrar, TETutorialPopup::doFinishCall llama a su grupo
// (spawnGroupID) con activar+despertar. Aproximado: duracion del rebote, y que el mundo sigue corriendo con los controles desactivados.
void LevelScene::tutorialPopup(const fl::TriggerDef& d) { showTutorial(d.tutorialImage, d.spawnGroupID); }

// Player::switchStance [V]: al cambiar de elemento el emisor del NUEVO elemento (frostParticle.plist / fireParticle.plist: rafaga de 0,05 s, hasta 50 particulas
// que salen en todas direcciones a ~150 y se encogen, mezcla aditiva) se reinicia en la posicion del jugador; el sprite del elemento anterior se queda
// visible con mezcla aditiva y se desvanece (CCActionTween) mientras el nuevo entra, y deactivateStroke/fadeOutStroke apagan el contorno. Aqui el resplandor
// es un duplicado aditivo del sprite nuevo, tenido con el color del elemento, que se desvanece en 0,35 s (el contorno exacto no se pudo reconstruir) [I].
void LevelScene::stanceSwitchEffect(fl::Stance now) {
    if (backdrop_) return;
    const bool frost = now == fl::Stance::Frost;
    if (auto ps = fl::createParticle(frost ? "frostParticle.plist" : "fireParticle.plist")) {
        ps->setPosition(player_.position());
        ps->setAutoRemoveOnFinish(true);
        world_->addChild(ps, 30000);
    }
    if (Sprite* sp = player_.sprite()) {
        if (Node* par = sp->getParent()) {
            if (auto g = Sprite::createWithSpriteFrame(sp->getSpriteFrame())) {
                g->setPosition(sp->getPosition()); g->setFlippedX(sp->isFlippedX()); g->setScale(sp->getScale() * 1.12f);
                g->setBlendFunc(BlendFunc::ADDITIVE);
                g->setColor(frost ? Color3B(60, 190, 255) : Color3B(255, 150, 40));
                g->setOpacity(220);
                par->addChild(g, sp->getLocalZOrder() - 1);
                g->runAction(Sequence::create(FadeOut::create(0.35f), RemoveSelf::create(), nullptr));
            }
        }
    }
    LOGI("POSTURA efecto de cambio: %s", frost ? "Hielo" : "Fuego");
}

// ------------------------------------------------------------------------------------------------ camara guiada (cinematicas)
// PlayLayer::startCameraMove:FromTrigger:Skippable: -> TriggerCameraMove (ver docs/DEV_NOTES.md, Milestone 24). El 'cameraTarget' parte del centro de la vista y recorre los puntos
// (espera, llamada al grupo, MoveTo con suavizado); el ultimo punto da espera, grupo y duracion del regreso al jugador. Cinematica: freezeActor del jugador + barras negras
// (showBlackBars) y UI desactivada; fadeEnding: funde en vez de volver; saltar (skipCameraMove): funde, llama a TODOS los grupos y deja la camara en el jugador.
static float camEase(const std::string& e, float u) {
    if (e == "In") return u * u;
    if (e == "Out") return 1.0f - (1.0f - u) * (1.0f - u);
    if (e == "InOut") return u * u * (3.0f - 2.0f * u);
    return u;                                                                   // resto de suavizados: lineal [supuesto]
}

void LevelScene::showBars(bool on) {
    if (!barTop_ || !barBottom_ || on == barsOn_) return;
    barsOn_ = on;
    const Size vs = Director::getInstance()->getVisibleSize();
    const float h = barTop_->getContentSize().height;
    barTop_->stopAllActions(); barBottom_->stopAllActions();
    barTop_->setVisible(true); barBottom_->setVisible(true);
    // ControlLayer::showBlackBars: dos barras que entran/salen con CCEaseInOut; altura y duracion no se extrajeron [supuesto: 40 puntos, 0,5 s]
    barTop_->runAction(EaseInOut::create(MoveTo::create(0.5f, Vec2(0, on ? vs.height - h : vs.height)), 2.0f));
    barBottom_->runAction(EaseInOut::create(MoveTo::create(0.5f, Vec2(0, on ? 0.0f : -h)), 2.0f));
}

void LevelScene::cameraMove(const fl::TriggerDef& d) {
    if (d.camPoints.empty() || backdrop_ || levelDone_ || player_.dead()) return;
    if (camMove_.active && camMove_.d && camMove_.d->cinematic && !d.cinematic) {          // una cinematica da paso a una camara sin cinematica (startElevator -> moveElevator): vuelven barras y controles
        showBars(false);
        if (controls_) { controls_->setEnabled(true); controls_->setVisible(true); }
    }
    CamMove c; c.active = true; c.d = &d;
    const fl::ViewInfo v = currentView();
    c.pos = c.from = v.bottomLeft + Vec2(v.size.width * 0.5f, v.size.height * 0.5f);
    for (size_t i = 0; i + 1 < d.camPoints.size(); ++i) {
        const auto& p = d.camPoints[i];
        CamStep s; s.delay = p.delay; s.dur = p.duration; s.group = p.group; s.ease = p.ease; s.move = true; s.to = p.pos;
        c.steps.push_back(s);
    }
    {   // ultimo punto: espera + grupo + (volver al jugador durante 'duration', salvo dontReturnToPlayer / fadeEnding)
        const auto& p = d.camPoints.back();
        CamStep s; s.delay = p.delay; s.dur = p.duration; s.group = p.group; s.ease = p.ease; s.ret = !d.dontReturnToPlayer && !d.fadeEnding;
        c.steps.push_back(s);
    }
    camMove_ = c; ++camGen_;
    if (d.cinematic) { showBars(true); if (controls_) { controls_->setEnabled(false); controls_->setVisible(false); } }       // setUIDeactivatedFull + freezeActor
    if (skipBtn_) skipBtn_->setVisible(!d.unskippable);                         // showSkipButton si el trigger es saltable
    LOGI("CAMARA GUIADA empieza: %zu pasos, cinematica=%d, saltable=%d, fundido=%d", camMove_.steps.size(), d.cinematic ? 1 : 0, d.unskippable ? 0 : 1, d.fadeEnding ? 1 : 0);
}

void LevelScene::stopCameraMove(const fl::TriggerDef& d) {
    if (!camMove_.active) return;
    if (d.stopCM) { LOGI("CAMARA GUIADA parada"); endCamMove(false); return; }
    if (d.pauseCM) { camMove_.paused = true; LOGI("CAMARA GUIADA en pausa"); }
    if (d.resumeCM) { camMove_.paused = false; LOGI("CAMARA GUIADA reanudada"); }
}

void LevelScene::endCamMove(bool viaFade) {
    if (!camMove_.active) return;
    const bool cine = camMove_.d && camMove_.d->cinematic;
    auto finalize = [this, cine]() {                                            // cameraMoveFinished / cameraMoveFade
        camMove_ = CamMove();
        if (cine) { showBars(false); if (controls_) { controls_->setEnabled(true); controls_->setVisible(true); } }
        if (skipBtn_) skipBtn_->setVisible(false);
    };
    if (viaFade) {
        camMove_.fading = true;
        fadeAndRun(1.0f, 1.0f, [this, finalize]() { finalize(); updateCamera(1.0f, true); });
    } else finalize();
    LOGI("CAMARA GUIADA termina (%s)", viaFade ? "con fundido" : "directa");
}

void LevelScene::skipCamMove() {
    if (!camMove_.active || camMove_.skipping || !camMove_.d || camMove_.d->unskippable) return;
    camMove_.skipping = true; camMove_.fading = true;
    const fl::TriggerDef* d = camMove_.d;
    LOGI("CAMARA GUIADA saltada");
    fadeAndRun(1.0f, 1.0f, [this, d]() {                                       // executeSkipCameraMove + activateAllGroups + cameraMoveFade
        for (const auto& p : d->camPoints) if (!p.group.empty() && p.group != "0") triggers_.callGroup(p.group);
        const bool cine = d->cinematic;
        camMove_ = CamMove();
        if (cine) { showBars(false); if (controls_) { controls_->setEnabled(true); controls_->setVisible(true); } }
        if (skipBtn_) skipBtn_->setVisible(false);
        updateCamera(1.0f, true);
    });
}

void LevelScene::updateCamMove(float dt) {
    CamMove& c = camMove_;
    if (!c.active || c.paused || c.fading) return;
#ifdef FL_DEBUG_HOOKS
    { static float acc = 0; acc += dt; if (acc > 1.0f) { acc = 0; LOGI("CAMGUIADA_DIAG paso=%zu fase=%d pos=(%d,%d) camBL=(%d,%d) lim L%d B%d R%d T%d", c.idx, c.phase, (int)c.pos.x, (int)c.pos.y, (int)camBL_.x, (int)camBL_.y, (int)limL_, (int)limB_, (int)limR_, (int)limT_); } }
#endif
    while (c.idx < c.steps.size()) {
        CamStep& s = c.steps[c.idx];
        if (c.phase == 0) {                                                     // TriggerCameraMove::getActionBasic: llamada al grupo y luego espera
            if (!s.group.empty() && s.group != "0") {
                const unsigned gen = camGen_;
                const std::string grp = s.group;                                // 's' apunta a camMove_.steps: la llamada puede sustituirlo por la camara guiada siguiente (moveElevator)
                triggers_.callGroup(grp);
                if (gen != camGen_) return;                                     // se encadeno otra camara: esta ya no existe
            }
            c.phase = 1; c.t = 0;
        }
        if (c.phase == 1) {
            c.t += dt; dt = 0;
            if (c.t < s.delay) return;
            dt = c.t - s.delay; c.t = 0;
            c.from = c.pos;
            if (s.ret) s.to = player_.position();                              // getActionToPos: hacia donde esta el jugador ahora
            c.phase = (s.move || s.ret) ? 2 : 3;
        }
        if (c.phase == 2) {
            c.t += dt; dt = 0;
            const float u = s.dur <= 0 ? 1.0f : std::min(1.0f, c.t / s.dur);
            c.pos = c.from + (s.to - c.from) * camEase(s.ease, u);
            if (u < 1.0f) return;
            dt = c.t - std::max(0.0f, s.dur);
        }
        ++c.idx; c.phase = 0; c.t = 0;
    }
    endCamMove(c.d && c.d->fadeEnding);
}

void LevelScene::showTutorial(const std::string& image, const std::string& callGroup) {
    if (tut_ || image.empty()) return;
    const Size vs = Director::getInstance()->getVisibleSize();
    const auto prev = Texture2D::getDefaultAlphaPixelFormat();
    Texture2D::setDefaultAlphaPixelFormat(backend::PixelFormat::RGBA8888);             // TutorialPopup::initWithFile: carga la imagen en 8888
    Sprite* img = nullptr;
    const size_t dot = image.rfind('.');
    const std::string hd = dot == std::string::npos ? image : image.substr(0, dot) + "-hd" + image.substr(dot);
    for (const std::string& f : {hd, image}) if (FileUtils::getInstance()->isFileExist(f)) { img = Sprite::create(f); if (img) break; }
    Texture2D::setDefaultAlphaPixelFormat(prev);
    if (!img) { LOGI("TUTORIAL falta la imagen '%s'", image.c_str()); if (!callGroup.empty() && callGroup != "0") triggers_.callGroup(callGroup); return; }
    auto root = LayerColor::create(Color4B(0, 0, 0, 0), vs.width, vs.height);
    root->runAction(FadeTo::create(0.3f, 150));
    auto inner = Node::create();
    inner->setPosition(Vec2(vs.width / 2, vs.height / 2));
    inner->setScale(0.1f);
    inner->runAction(EaseElasticOut::create(ScaleTo::create(0.8f, 1.0f), 0.5f));
    root->addChild(inner);
    inner->addChild(img);                                                              // imagen centrada en el nodo
    Sprite* close = Sprite::createWithSpriteFrameName("Button_Exit.png");
    if (close) { close->setPosition(Vec2(-190.0f, img->getContentSize().height / 2 - 35.0f)); close->setTag(77); inner->addChild(close, 2); }
    auto l = EventListenerTouchOneByOne::create();
    l->setSwallowTouches(true);
    l->onTouchBegan = [](Touch*, Event*) { return true; };
    l->onTouchEnded = [this, callGroup, close](Touch* t, Event*) {
        if (!tut_ || !close) return;
        Rect r = close->getBoundingBox();
        r.origin.x -= 6; r.origin.y -= 6; r.size.width += 12; r.size.height += 12;
        if (r.containsPoint(close->getParent()->convertToNodeSpace(t->getLocation()))) closeTutorial(callGroup);
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(l, root);
    addChild(root, 310);
    tut_ = root;
    if (controls_) controls_->setEnabled(false);
    LOGI("TUTORIAL abierto: %s", image.c_str());
}

void LevelScene::closeTutorial(const std::string& callGroup) {
    if (tut_) { tut_->removeFromParent(); tut_ = nullptr; }
    if (controls_ && !paused_ && !dlg_.root) controls_->setEnabled(true);
    LOGI("TUTORIAL cerrado");
    if (!callGroup.empty() && callGroup != "0") triggers_.callGroup(callGroup);
}

// ---- Objetos usables. ItemManager: un usable nuevo va a la primera ranura libre (3); tocar el hueco rapido usa el objeto activo (ControlLayer::releasedItemTouch ->
// FLItemButton::activateItem -> ItemManager::useItem:). canUseItem: la pocion solo si falta salud. Los consumibles gastan una unidad.
// Efectos (ItemManager::activateItemEffect:): pocion = salud completa; kItemTimeWarp = el mundo a la mitad de velocidad durante 8 s (el jugador no); bomba elemental = danio a los
// enemigos a menos de 200 con onda de color. Aproximado: la bomba usa un cuadrado de 200 en vez de un circulo, y el tiempo ralentizado afecta tambien a los proyectiles del jugador.
// Pendiente: el menu de seleccion (mantener pulsado el hueco: ItemSelectLayer) para elegir y reordenar las tres ranuras.
std::string LevelScene::iconForItem(const std::string& id) {
    auto it = itemIcons_.find(id);
    if (it != itemIcons_.end()) return it->second;
    std::string icon;
    auto fu = FileUtils::getInstance();
    if (fu->isFileExist("data/ShopItems.plist")) {
        ValueMap root = fu->getValueMapFromFile("data/ShopItems.plist");
        auto e = root.find(id);
        if (e != root.end() && e->second.getType() == Value::Type::MAP) {
            const ValueMap& m = e->second.asValueMap();
            auto rk = m.find("ranks");
            if (rk != m.end() && rk->second.getType() == Value::Type::MAP) {
                auto r = rk->second.asValueMap().find("01");
                if (r != rk->second.asValueMap().end() && r->second.getType() == Value::Type::MAP) { auto i = r->second.asValueMap().find("iconName"); if (i != r->second.asValueMap().end()) icon = i->second.asString(); }
            }
        }
    }
    if (icon.empty() || !SpriteFrameCache::getInstance()->getSpriteFrameByName(icon)) icon = "icon_none.png";
    itemIcons_[id] = icon;
    return icon;
}

void LevelScene::updateQuickSlotHud() {
    if (backdrop_) return;
    if (!controls_) return;
    const std::string id = progress_.activeSlot();
    const int n = id.empty() ? 0 : progress_.itemCount(id);
    if (!slotIcon_) {
        slotIcon_ = Sprite::createWithSpriteFrameName("icon_none.png");
        if (slotIcon_) { slotIcon_->setScale(0.45f); slotIcon_->setPosition(controls_->itemCenter()); addChild(slotIcon_, 61); slotIcon_->setVisible(false); }
        for (const char* f : {"goldFont-hd.fnt", "goldFont.fnt"}) { if (FileUtils::getInstance()->isFileExist(f)) { slotCount_ = Label::createWithBMFont(f, "0"); if (slotCount_) break; } }
        if (slotCount_) { slotCount_->setScale(0.5f); slotCount_->setAnchorPoint(Vec2(1.0f, 0.0f)); slotCount_->setPosition(controls_->itemCenter() + Vec2(20.0f, -18.0f)); addChild(slotCount_, 62); slotCount_->setVisible(false); }
    }
    if (id == slotShown_ && n == slotCountShown_) return;
    slotShown_ = id; slotCountShown_ = n;
    if (slotIcon_) {
        slotIcon_->setVisible(!id.empty());
        if (!id.empty()) if (auto fr = SpriteFrameCache::getInstance()->getSpriteFrameByName(iconForItem(id))) slotIcon_->setSpriteFrame(fr);
    }
    if (slotCount_) { slotCount_->setVisible(!id.empty()); slotCount_->setString(std::to_string(n)); }
}

void LevelScene::useQuickItem() {
    const std::string id = progress_.activeSlot();
    if (id.empty()) { LOGI("OBJETO hueco rapido vacio"); return; }
    if (progress_.itemCount(id) <= 0) { for (auto& q : progress_.quickSlots) if (q == id) q.clear(); return; }
    if (id == "kItemHealthPotion" && player_.health() >= fl::Player::kMaxHealth) { LOGI("OBJETO %s: salud completa, no se usa", id.c_str()); return; }      // canUseItem:
    if (player_.dead() || playerLocked_ || levelDone_) return;
    progress_.consumeOne(id);
    progress_.save();
    LOGI("OBJETO usado: %s (quedan %d)", id.c_str(), progress_.itemCount(id));
    if (id == "kItemHealthPotion") {
        player_.heal(fl::Player::kMaxHealth);
        updateHearts();
    } else if (id == "kItemTimeWarp") {
        warpScale_ = 0.5f; warpT_ = 8.0f; player_.setGhost(true); weather_.flash();      // activateItemEffect: estela del jugador + lightningFlash
    } else if (id == "kItemElementalBomb") {
        const Vec2 pp = player_.position();
        const bool fire = player_.stance() == fl::Stance::Fire;
        const int n = enemies_.hit(fl::Box{pp.x - 200, pp.y - 200, pp.x + 200, pp.y + 200}, 2, 0, fire ? 2 : 3);
        auto wave = DrawNode::create();
        wave->drawCircle(Vec2::ZERO, 200.0f, 0, 48, false, fire ? Color4F(1, 0.2f, 0.1f, 0.9f) : Color4F(0.2f, 0.5f, 1, 0.9f));
        wave->setPosition(pp); wave->setScale(0.1f);
        world_->addChild(wave, 20001);
        wave->runAction(Sequence::create(Spawn::create(ScaleTo::create(0.5f, 1.0f), FadeOut::create(0.5f), nullptr), RemoveSelf::create(), nullptr));
        LOGI("OBJETO bomba elemental: %d enemigo(s) alcanzado(s)", n);
    }
    updateQuickSlotHud();
}

// PlayLayer::playSound:forObject: volumen segun la distancia al centro de la vista
void LevelScene::sfx(const std::string& name, const Vec2& at) { fl::Audio::get().effectAt(name, at, cam_, zoom_); }

// TriggerEventSound (campos inferidos de los datos y de GameSoundManager::playLoopedSound:ID:Duration:Gain:FadeIn:FadeOut:BG:):
// pauseBGMusic / resumeBGMusic bajan o suben la musica; con identificador de sonido, toggleON arranca el bucle y si no lo detiene.
void LevelScene::soundEvent(const fl::TriggerDef& d) {
    auto& au = fl::Audio::get();
    if (d.pauseBG) au.fadeMusic(false);
    if (d.resumeBG) au.fadeMusic(true);
    if (d.soundID != "0" && !d.soundID.empty()) {
        if (d.toggleOn) au.playLoop(d.soundID, d.soundName, d.targetVolume, d.fade, d.soundBG);
        else au.stopLoop(d.soundID, d.fade);
    } else if (d.toggleOn && d.soundName != "0" && !d.soundName.empty()) au.effect(d.soundName, d.targetVolume);
}

void LevelScene::updateCoins() {
    if (backdrop_) return;
    if (!coinLabel_ || progress_.coins == shownCoins_) return;
    shownCoins_ = progress_.coins;
    coinLabel_->setString(std::to_string(shownCoins_));
}

// Aviso de objeto unico: el texto del grupo 'itemText' del nivel ("You picked up the <cg>Heart of Fire!</c>"); 3 s con fundido (duracion supuesta).
void LevelScene::showItemText(const std::string& title) {
    if (!itemText_) return;
    std::string raw;
    for (const auto& t : level_.texts) if (t.group == "itemText") { raw = t.text; break; }
    if (raw.empty()) raw = "You picked up the " + title + "!";
    std::string s;
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '<') { const size_t e = raw.find('>', i); if (e != std::string::npos) { i = e; continue; } }
        s += raw[i];
    }
    itemText_->stopAllActions();
    itemText_->setString(s);
    itemText_->setOpacity(0);
    itemText_->runAction(Sequence::create(FadeIn::create(0.4f), DelayTime::create(3.0f), FadeOut::create(0.5f), nullptr));
    LOGI("OBJETO aviso: %s", s.c_str());
}

void LevelScene::updateHearts() {
    if (backdrop_) return;
    const int hp = player_.health();
    if (hp == shownHealth_) return;
    shownHealth_ = hp;
    for (size_t i = 0; i < hearts_.size(); ++i) {
        const int q = std::max(0, std::min(4, hp - static_cast<int>(i) * 4));
        char name[40];
        snprintf(name, sizeof name, "FLHeart_%02d_001.png", q);
        if (auto fr = SpriteFrameCache::getInstance()->getSpriteFrameByName(name)) hearts_[i]->setSpriteFrame(fr);
    }
}

void LevelScene::updateHud() {
    char buf[220];
    if (playerReady_)
        snprintf(buf, sizeof buf, "%s  cam(%.0f,%.0f) z%.2f  p(%.0f,%.0f) v(%.1f,%.1f) %s  [top-centre: col %s]", level_.name.c_str(), cam_.x, cam_.y,
                 zoom_, player_.position().x, player_.position().y, player_.vx(), player_.vy(), player_.onGround() ? "ground" : "air",
                 showDebug_ ? "ON" : "off");
    else
        snprintf(buf, sizeof buf, "%s  cam(%.0f,%.0f) zoom %.2f  sprites %d", level_.name.c_str(), cam_.x, cam_.y, zoom_, sprites_);
    hud_->setString(buf);
}

void LevelScene::buildDebugOverlay() {
    debug_ = Node::create();
    debug_->setVisible(false);
    world_->addChild(debug_, 10000);
    auto dn = DrawNode::create();
    debug_->addChild(dn);

    // bloques con colision: rectangulo orientado = contorno del sprite; 'curved' = su polilinea
    for (const auto& b : level_.blocks) {
        if (b.type == "disabled" || b.type == "light" || b.type == "particle") continue;
        const Color4F col = debugColor(b.type);
        if (b.type == "curved" && b.points.size() >= 2) {
            for (size_t i = 0; i + 1 < b.points.size(); ++i) dn->drawLine(b.points[i], b.points[i + 1], col);
            for (const auto& p : b.points) dn->drawDot(p, 2.5f, col);
            continue;
        }
        // rectangulo del sprite: usa el tamano del frame y la escala/rotacion del bloque
        auto fr = SpriteFrameCache::getInstance()->getSpriteFrameByName(b.texture);
        if (!fr) continue;
        const float comp = sheets_.count(b.sheet) ? sheets_[b.sheet].comp : 1.0f;
        const Size cs = fr->getOriginalSize();
        const float hw = cs.width * b.scale.x * comp / 2, hh = cs.height * b.scale.y * comp / 2;
        const float a = -b.rotation * 3.14159265f / 180.0f;                  // rotacion horaria en cocos2d
        const float ca = std::cos(a), sa = std::sin(a);
        Vec2 c[4] = {Vec2(-hw, -hh), Vec2(hw, -hh), Vec2(hw, hh), Vec2(-hw, hh)};
        for (auto& p : c) p = b.pos + Vec2(p.x * ca - p.y * sa, p.x * sa + p.y * ca);
        dn->drawPoly(c, 4, true, col);
    }
    // NPC y triggers: marcadores (los tamanos reales de trigger dependen del codigo original: no se inventan)
    for (const auto& n : level_.npcs) {
        dn->drawSolidCircle(n.pos, 14, 0, 12, Color4F(1.0f, 0.5f, 0.0f, 0.55f));
        auto l = Label::createWithSystemFont(n.type, "sans-serif", 11);
        l->setPosition(n.pos + Vec2(0, 24));
        debug_->addChild(l);
    }
    for (const auto& t : level_.triggers) {
        dn->drawRect(t.pos - Vec2(6, 6), t.pos + Vec2(6, 6), Color4F(0.7f, 0.5f, 1.0f, 0.9f));
    }
    dn->drawSolidCircle(level_.spawn, 10, 0, 12, Color4F(0.2f, 1.0f, 0.2f, 0.9f));
    for (const auto& p : explorePts_) dn->drawDot(p, 3.0f, Color4F(0.0f, 1.0f, 1.0f, 0.8f));      // puntos alcanzados por el explorador
}




// ---- abanico de objetos del HUD. VERIFICADO (ControlLayer::initWithColor:/startItemTimer/showItemSelectMenu/hideItemSelectMenu/releasedItemTouch:):
// mantener 0,2 s el boton de objeto muestra las ranuras 1..3 a -125 en x, en diagonal (-88,39 ; -88,39) y -125 en y respecto del boton, escala x1,2 del boton;
// entran con MoveTo 0,15 s (EaseExponentialInOut) + FadeIn 0,13 s; el tiempo del juego va a 0,3; elegir = pasar el dedo por una ranura (se agranda x1,2);
// soltar sobre una ranura la deja como objeto ACTIVO del boton (ItemManager::activateQuickSlot:, no lo usa); se pliegan en 0,3 s. NO verificado: radio de acierto.
Vec2 LevelScene::fanTarget(int n) const {
    const Vec2 c = controls_ ? controls_->itemCenter() : Vec2::ZERO;
    if (n == 1) return c + Vec2(-125.0f, 0.0f);
    if (n == 2) return c + Vec2(-88.38835f, -88.38835f);
    return c + Vec2(0.0f, -125.0f);
}

int LevelScene::fanPick(const Vec2& p) const {
    for (int n = 1; n <= 3; ++n) {
        if (n > static_cast<int>(progress_.quickSlots.size()) || progress_.quickSlots[static_cast<size_t>(n - 1)].empty()) continue;   // ranura vacia: no se elige
        if (p.distance(fanTarget(n)) <= 44.0f) return n;
    }
    return 0;
}

void LevelScene::openFan() {
    if (fanOpen_ || paused_ || !controls_ || levelDone_ || player_.dead()) return;
    fanOpen_ = true; fanSel_ = 0; fanScale_ = 0.3f;
    fanRoot_ = Node::create();
    addChild(fanRoot_, 63);
    const Vec2 from = controls_->itemCenter();
    for (int i = 0; i < 3; ++i) {
        auto n = Node::create();
        n->setCascadeOpacityEnabled(true);
        n->setPosition(from);
        n->setOpacity(0);
        if (auto fr = Sprite::createWithSpriteFrameName("interface_item_slot.png")) { fr->setScale(0.73f); n->addChild(fr); }
        const std::string id = i < static_cast<int>(progress_.quickSlots.size()) ? progress_.quickSlots[static_cast<size_t>(i)] : std::string();
        if (!id.empty()) {
            if (auto ic = Sprite::createWithSpriteFrameName(iconForItem(id))) { ic->setScale(0.62f); n->addChild(ic, 1); }
            for (const char* f : {"goldFont-hd.fnt", "goldFont.fnt"}) {
                if (!FileUtils::getInstance()->isFileExist(f)) continue;
                if (auto cl = Label::createWithBMFont(f, std::to_string(progress_.itemCount(id)))) { cl->setScale(0.5f); cl->setAnchorPoint(Vec2(1, 0)); cl->setPosition(Vec2(22, -22)); n->addChild(cl, 2); }
                break;
            }
        }
        fanRoot_->addChild(n);
        fan_[i] = n;
        n->runAction(Spawn::create(EaseExponentialInOut::create(MoveTo::create(0.15f, fanTarget(i + 1))), FadeIn::create(0.13f), nullptr));
    }
    LOGI("ABANICO abierto (tiempo x0,3)");
}

void LevelScene::updateFan() {
    if (!fanOpen_ || !controls_) return;
    const int sel = fanPick(controls_->fanPos());
    if (sel != fanSel_) {
        fanSel_ = sel;
        for (int i = 0; i < 3; ++i) if (fan_[i]) fan_[i]->setScale(fanSel_ == i + 1 ? 1.2f : 1.0f);     // FLItemButton::selectItem: escala 1,2
    }
}

void LevelScene::closeFan(bool activate) {
    if (!fanOpen_) return;
    fanOpen_ = false; fanScale_ = 1.0f;
    if (activate && fanSel_ >= 1) {
        progress_.activeIdx = fanSel_ - 1;
        progress_.save();
        updateQuickSlotHud();
        LOGI("ABANICO activa la ranura %d: %s", fanSel_, progress_.activeSlot().c_str());
    } else LOGI("ABANICO cerrado sin elegir");
    const Vec2 to = controls_ ? controls_->itemCenter() : Vec2::ZERO;
    Node* root = fanRoot_;
    for (int i = 0; i < 3; ++i) {
        if (!fan_[i]) continue;
        fan_[i]->stopAllActions();
        fan_[i]->runAction(Spawn::create(EaseExponentialInOut::create(MoveTo::create(0.3f, to)), FadeOut::create(0.3f), nullptr));
        fan_[i] = nullptr;
    }
    if (root) root->runAction(Sequence::create(DelayTime::create(0.35f), RemoveSelf::create(), nullptr));
    fanRoot_ = nullptr; fanSel_ = 0;
}

void LevelScene::syntheticTouch(const Vec2& gl, bool down) {
    const Size v = Director::getInstance()->getVisibleSize();
    Touch touch;
    touch.setTouchInfo(98, gl.x, v.height - gl.y);
    std::vector<Touch*> ts{&touch};
    EventTouch ev;
    ev.setTouches(ts);
    ev.setEventCode(down ? EventTouch::EventCode::BEGAN : EventTouch::EventCode::ENDED);
    _eventDispatcher->dispatchEvent(&ev);
}

// TriggerEventToggleShadow::runEvent: toggle -> activateSpotlightSystemWithOpacity:Fade: / si no deactivateSpotlightSystem:
void LevelScene::shadowToggle(bool on, int opacity, bool fade) {
    if (!spot_.enabled()) return;                                            // PlayLayer::activate/deactivateSpotlightSystem ignoran si no esta activo el modo
    if (on) spot_.activate(opacity, fade); else spot_.deactivate(fade);
    LOGI("SOMBRAS toggle=%d opacidad=%d fade=%d", on ? 1 : 0, opacity, fade ? 1 : 0);
}

// Player::updateShadow (desensamblado) [V]:
//  - en suelo y yVelocity > -1: sombra visible, opacidad 130, escala 1, en (x del jugador, pies - 1);
//  - si no: se baja la caja del jugador de 50 en 50 (hasta 3 pasos: el bucle sigue mientras lo bajado < 125) con willCollide:; sin choque la sombra se oculta;
//    con choque se coloca en (x, max(lastBlockYCollision, lastYCollision) - 1) y, con d = distancia de los pies a la sombra, f = 1 - d/125:
//    opacidad = max(0, int(130 * f)), escala = max(0,4; 0,4 + 0,6 f).
//  [?] se oculta con el jugador muerto (el original la deja a lo que diga updateShadow); la superficie se toma de la columna del jugador (surfaceBelow) en vez del choque de la caja entera.
void LevelScene::updatePlayerShadow() {
    if (!playerShadow_) return;
    if (player_.dead() || levelDone_) { playerShadow_->setVisible(false); return; }
    const fl::Box bx = player_.box();
    const Vec2 pp = player_.position();
    const float h = bx.t - bx.b;
#ifdef FL_DEBUG_HOOKS
    { static int n = 0; if (++n % 30 == 0) LOGI("SOMBRA_JUGADOR_DIAG suelo=%d vy=%.2f pos=(%d,%d) sombra=(%d,%d) vis=%d op=%d esc=%.2f", player_.onGround() ? 1 : 0, player_.vy(), (int)pp.x, (int)pp.y, (int)playerShadow_->getPositionX(), (int)playerShadow_->getPositionY(), playerShadow_->isVisible() ? 1 : 0, (int)playerShadow_->getOpacity(), playerShadow_->getScale()); }
#endif
    if (player_.onGround() && player_.vy() > -1.0f) {
        playerShadow_->setVisible(true); playerShadow_->setOpacity(130); playerShadow_->setScale(1.0f);
        playerShadow_->setPosition(Vec2(pp.x, pp.y - h * 0.5f - 1.0f));
        return;
    }
    float groundY = 0;
    if (!collision_.surfaceBelow(pp.x, bx.b + 4.0f, bx.b - 150.0f, &groundY)) { playerShadow_->setVisible(false); return; }
    const float sy = groundY - 1.0f;
    const float d = bx.b - sy;
    const float f = 1.0f - d / 125.0f;
    playerShadow_->setPosition(Vec2(pp.x, sy));
    playerShadow_->setScale(std::max(0.4f, 0.4f + 0.6f * f));
    playerShadow_->setOpacity(static_cast<uint8_t>(std::max(0, std::min(255, static_cast<int>(130.0f * f)))));
    playerShadow_->setVisible(true);
}
