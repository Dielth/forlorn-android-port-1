#include "Menus.h"

#include "Audio.h"
#include "LevelScene.h"
#include "Particles.h"
#include "SaveSlot.h"
#include "Shop.h"
#include "ui/CocosGUI.h"

#include <android/log.h>
#include <sys/system_properties.h>
#include "DebugProps.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <vector>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FLGAME", __VA_ARGS__)

using namespace cocos2d;

namespace fl {

// ---------------------------------------------------------------- ranuras de partida (UserDefault)
namespace {
std::string metaKey(int slot, const char* f) { return "fl_slot" + std::to_string(slot) + "_" + f; }
}  // namespace

SlotInfo slotInfo(int slot) {
    SlotInfo i;
    auto ud = UserDefault::getInstance();
    i.exists = ud->getBoolForKey(metaKey(slot, "exists").c_str(), false);
    if (!i.exists) return i;
    i.name = ud->getStringForKey(metaKey(slot, "name").c_str(), "");
    i.highest = ud->getIntegerForKey(metaKey(slot, "highest").c_str(), 0);
    i.last = ud->getIntegerForKey(metaKey(slot, "last").c_str(), 0);
    return i;
}

void slotCreate(int slot, const std::string& name) {
    auto ud = UserDefault::getInstance();
    ud->setBoolForKey(metaKey(slot, "exists").c_str(), true);
    ud->setStringForKey(metaKey(slot, "name").c_str(), name);
    ud->setIntegerForKey(metaKey(slot, "highest").c_str(), 0);
    ud->setIntegerForKey(metaKey(slot, "last").c_str(), 0);
    const std::string pre = "s" + std::to_string(slot) + "_";
    ud->setStringForKey((pre + "fl_progress_v1").c_str(), "");          // partida nueva: sin progreso
    for (const char* lv : {"Level001", "Level002", "Level003", "Level004", "Level005", "LevelCave"}) ud->setStringForKey((pre + "fl_cp_" + lv).c_str(), "");
    ud->flush();
    LOGI("GUARDADO ranura %d creada: '%s'", slot, name.c_str());
}

void slotDelete(int slot) {
    auto ud = UserDefault::getInstance();
    for (const char* f : {"exists", "name", "highest", "last"}) ud->deleteValueForKey(metaKey(slot, f).c_str());
    const std::string pre = "s" + std::to_string(slot) + "_";
    ud->deleteValueForKey((pre + "fl_progress_v1").c_str());
    for (const char* lv : {"Level001", "Level002", "Level003", "Level004", "Level005", "LevelCave"}) ud->deleteValueForKey((pre + "fl_cp_" + lv).c_str());
    ud->flush();
    LOGI("GUARDADO ranura %d borrada", slot);
}

void slotRecordLevel(int level) {
    const int s = currentSlot();
    if (s <= 0) return;
    auto ud = UserDefault::getInstance();
    const int hi = ud->getIntegerForKey(metaKey(s, "highest").c_str(), 0);
    ud->setIntegerForKey(metaKey(s, "highest").c_str(), std::max(hi, level));
    ud->setIntegerForKey(metaKey(s, "last").c_str(), level);
    ud->flush();
}

namespace menus {
namespace {

const Size kDesign(480, 320);

void loadSheets() {
    auto cache = SpriteFrameCache::getInstance();
    for (const char* sheet : {"MenuSheet", "UISheet"}) {
        for (const std::string& n : {std::string(sheet) + "-hd.plist", std::string(sheet) + ".plist"})
            if (FileUtils::getInstance()->isFileExist(n)) { cache->addSpriteFramesWithFile(n); break; }
    }
}

// archivos sueltos: el original (iPhone Retina) usa la variante -hd (el doble de pixeles) con el mismo tamano en puntos
Sprite* spriteHD(const std::string& base) {
    const std::string hd = base + "-hd.png";
    return Sprite::create(FileUtils::getInstance()->isFileExist(hd) ? hd : base + ".png");
}

const char* goldFnt() { return FileUtils::getInstance()->isFileExist("goldFont-hd.fnt") ? "goldFont-hd.fnt" : "goldFont.fnt"; }

Label* goldLabel(const std::string& text, float scale) {
    auto l = Label::createWithBMFont(goldFnt(), text);
    if (l) l->setScale(scale);
    return l;
}

void tapAt(Director* d, const Vec2& gl) {                                       // toque sintetico por el despachador real (adb input esta bloqueado)
    Touch touch;
    touch.setTouchInfo(97, gl.x, kDesign.height - gl.y);
    std::vector<Touch*> ts{&touch};
    EventTouch ev;
    ev.setTouches(ts);
    ev.setEventCode(EventTouch::EventCode::BEGAN);
    d->getEventDispatcher()->dispatchEvent(&ev);
    ev.setEventCode(EventTouch::EventCode::ENDED);
    d->getEventDispatcher()->dispatchEvent(&ev);
}

// ---------------------------------------------------------------- capa de botones generica
class MenuLayer : public LayerColor {
public:
    static MenuLayer* create(const Color4B& c) {
        auto m = new (std::nothrow) MenuLayer();
        if (m && m->initWithColor(c, kDesign.width, kDesign.height) && m->setup()) { m->autorelease(); return m; }
        delete m;
        return nullptr;
    }
    void add(Node* n, int tag, const std::function<void()>& f, int z = 2) { addChild(n, z, tag); items_.push_back({n, f}); }
    void clearItems() { for (auto& i : items_) i.n->removeFromParent(); items_.clear(); }
    void showAlert(const std::string& title, const std::string& msg, const std::string& b1, const std::string& b2, const std::function<void()>& ok) {
        if (alert_) return;
        alert_ = fl::buildAlert(kDesign, title, msg, b1, b2);
        addChild(alert_, 50);
        alertOk_ = ok;
    }
    bool alertOpen() const { return alert_ != nullptr; }

protected:
    struct Item { Node* n; std::function<void()> f; };
    bool setup() {
        auto l = EventListenerTouchOneByOne::create();
        l->setSwallowTouches(true);
        l->onTouchBegan = [this](Touch* t, Event*) {
            pressed_ = -1;
            if (alert_) return true;
            pressed_ = hit(convertToNodeSpace(t->getLocation()));
            if (pressed_ >= 0) items_[static_cast<size_t>(pressed_)].n->setColor(Color3B(170, 170, 170));      // CCMenuItemSprite sin imagen seleccionada: se oscurece
            return true;
        };
        l->onTouchEnded = [this](Touch* t, Event*) {
            const Vec2 p = convertToNodeSpace(t->getLocation());
            if (alert_) {
                const Vec2 pa = alert_->convertToNodeSpace(t->getLocation());
                auto h = [&](int tag) { auto n = alert_->getChildByTag(tag); return n && n->getBoundingBox().containsPoint(pa); };
                if (h(fl::ShopLayer::kTagAlertOk)) { auto f = alertOk_; alert_->removeFromParent(); alert_ = nullptr; if (f) f(); }
                else if (h(fl::ShopLayer::kTagAlertCancel)) { alert_->removeFromParent(); alert_ = nullptr; }
                return;
            }
            if (pressed_ >= 0) {
                auto it = items_[static_cast<size_t>(pressed_)];
                it.n->setColor(Color3B::WHITE);
                const int h = hit(p);
                pressed_ = -1;
                if (h >= 0 && items_[static_cast<size_t>(h)].n == it.n && it.f) it.f();                 // la accion puede cambiar de escena: no se toca nada despues
            }
        };
        l->onTouchCancelled = [this](Touch*, Event*) { if (pressed_ >= 0 && pressed_ < static_cast<int>(items_.size())) items_[static_cast<size_t>(pressed_)].n->setColor(Color3B::WHITE); pressed_ = -1; };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(l, this);
        return true;
    }
    int hit(const Vec2& p) const {
        for (int i = static_cast<int>(items_.size()) - 1; i >= 0; --i) {
            Node* n = items_[static_cast<size_t>(i)].n;
            if (!n->isVisible()) continue;
            Rect r = n->getBoundingBox();
            r.origin -= Vec2(6, 6); r.size = Size(r.size.width + 12, r.size.height + 12);
            if (r.containsPoint(p)) return i;
        }
        return -1;
    }
    std::vector<Item> items_;
    int pressed_ = -1;
    Node* alert_ = nullptr;
    std::function<void()> alertOk_;
};

Node* findTag(Node* n, int tag) {
    if (!n) return nullptr;
    if (n->getTag() == tag && n->isVisible()) return n;
    for (auto c : n->getChildren()) if (auto f = findTag(c, tag)) return f;
    return nullptr;
}

// ---------------------------------------------------------------- bot de menus (pruebas): debug.fl.mbot "tag,tag,..." un toque cada 1,5 s
std::deque<int>& botQueue() { static std::deque<int> q; return q; }

void attachBotImpl(Scene* sc) {
    if (botQueue().empty() || !sc) return;
    auto n = Node::create();
    auto t = std::make_shared<float>(0.0f);
    n->schedule([sc, t](float dt) {
        *t += dt;
        if (*t < 1.5f || botQueue().empty()) return;
        const int tag = botQueue().front();
        if (tag == 0) { *t = 0; botQueue().pop_front(); LOGI("MENU bot toca el centro"); tapAt(Director::getInstance(), Vec2(240.0f, 160.0f)); return; }
        if (Node* f = findTag(sc, tag)) {
            *t = 0;
            botQueue().pop_front();
            const Vec2 c = f->getParent()->convertToWorldSpace(f->getBoundingBox().origin + f->getBoundingBox().size * 0.5f);
            LOGI("MENU bot toca la etiqueta %d en (%.0f,%.0f)", tag, c.x, c.y);
            tapAt(Director::getInstance(), c);
        }
    }, 0.1f, "mbot");
    sc->addChild(n);
}

void music() { Audio::get().playMusic("loop_17.mp3", true); }                  // MenuScene / LevelScene (mapa): loop_17.mp3 si no suena otra

}  // namespace

void attachBot(Scene* sc) { attachBotImpl(sc); }

// ---------------------------------------------------------------- MenuScene (titulo)

Scene* titleScene() {
    loadSheets();
    Scene* sc = LevelScene::createBackdrop("LevelCave");                          // MenuSceneBackground: el nivel LevelCave dibujado sin jugador
    if (!sc) sc = Scene::create();
    auto m = MenuLayer::create(Color4B(0, 0, 0, 0));
    sc->addChild(m, 100);
    // logo: x = ancho/2 - 5, y = alto - mitad del logo - 15 [verificado: MenuScene::init]
    auto logo = spriteHD("forlorn_logo_menu");
    if (logo) {
        logo->setPosition(Vec2(kDesign.width / 2 - 5.0f, kDesign.height - logo->getContentSize().height / 2 - 15.0f));
        m->addChild(logo, 2);
        if (auto ps = fl::createParticle("logoEffect.plist")) { ps->setPosition(logo->getPosition()); m->addChild(ps, 1); }
    }
    if (auto play = Sprite::createWithSpriteFrameName("play_btn.png")) {
        play->setPosition(Vec2(kDesign.width / 2, kDesign.height / 2 - 75.0f));         // menu centrado y desplazado -75 en y [verificado]
        m->add(play, 1, []() {
            Audio::get().effect("FL_StartButton", 1.0f);
            goTo(saveSelectScene());
        });
    }
    music();
    attachBot(sc);
    return sc;
}

// ---------------------------------------------------------------- SaveSelectScene
namespace {
class SaveSelectLayer : public MenuLayer {
public:
    static SaveSelectLayer* create() {
        auto m = new (std::nothrow) SaveSelectLayer();
        if (m && m->initWithColor(Color4B(0, 0, 0, 255), kDesign.width, kDesign.height) && m->setup()) { m->autorelease(); return m; }
        delete m;
        return nullptr;
    }
    void present() {
        clearItems();
        clearDecor();
        if (auto back = Sprite::createWithSpriteFrameName("back_btn.png")) { back->setPosition(Vec2(55.0f, 281.0f)); add(back, 24, []() { goTo(titleScene()); }); }
        if (auto del = Sprite::createWithSpriteFrameName(delete_ ? "delete_btn_dwn.png" : "delete_btn.png")) {      // toggleDelete:
            del->setPosition(Vec2(424.0f, 278.0f));
            add(del, 25, [this]() { delete_ = !delete_; present(); });
        }
        for (int i = 0; i < 3; ++i) {
            const SlotInfo si = slotInfo(i + 1);
            const float y = 210.0f - 79.0f * static_cast<float>(i);
            auto btn = Sprite::createWithSpriteFrameName(delete_ && si.exists ? "save_btn_delete.png" : "save_btn.png");
            if (!btn) continue;
            btn->setPosition(Vec2(kDesign.width / 2, y));
            const int slot = i + 1;
            add(btn, 31 + i, [this, slot, si]() { onSlot(slot, si); }, 1);
            if (si.exists && !delete_) {                                              // SaveSelectScene::presentSaves: personaje, corazones y nombre
                if (auto ch = Sprite::createWithSpriteFrameName("MainCharacter_Frost.png")) { ch->setPosition(Vec2(157.0f, y)); addChild(ch, 3); decor_.push_back(ch); }
                for (int h = 0; h < 3; ++h) if (auto hp = Sprite::createWithSpriteFrameName("heartPiece_interface.png")) { hp->setPosition(Vec2(183.0f + 22.0f * static_cast<float>(h), y + 20.0f)); addChild(hp, 3); decor_.push_back(hp); }
                if (auto nm = goldLabel(si.name, 0.9f)) { nm->setPosition(Vec2(245.0f, y - 8.0f)); addChild(nm, 3); decor_.push_back(nm); }
            } else if (si.exists && delete_) {
                if (auto t = goldLabel("Delete", 0.9f)) { t->setPosition(Vec2(kDesign.width / 2, y)); addChild(t, 3); decor_.push_back(t); }
            } else if (auto t = goldLabel("New Game", 0.9f)) { t->setPosition(Vec2(kDesign.width / 2, y)); addChild(t, 3); decor_.push_back(t); }
        }
    }
    void clearDecor() { for (auto n : decor_) n->removeFromParent(); decor_.clear(); }

private:
    void onSlot(int slot, const SlotInfo& si) {
        Audio::get().effect("FL_Select", 1.0f);                                      // SaveSelectScene::onPlay: FL_Select.caf
        if (delete_) {
            if (!si.exists) return;
            showAlert("Delete Save", "Are you sure you want to delete the saved game?", "Cancel", "Delete", [this, slot]() { slotDelete(slot); present(); });
            return;
        }
        if (si.exists) { currentSlot() = slot; LOGI("GUARDADO ranura %d cargada ('%s')", slot, si.name.c_str()); goTo(mapScene()); }
        else goTo(createSaveScene(slot));
    }
    bool delete_ = false;
    std::vector<Node*> decor_;
};
}  // namespace

Scene* saveSelectScene() {
    loadSheets();
    auto sc = Scene::create();
    auto m = SaveSelectLayer::create();
    sc->addChild(m);
    m->present();
    music();
    attachBot(sc);
    return sc;
}

// ---------------------------------------------------------------- CreateSaveScene (nombre de usuario)
Scene* createSaveScene(int slot) {
    loadSheets();
    auto sc = Scene::create();
    auto m = MenuLayer::create(Color4B(0, 0, 0, 255));
    sc->addChild(m);
    if (auto back = Sprite::createWithSpriteFrameName("back_btn.png")) { back->setPosition(Vec2(55.0f, 281.0f)); m->add(back, 24, []() { goTo(saveSelectScene()); }); }
    if (auto t = goldLabel("Enter a username", 1.0f)) { t->setPosition(Vec2(kDesign.width / 2, 215.0f)); m->addChild(t, 2); }
    auto line = DrawNode::create();
    line->drawLine(Vec2(110, 140), Vec2(370, 140), Color4F(1.0f, 0.85f, 0.3f, 1.0f));
    m->addChild(line, 2);
    auto tf = ui::TextField::create("", "Arial", 30);                                // UITextField del original: el teclado del sistema; Return crea la partida
    tf->setPosition(Vec2(kDesign.width / 2, 158.0f));
    tf->setMaxLength(12);                                                            // limite propio (el original filtra en textField:shouldChangeCharactersInRange:)
    tf->setMaxLengthEnabled(true);
    tf->setTextColor(Color4B::WHITE);
    m->addChild(tf, 3);
    auto done = std::make_shared<bool>(false);
    auto submit = [tf, slot, done]() {
        if (*done) return;
        std::string name = tf->getString();
        while (!name.empty() && name.back() == ' ') name.pop_back();
        while (!name.empty() && name.front() == ' ') name.erase(name.begin());
        if (name.empty()) return;
        *done = true;
        Director::getInstance()->getOpenGLView()->setIMEKeyboardState(false);                                                        // cierra el teclado antes de cambiar de escena
        slotCreate(slot, name);                                                     // GameManager::createNewSaveInSlot:WithName:
        currentSlot() = slot;
        goTo(mapScene());
    };
    tf->addEventListener([submit](Ref*, ui::TextField::EventType e) { if (e == ui::TextField::EventType::DETACH_WITH_IME) submit(); });
    auto tl = EventListenerTouchOneByOne::create();                                // tocar la pantalla vuelve a abrir el teclado
    tl->onTouchBegan = [tf](Touch*, Event*) { tf->attachWithIME(); return false; };
    sc->getEventDispatcher()->addEventListenerWithFixedPriority(tl, 1);
    sc->scheduleOnce([tf](float) { tf->attachWithIME(); }, 0.3f, "ime");
    char nm[PROP_VALUE_MAX] = {0};
    if (fl::dbgProp("debug.fl.savename", nm) > 0 && nm[0] && std::string(nm) != "none") {   // pruebas: escribe el nombre y confirma (no se puede teclear por adb)
        const std::string name = nm;
        sc->scheduleOnce([tf, submit, name](float) { tf->setString(name); submit(); }, 1.2f, "autoname");
    }
    music();
    attachBot(sc);
    return sc;
}

// ---------------------------------------------------------------- mapa del mundo (LevelScene del original)
namespace {
class MapLayer : public LayerColor {
public:
    static MapLayer* create() {
        auto m = new (std::nothrow) MapLayer();
        if (m && m->initWithColor(Color4B(0, 0, 0, 255), kDesign.width, kDesign.height) && m->setup()) { m->autorelease(); return m; }
        delete m;
        return nullptr;
    }

private:
    bool setup() {
        content_ = Node::create();
        addChild(content_, 0);
        auto map = spriteHD("FL_Map_World");                                // SWScrollView sobre FL_Map_World, zoom fijo 1, origen abajo-izquierda [verificado]
        if (map) { map->setAnchorPoint(Vec2::ZERO); content_->addChild(map, 0); size_ = map->getContentSize(); }
        else size_ = kDesign;
        // posiciones de mapDefinitions.plist: Levels/<nnn>/{Start,point1,point2} [verificado]
        ValueMap root = FileUtils::getInstance()->getValueMapFromFile("data/mapDefinitions.plist");
        ValueMap levels = root["Levels"].getType() == Value::Type::MAP ? root["Levels"].asValueMap() : ValueMap();
        auto pt = [&](int n, const char* key) {
            char k[8]; std::snprintf(k, sizeof(k), "%03d", n);
            float x = 0, y = 0;
            auto it = levels.find(k);
            if (it != levels.end() && it->second.getType() == Value::Type::MAP) {
                auto& m = it->second.asValueMap();
                auto p = m.find(key);
                if (p != m.end()) std::sscanf(p->second.asString().c_str(), "{%f, %f}", &x, &y);
            }
            return Vec2(x, y);
        };
        const int kLevels = 5;                                                        // Level001..005 (el IPA no trae 006/007)
        int dotIdx = 0;
        for (int i = 1; i < kLevels; ++i) {                                           // addPathFromArray:Fade: caminos de puntos entre niveles consecutivos
            const Vec2 pts[4] = {pt(i, "Start"), pt(i, "point1"), pt(i, "point2"), pt(i + 1, "Start")};
            for (int s = 0; s < 3; ++s) {
                const Vec2 a = pts[s], b = pts[s + 1];
                const float len = a.distance(b);
                if (len < 1.0f) continue;
                for (float d = 0; d < len; d += 10.0f) {
                    auto dot = Sprite::createWithSpriteFrameName("mapDot_001.png");
                    if (!dot) break;
                    dot->setPosition(a + (b - a) * (d / len));
                    dot->setRotation(-CC_RADIANS_TO_DEGREES(std::atan2(b.y - a.y, b.x - a.x)) + 90.0f);
                    dot->setOpacity(0);
                    dot->runAction(Sequence::create(DelayTime::create(0.03f * static_cast<float>(dotIdx++)), FadeIn::create(0.3f), nullptr));
                    content_->addChild(dot, 1);
                }
            }
        }
        for (int i = 1; i <= kLevels; ++i) {                                          // showLevels: LevelBtn{min(i,3)}_001.png, todos desbloqueados (highestLevelCompleted fijado a 5)
            char fr[32]; std::snprintf(fr, sizeof(fr), "LevelBtn%d_001.png", std::min(i, 3));
            auto b = Sprite::createWithSpriteFrameName(fr);
            if (!b) continue;
            b->setPosition(pt(i, "Start"));
            b->setTag(i);
            content_->addChild(b, 2);
            btn_.push_back(b);
        }
        back_ = Sprite::createWithSpriteFrameName("back_btn.png");
        if (back_) { back_->setPosition(Vec2(48.0f, kDesign.height - 30.0f)); back_->setTag(20); addChild(back_, 10); }
        content_->setPosition(Vec2::ZERO);                                            // desplazamiento inicial 0,0 (captura 8)
        auto l = EventListenerTouchOneByOne::create();
        l->setSwallowTouches(true);
        l->onTouchBegan = [this](Touch* t, Event*) { start_ = last_ = t->getLocation(); dragged_ = false; return true; };
        l->onTouchMoved = [this](Touch* t, Event*) {
            const Vec2 p = t->getLocation();
            if (!dragged_ && p.distance(start_) < 8.0f) return;
            dragged_ = true;
            Vec2 np = content_->getPosition() + (p - last_);
            np.x = std::max(kDesign.width - size_.width, std::min(0.0f, np.x));
            np.y = std::max(kDesign.height - size_.height, std::min(0.0f, np.y));
            content_->setPosition(np);
            last_ = p;
        };
        l->onTouchEnded = [this](Touch* t, Event*) {
            if (dragged_) return;
            const Vec2 p = t->getLocation();
            if (back_ && back_->getBoundingBox().containsPoint(p)) { LOGI("MAPA atras"); goTo(titleScene()); return; }   // LevelScene::onBack: guarda y vuelve al titulo
            const Vec2 q = content_->convertToNodeSpace(p);
            for (auto b : btn_) {
                if (b->getBoundingBox().containsPoint(q)) {
                    const int lv = b->getTag();
                    char nm[16]; std::snprintf(nm, sizeof(nm), "Level%03d", lv);
                    LOGI("MAPA nivel %d -> %s", lv, nm);
                    Audio::get().stopMusic();                                         // LevelScene::onPlay: stopBackgroundMusic
                    goTo(loadingScene(nm));
                    return;
                }
            }
        };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(l, this);
        return true;
    }
    Node* content_ = nullptr;
    Sprite* back_ = nullptr;
    std::vector<Sprite*> btn_;
    Size size_;
    Vec2 start_, last_;
    bool dragged_ = false;
};
}  // namespace

Scene* mapScene() {
    loadSheets();
    auto sc = Scene::create();
    sc->addChild(MapLayer::create());
    music();
    attachBot(sc);
    return sc;
}

// ---------------------------------------------------------------- LoadingScene / LoadingLayer
namespace {
class LoadingLayer : public LayerColor {
public:
    static LoadingLayer* create(const std::string& level) {
        auto m = new (std::nothrow) LoadingLayer();
        if (m && m->initWithColor(Color4B(0, 0, 0, 255), kDesign.width, kDesign.height) && m->setup(level)) { m->autorelease(); return m; }
        delete m;
        return nullptr;
    }
    ~LoadingLayer() override { CC_SAFE_RELEASE(next_); }

private:
    bool setup(const std::string& level) {
        level_ = level;
        auto img = spriteHD("Default");                                     // LoadingLayer::initLevel: Default.png girada (es vertical)
        if (img) { img->setRotation(-90.0f); img->setPosition(kDesign / 2); addChild(img, 1); }
        spinner_ = DrawNode::create();
        for (int i = 0; i < 12; ++i) {
            const float a = CC_DEGREES_TO_RADIANS(30.0f * static_cast<float>(i));
            spinner_->drawLine(Vec2(std::cos(a) * 8, std::sin(a) * 8), Vec2(std::cos(a) * 15, std::sin(a) * 15), Color4F(1, 1, 1, 0.15f + 0.07f * static_cast<float>(i)));
        }
        spinner_->setPosition(Vec2(kDesign.width / 2, 62.0f));
        addChild(spinner_, 2);
        spinner_->runAction(RepeatForever::create(RotateBy::create(1.0f, -360.0f)));
        label_ = Label::createWithSystemFont("", "Georgia", 22);                      // CCLabelTTF "Georgia"
        label_->setPosition(Vec2(kDesign.width / 2, 62.0f));
        addChild(label_, 2);
        scheduleOnce([this](float) { load(); }, 0.15f, "load");                       // un fotograma para que se vea la pantalla de carga
        auto l = EventListenerTouchOneByOne::create();
        l->setSwallowTouches(true);
        l->onTouchBegan = [this](Touch*, Event*) {
            if (!ready_) return true;
            if (next_) { Scene* s = next_; next_ = nullptr; goTo(s); s->release(); }
            else goTo(mapScene());
            return true;
        };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(l, this);
        return true;
    }
    void load() {
        next_ = LevelScene::createScene(level_);
        if (next_) next_->retain();
        ready_ = true;
        spinner_->removeFromParent();
        label_->setString(next_ ? "Touch to continue" : "Loading Failed");             // LoadingLayer::levelLoaded / loadingFailed
        LOGI("CARGA %s: %s", level_.c_str(), next_ ? "lista, esperando toque" : "FALLO");
    }
    std::string level_;
    DrawNode* spinner_ = nullptr;
    Label* label_ = nullptr;
    Scene* next_ = nullptr;
    bool ready_ = false;
};

// BootLayer (ver docs/DEV_NOTES.md, Milestone 24): al lanzar la aplicacion AppDelegate::applicationDidFinishLaunching: ejecuta BootScene y arranca un hilo (loadManagers:
// sonido, GameManager, almacenes...). BootLayer::init muestra Default.png (girada, centrada) con un MBProgressHUD sin texto (rueda de carga) y comprueba cada
// fotograma (checkLoaded:) si el hilo acabo; entonces replaceScene(MenuScene) SIN transicion. Aqui no hay hilo de gestores: se construye el titulo durante la
// pantalla y se espera un minimo (supuesto: 1,5 s) para que la animacion de carga sea visible.
class BootLayer : public LayerColor {
public:
    static BootLayer* create() {
        auto m = new (std::nothrow) BootLayer();
        if (m && m->initWithColor(Color4B(0, 0, 0, 255), kDesign.width, kDesign.height) && m->setup()) { m->autorelease(); return m; }
        delete m;
        return nullptr;
    }


private:
    bool setup() {
        auto img = spriteHD("Default");
        if (img) { img->setRotation(-90.0f); img->setPosition(kDesign / 2); addChild(img, 1); }
        spinner_ = DrawNode::create();
        for (int i = 0; i < 12; ++i) {
            const float a = CC_DEGREES_TO_RADIANS(30.0f * static_cast<float>(i));
            spinner_->drawLine(Vec2(std::cos(a) * 8, std::sin(a) * 8), Vec2(std::cos(a) * 15, std::sin(a) * 15), Color4F(1, 1, 1, 0.15f + 0.07f * static_cast<float>(i)));
        }
        spinner_->setPosition(Vec2(kDesign.width / 2, 62.0f));
        addChild(spinner_, 2);
        spinner_->runAction(RepeatForever::create(RotateBy::create(1.0f, -360.0f)));
        schedule([this](float dt) {                                          // BootLayer::checkLoaded: cada fotograma
            t_ += dt;
            if (t_ >= 1.5f && !done_) {
                done_ = true; unschedule("check");
                LOGI("ARRANQUE pantalla de carga terminada (%.2f s): al titulo", t_);
                Scene* s = titleScene();
                if (s) Director::getInstance()->replaceScene(s);             // BootLayer::loadingFinished: replaceScene sin transicion
            }
        }, "check");
        LOGI("ARRANQUE pantalla de carga (Default.png + rueda)");
        return true;
    }
    DrawNode* spinner_ = nullptr;
    Scene* next_ = nullptr;
    float t_ = 0;
    bool done_ = false;
};
}  // namespace

Scene* bootScene() {
    auto sc = Scene::create();
    sc->addChild(BootLayer::create());
    return sc;
}

Scene* loadingScene(const std::string& levelName) {
    auto sc = Scene::create();
    sc->addChild(LoadingLayer::create(levelName));
    attachBot(sc);
    return sc;
}

void goTo(Scene* s) {
    if (!s) return;
    auto d = Director::getInstance();
    auto t = TransitionFade::create(0.5f, s, Color3B::BLACK);
    d->replaceScene(t ? static_cast<Scene*>(t) : s);
}

void startBot() {
    char v[PROP_VALUE_MAX] = {0};
    botQueue().clear();
    if (fl::dbgProp("debug.fl.mbot", v) > 0 && v[0] && std::string(v) != "none") {
        const char* p = v;
        while (*p) { botQueue().push_back(std::atoi(p)); while (*p && *p != ',') ++p; if (*p == ',') ++p; }
        LOGI("MENU bot con %zu toques", botQueue().size());
    }
}

}  // namespace menus
}  // namespace fl
