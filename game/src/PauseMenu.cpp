#include "PauseMenu.h"

#include "Audio.h"
#include "Shop.h"

#include <android/log.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FLGAME", __VA_ARGS__)

using namespace cocos2d;

namespace fl {

namespace {
// Posiciones medidas sobre la captura 3 (480x320, y desde abajo). Supuestos de +-3 px.
constexpr float kPanelY = 172.0f;                                   // interface_bg.png (467x234): arriba en y=289
constexpr float kTabY = 283.0f;
constexpr float kSlotY = 248.0f, kSlotDX = 140.0f;                  // ItemSelectLayer::setupSlots: x = centro -140 / 0 / +140 [verificado]
constexpr float kBarY = 176.0f, kArrowDX = 187.0f;                  // interface_item_bar y flechas a +-187 [verificado]
constexpr float kItemX0 = 120.0f, kItemDX = 60.0f;                  // 5 objetos por pagina [verificado]; separacion medida
constexpr float kDotY = 141.0f, kBoxY = 103.0f, kBtnY = 32.0f;
constexpr float kHoverScale = 1.26f;                                // ItemSelectLayer::setup: hoverSprite escala 0x3fa147ae [verificado]
constexpr float kDragStart = 10.0f;                                 // ccTouchMoved: umbral de 10 px [verificado]
constexpr float kOptThumbRange = 100.0f;                            // SliderTouchLogic: el pulgar se mueve en +-100 [verificado]

Sprite* frame(const char* n) { return Sprite::createWithSpriteFrameName(n); }

const char* goldFnt() { return FileUtils::getInstance()->isFileExist("goldFont-hd.fnt") ? "goldFont-hd.fnt" : "goldFont.fnt"; }

bool ciLess(const std::string& a, const std::string& b) {          // NSString caseInsensitiveCompare: (getAllUsableItems)
    const size_t n = std::min(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        const int x = std::tolower(static_cast<unsigned char>(a[i])), y = std::tolower(static_cast<unsigned char>(b[i]));
        if (x != y) return x < y;
    }
    return a.size() < b.size();
}
}  // namespace

PauseMenu* PauseMenu::create(Progress* p, std::function<std::string(const std::string&)> icon, const Hooks& h) {
    auto m = new (std::nothrow) PauseMenu();
    if (m && m->init(p, icon, h)) { m->autorelease(); return m; }
    delete m;
    return nullptr;
}

bool PauseMenu::init(Progress* p, std::function<std::string(const std::string&)> icon, const Hooks& h) {
    const Size vs = Director::getInstance()->getVisibleSize();
    if (!LayerColor::initWithColor(Color4B(0, 0, 0, 200), vs.width, vs.height)) return false;   // PauseLayer::init: initWithColor 0xc8000000 [verificado]
    prog_ = p; icon_ = icon; hooks_ = h;
    for (int i = 0; i < 3; ++i) slots_[i] = i < static_cast<int>(p->quickSlots.size()) ? p->quickSlots[static_cast<size_t>(i)] : std::string();
    if (auto bg = frame("interface_bg.png")) { bg->setPosition(Vec2(vs.width / 2, kPanelY)); addChild(bg, 1); }
    buildButtons();
    buildItemsTab();
    showTab(1);
    auto l = EventListenerTouchOneByOne::create();
    l->setSwallowTouches(true);
    l->onTouchBegan = [this](Touch* t, Event*) { return onBegan(convertToNodeSpace(t->getLocation())); };
    l->onTouchMoved = [this](Touch* t, Event*) { onMoved(convertToNodeSpace(t->getLocation())); };
    l->onTouchEnded = [this](Touch* t, Event*) { onEnded(convertToNodeSpace(t->getLocation())); };
    l->onTouchCancelled = [this](Touch* t, Event*) { press_ = kPNone; dragging_ = false; optDrag_ = -1; if (hover_) hover_->setVisible(false); };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(l, this);
    return true;
}

void PauseMenu::buildButtons() {
    const Size vs = Director::getInstance()->getVisibleSize();
    const struct { const char* f; float x; int tag; } b[3] = {{"Play_Btn.png", 131.0f, kPlay}, {"Replay_Btn.png", 243.0f, kReplay}, {"Menu_Btn.png", 357.0f, kMenu}};
    for (const auto& e : b) if (auto s = frame(e.f)) { s->setPosition(Vec2(e.x, kBtnY)); addChild(s, 2, e.tag); }
    if (auto s = frame("Sound_Btn.png")) { s->setScale(0.5f); s->setPosition(Vec2(38.0f, 24.0f)); addChild(s, 2, kSound); }   // onSound: abre OptionsLayer
    auto ui = Label::createWithSystemFont("UI", "Arial", 26);                     // CCMenuItemFont "UI" en (450, 30) [verificado: hideUI:]
    if (ui) { ui->enableBold(); ui->setPosition(Vec2(450.0f, 26.0f)); addChild(ui, 2, kUI); }
    // pestanas: las tres comparten fila; Items a la izquierda (ancla (0,0)), Character al centro, Quests a la derecha (ancla (1,0)) [verificado]
    const char* names[3] = {"interface_tab_items_deselected.png", "interface_tab_character_deselected.png", "interface_tab_quests_deselected.png"};
    const float ax[3] = {0.0f, 0.5f, 1.0f}, px[3] = {32.0f, vs.width / 2, vs.width - 30.0f};
    for (int i = 0; i < 3; ++i) {
        tabs_[i] = frame(names[i]);
        if (!tabs_[i]) continue;
        tabs_[i]->setAnchorPoint(Vec2(ax[i], 0.0f));
        tabs_[i]->setPosition(Vec2(px[i], kTabY));
        addChild(tabs_[i], 2, kTab1 + i);
    }
}

void PauseMenu::buildItemsTab() {
    const Size vs = Director::getInstance()->getVisibleSize();
    itemsRoot_ = Node::create();
    addChild(itemsRoot_, 3);
    const float cx = vs.width / 2;
    for (int i = 0; i < 3; ++i) {                                               // SlotMenuItem x 3 (tags 1..3)
        slotFrame_[i] = frame("interface_item_slot.png");
        if (!slotFrame_[i]) continue;
        slotFrame_[i]->setScale(0.85f);
        slotFrame_[i]->setPosition(Vec2(cx + (i - 1) * kSlotDX, kSlotY));
        itemsRoot_->addChild(slotFrame_[i], 1, kSlot + i);
        slotContent_[i] = Node::create();
        slotContent_[i]->setPosition(slotFrame_[i]->getPosition());
        itemsRoot_->addChild(slotContent_[i], 2);
    }
    if (auto bar = frame("interface_item_bar.png")) { bar->setPosition(Vec2(cx, kBarY)); itemsRoot_->addChild(bar, 1); }
    arrowL_ = frame("interface_item_bar_arrow.png");                            // onLeft / onRight (la izquierda con flipX) [verificado]
    arrowR_ = frame("interface_item_bar_arrow.png");
    if (arrowL_) { arrowL_->setFlippedX(true); arrowL_->setPosition(Vec2(cx - kArrowDX, kBarY)); itemsRoot_->addChild(arrowL_, 2, kArrowL); }
    if (arrowR_) { arrowR_->setPosition(Vec2(cx + kArrowDX, kBarY)); itemsRoot_->addChild(arrowR_, 2, kArrowR); }
    pages_ = Node::create();
    itemsRoot_->addChild(pages_, 3);
    dots_ = Node::create();
    itemsRoot_->addChild(dots_, 3);
    if (auto box = frame("interface_text_box.png")) { box->setPosition(Vec2(cx, kBoxY)); itemsRoot_->addChild(box, 1); }
    descRoot_ = Node::create();
    itemsRoot_->addChild(descRoot_, 3);
    hover_ = frame("icon_none.png");
    if (hover_) { hover_->setScale(kHoverScale); hover_->setVisible(false); addChild(hover_, 6); }
    refreshStrip();
    refreshSlots();
}

bool PauseMenu::equipped(const std::string& id) const {
    for (int i = 0; i < 3; ++i) if (slots_[i] == id) return true;
    return false;
}

std::string PauseMenu::titleFor(const std::string& id) const {
    auto fu = FileUtils::getInstance();
    if (!fu->isFileExist("data/ShopItems.plist")) return id;
    ValueMap root = fu->getValueMapFromFile("data/ShopItems.plist");
    auto e = root.find(id);
    if (e == root.end() || e->second.getType() != Value::Type::MAP) return id;
    auto rk = e->second.asValueMap().find("ranks");
    if (rk == e->second.asValueMap().end() || rk->second.getType() != Value::Type::MAP) return id;
    auto r = rk->second.asValueMap().find("01");
    if (r == rk->second.asValueMap().end() || r->second.getType() != Value::Type::MAP) return id;
    auto t = r->second.asValueMap().find("title");
    return t != r->second.asValueMap().end() ? t->second.asString() : id;
}

void PauseMenu::setDescription(const std::string& id) {
    descRoot_->removeAllChildren();
    if (id.empty()) return;
    // ItemSelectLayer::setDescriptionForItem: "<cg>titulo</c>\n descripcion" (TextArea chatFont, 350 de ancho). La 1.9c no trae descripciones de usables.
    auto lb = fl::makeRichLabel("<cg>" + titleFor(id) + "</c>\n ", "chatFont", 350.0f, Color3B::WHITE);
    if (!lb) return;
    lb->setAnchorPoint(Vec2(0, 1));
    lb->setPosition(Vec2(240.0f - 217.0f + 10.0f, kBoxY + 31.0f));
    descRoot_->addChild(lb);
}

void PauseMenu::selectItem(const std::string& id) {
    selected_ = id;
    setDescription(id);
}

void PauseMenu::refreshStrip() {
    pages_->removeAllChildren();
    dots_->removeAllChildren();
    ids_.clear();
    for (const auto& kv : prog_->inventory) if (kv.second > 0 && Progress::isUsableItem(kv.first)) ids_.push_back(kv.first);   // getAllUsableItems
    std::sort(ids_.begin(), ids_.end(), ciLess);
    pageCount_ = std::max(1, static_cast<int>((ids_.size() + 4) / 5));
    page_ = std::min(page_, pageCount_ - 1);
    for (size_t i = 0; i < ids_.size(); ++i) {
        const float x = kItemX0 + kItemDX * static_cast<float>(i % 5) + 480.0f * static_cast<float>(i / 5);
        auto ic = frame(icon_(ids_[i]).c_str());
        if (!ic) continue;
        ic->setPosition(Vec2(x, kBarY));
        ic->setScale(52.0f / ic->getContentSize().width);
        if (equipped(ids_[i])) ic->setColor(Color3B(110, 110, 110));            // equipado: atenuado en la tira (captura 3) [observado; atenuado exacto sin verificar]
        pages_->addChild(ic, 1, kItem + static_cast<int>(i));
        const int n = prog_->itemCount(ids_[i]);                                // FLItemButton::updateCount: usable y consumible
        char nm[32]; std::snprintf(nm, sizeof(nm), "count_num_%d.png", n);
        auto cnt = frame(n >= 10 ? "count_num_9plus.png" : nm);
        if (cnt) { cnt->setPosition(Vec2(x + 20.0f, kBarY + 19.0f)); pages_->addChild(cnt, 2); }
    }
    pages_->setPositionX(-480.0f * static_cast<float>(page_));
    if (pageCount_ > 1) {                                                        // indicador de pagina (CCScrollLayer): un punto por pagina
        for (int i = 0; i < pageCount_; ++i) {
            auto d = DrawNode::create();
            d->drawSolidCircle(Vec2::ZERO, 3.0f, 0, 12, i == page_ ? Color4F::WHITE : Color4F(1, 1, 1, 0.35f));
            d->setPosition(Vec2(240.0f + (i - (pageCount_ - 1) * 0.5f) * 12.0f, kDotY));
            dots_->addChild(d);
        }
    } else {
        auto d = DrawNode::create();
        d->drawSolidCircle(Vec2::ZERO, 3.0f, 0, 12, Color4F::WHITE);
        d->setPosition(Vec2(240.0f, kDotY));
        dots_->addChild(d);
    }
    if (arrowL_) arrowL_->setOpacity(page_ > 0 ? 255 : 120);
    if (arrowR_) arrowR_->setOpacity(page_ < pageCount_ - 1 ? 255 : 120);
}

void PauseMenu::refreshSlots() {
    for (int i = 0; i < 3; ++i) {
        if (!slotContent_[i]) continue;
        slotContent_[i]->removeAllChildren();
        const std::string& id = slots_[i];
        if (id.empty()) continue;                                                // el fotograma de la ranura ya trae la silueta de mochila vacia
        auto ic = frame(icon_(id).c_str());
        if (ic) { ic->setScale(1.08f); slotContent_[i]->addChild(ic); }
        if (!id.empty()) {
            const int n = prog_->itemCount(id);
            char nm[32]; std::snprintf(nm, sizeof(nm), "count_num_%d.png", n);
            if (auto cnt = frame(n >= 10 ? "count_num_9plus.png" : nm)) { cnt->setPosition(Vec2(27.0f, 24.0f)); slotContent_[i]->addChild(cnt, 1); }
        }
    }
}

void PauseMenu::commitSlots() {
    auto& q = prog_->quickSlots;
    q.assign(slots_, slots_ + 3);
    while (!q.empty() && q.back().empty()) q.pop_back();                        // sin huecos al final (formato de guardado "a,,b")
    prog_->save();
    refreshStrip();
    refreshSlots();
    if (hooks_.slotsChanged) hooks_.slotsChanged();
}

void PauseMenu::setPage(int pg, bool animate) {
    pg = std::max(0, std::min(pageCount_ - 1, pg));
    if (pg == page_) return;
    page_ = pg;
    pages_->stopAllActions();
    if (animate) pages_->runAction(EaseExponentialOut::create(MoveTo::create(0.35f, Vec2(-480.0f * static_cast<float>(page_), 0))));   // moveToPage con movePageTimeMod 1.3
    else pages_->setPositionX(-480.0f * static_cast<float>(page_));
    dots_->removeAllChildren();
    for (int i = 0; i < pageCount_; ++i) {
        auto d = DrawNode::create();
        d->drawSolidCircle(Vec2::ZERO, 3.0f, 0, 12, i == page_ ? Color4F::WHITE : Color4F(1, 1, 1, 0.35f));
        d->setPosition(Vec2(240.0f + (i - (pageCount_ - 1) * 0.5f) * 12.0f, kDotY));
        dots_->addChild(d);
    }
    if (arrowL_) arrowL_->setOpacity(page_ > 0 ? 255 : 120);
    if (arrowR_) arrowR_->setOpacity(page_ < pageCount_ - 1 ? 255 : 120);
}

void PauseMenu::showTab(int t) {
    tab_ = t;
    const char* sel[3] = {"interface_tab_items_selected.png", "interface_tab_character_selected.png", "interface_tab_quests_selected.png"};
    const char* des[3] = {"interface_tab_items_deselected.png", "interface_tab_character_deselected.png", "interface_tab_quests_deselected.png"};
    for (int i = 0; i < 3; ++i) {
        if (!tabs_[i]) continue;
        if (auto fr = SpriteFrameCache::getInstance()->getSpriteFrameByName(i + 1 == t ? sel[i] : des[i])) tabs_[i]->setSpriteFrame(fr);
    }
    if (itemsRoot_) itemsRoot_->setVisible(t == 1);                              // showTab: solo la pestana 1 muestra itemSelectLayer_ [verificado]
}

int PauseMenu::hitTab(const Vec2& p) const {
    for (int i = 0; i < 3; ++i) if (tabs_[i] && tabs_[i]->getBoundingBox().containsPoint(p)) return i + 1;
    return 0;
}

int PauseMenu::hitButton(const Vec2& p) const {
    for (int tag : {static_cast<int>(kPlay), static_cast<int>(kReplay), static_cast<int>(kMenu), static_cast<int>(kSound), static_cast<int>(kUI)}) {
        auto n = getChildByTag(tag);
        if (!n) continue;
        Rect r = n->getBoundingBox();
        r.origin -= Vec2(6, 6); r.size = Size(r.size.width + 12, r.size.height + 12);
        if (r.containsPoint(p)) return tag;
    }
    return 0;
}

int PauseMenu::hitSlot(const Vec2& p) const {
    for (int i = 0; i < 3; ++i) if (slotFrame_[i] && slotFrame_[i]->getBoundingBox().containsPoint(p)) return i;
    return -1;
}

int PauseMenu::hitStrip(const Vec2& p) const {
    if (!pages_) return -1;
    const Vec2 q = pages_->convertToNodeSpace(p);
    for (size_t i = 0; i < ids_.size(); ++i) {
        auto n = pages_->getChildByTag(kItem + static_cast<int>(i));
        if (n && n->getBoundingBox().containsPoint(q) && std::fabs(p.y - kBarY) < 40.0f) return static_cast<int>(i);
    }
    return -1;
}

void PauseMenu::openAlert(bool quit) {
    alertQuit_ = quit;
    alert_ = quit ? fl::buildAlert(getContentSize(), "Quit Game", "Quit and return to the menu?", "Cancel", "Yes")          // PauseLayer::showQuitConfirmation
                  : fl::buildAlert(getContentSize(), "Restart Level", "Restart the level?", "Cancel", "Yes");                // showRestartConfirmation
    addChild(alert_, 10);
}

void PauseMenu::openOptions() {
    if (options_) return;
    const Size vs = getContentSize();
    options_ = LayerColor::create(Color4B(0, 0, 0, 235), vs.width, vs.height);
    addChild(options_, 8);
    if (auto ex = frame("Button_Exit.png")) { ex->setPosition(Vec2(36.0f, vs.height - 34.0f)); options_->addChild(ex, 2, kOptExit); }
    for (int i = 0; i < 2; ++i) {                                                // OptionsLayer::init: dos Slider (groove 210x16, pulgar en +-100) + etiquetas goldFont x0,8
        const float y = i == 0 ? 190.0f : 120.0f;
        if (auto g = Sprite::create("slidergroove.png")) { g->setScale(210.0f / g->getContentSize().width); g->setPosition(Vec2(vs.width / 2, y)); options_->addChild(g, 1); }
        if (auto th = Sprite::create("sliderthumb.png")) { th->setScale(38.0f / th->getContentSize().width); th->setPosition(Vec2(vs.width / 2, y)); options_->addChild(th, 2, 70 + i); }
        if (auto lb = Label::createWithBMFont(goldFnt(), "")) { lb->setScale(0.8f); lb->setPosition(Vec2(vs.width / 2, y + 28.0f)); options_->addChild(lb, 2, 72 + i); }
        updateSlider(i);
    }
    Audio::get().effect("PauseMenu_Sound1", 1.0f);
}

void PauseMenu::closeOptions() {
    if (!options_) return;
    Audio::get().saveSettings();                                                 // GameManager.dat: BGMusicVolume / effectsVolume
    options_->removeFromParent();
    options_ = nullptr;
    optDrag_ = -1;
    Audio::get().effect("PauseMenu_Sound2", 1.0f);
}

void PauseMenu::updateSlider(int i) {
    if (!options_) return;
    const float v = i == 0 ? Audio::get().musicVolume() : Audio::get().sfxVolume();
    if (auto th = options_->getChildByTag(70 + i)) th->setPositionX(getContentSize().width / 2 + (v * 2.0f - 1.0f) * kOptThumbRange);
    if (auto lb = dynamic_cast<Label*>(options_->getChildByTag(72 + i))) {
        char buf[64]; std::snprintf(buf, sizeof(buf), i == 0 ? "BG Music Volume: %d%%" : "Effects Volume: %d%%", static_cast<int>(v * 100.0f + 0.5f));
        lb->setString(buf);
    }
}

bool PauseMenu::onBegan(const Vec2& p) {
    press_ = kPNone; pressIdx_ = -1; dragging_ = false; start_ = p;
    if (options_) {
        for (int i = 0; i < 2; ++i) {
            const float y = i == 0 ? 190.0f : 120.0f;
            if (std::fabs(p.y - y) <= 24.0f && std::fabs(p.x - getContentSize().width / 2) <= kOptThumbRange + 26.0f) {
                optDrag_ = i;
                onMoved(p);
                return true;
            }
        }
        return true;
    }
    if (alert_) return true;
    if (const int t = hitTab(p)) { press_ = kPTab; pressIdx_ = t; return true; }
    if (const int b = hitButton(p)) { press_ = kPButton; pressIdx_ = b; return true; }
    if (tab_ == 1) {
        if (arrowL_ && arrowL_->getBoundingBox().containsPoint(p)) { press_ = kPArrow; pressIdx_ = kArrowL; return true; }
        if (arrowR_ && arrowR_->getBoundingBox().containsPoint(p)) { press_ = kPArrow; pressIdx_ = kArrowR; return true; }
        const int s = hitSlot(p);
        if (s >= 0) { press_ = kPSlot; pressIdx_ = s; return true; }
        const int it = hitStrip(p);
        if (it >= 0) { press_ = kPStrip; pressIdx_ = it; return true; }
    }
    return true;
}

void PauseMenu::onMoved(const Vec2& p) {
    if (options_) {
        if (optDrag_ < 0) return;
        float x = p.x - getContentSize().width / 2;
        x = std::max(-kOptThumbRange, std::min(kOptThumbRange, x));
        const float v = std::floor((x / kOptThumbRange + 1.0f) * 50.0f + 0.5f) / 100.0f;     // valor entero 0..100 %
        if (optDrag_ == 0) Audio::get().setMusicVolume(v); else Audio::get().setSfxVolume(v);
        updateSlider(optDrag_);
        return;
    }
    if (!dragging_ && (press_ == kPStrip || press_ == kPSlot) && start_.distance(p) >= kDragStart) {      // ccTouchMoved: >10 px empieza el arrastre
        const std::string id = press_ == kPStrip ? ids_[static_cast<size_t>(pressIdx_)] : slots_[pressIdx_];
        if (id.empty()) return;
        dragging_ = true;
        if (hover_) {
            if (auto fr = SpriteFrameCache::getInstance()->getSpriteFrameByName(icon_(id))) hover_->setSpriteFrame(fr);
            hover_->setVisible(true);
        }
    }
    if (dragging_ && hover_) hover_->setPosition(p);
}

void PauseMenu::onEnded(const Vec2& p) {
    if (options_) {
        if (optDrag_ >= 0) { optDrag_ = -1; Audio::get().saveSettings(); LOGI("PAUSA volumenes musica=%d%% efectos=%d%%", static_cast<int>(Audio::get().musicVolume() * 100 + 0.5f), static_cast<int>(Audio::get().sfxVolume() * 100 + 0.5f)); return; }
        if (auto ex = options_->getChildByTag(kOptExit)) if (ex->getBoundingBox().containsPoint(p)) closeOptions();
        return;
    }
    if (alert_) {                                                                // FLAlertLayer: Cancel (tag 22) / Yes (tag 21)
        const Vec2 pa = alert_->convertToNodeSpace(convertToWorldSpace(p));
        auto hit = [&](int tag) { auto n = alert_->getChildByTag(tag); return n && n->getBoundingBox().containsPoint(pa); };
        if (hit(fl::ShopLayer::kTagAlertOk)) {
            Audio::get().effect("PauseMenu_Quit", 1.0f);
            const bool q = alertQuit_;
            alert_->removeFromParent(); alert_ = nullptr;
            if (q) { if (hooks_.quit) hooks_.quit(); } else if (hooks_.restart) hooks_.restart();
        } else if (hit(fl::ShopLayer::kTagAlertCancel)) { alert_->removeFromParent(); alert_ = nullptr; }
        return;
    }
    if (dragging_) {                                                             // itemMoveEnded: soltar sobre una ranura = moveHoverItemToSlot:; si no, hoveredItemReleased
        const std::string id = press_ == kPStrip ? ids_[static_cast<size_t>(pressIdx_)] : slots_[pressIdx_];
        const int dst = hitSlot(p);
        if (hover_) hover_->setVisible(false);
        dragging_ = false;
        if (dst >= 0) {
            if (press_ == kPSlot) std::swap(slots_[pressIdx_], slots_[dst]);     // ranura -> ranura: intercambio
            else {
                for (int i = 0; i < 3; ++i) if (slots_[i] == id) slots_[i].clear();   // un objeto ocupa una sola ranura
                slots_[dst] = id;
            }
            LOGI("PAUSA ranuras: [%s] [%s] [%s]", slots_[0].c_str(), slots_[1].c_str(), slots_[2].c_str());
            commitSlots();
        } else if (press_ == kPSlot) {                                           // soltado fuera: se vacia la ranura (unloadItem)
            slots_[pressIdx_].clear();
            LOGI("PAUSA ranura %d vaciada", pressIdx_ + 1);
            commitSlots();
        }
        press_ = kPNone;
        return;
    }
    // toque corto: solo cuenta si se suelta sobre lo mismo que se pulso
    switch (press_) {
    case kPTab:
        if (hitTab(p) == pressIdx_ && pressIdx_ != tab_) { Audio::get().effect("PauseMenu_Tab", 1.0f); showTab(pressIdx_); LOGI("PAUSA pestana %d", pressIdx_); }
        break;
    case kPButton:
        if (hitButton(p) != pressIdx_) break;
        if (pressIdx_ == kPlay) { if (hooks_.resume) hooks_.resume(); }
        else if (pressIdx_ == kReplay) openAlert(false);
        else if (pressIdx_ == kMenu) openAlert(true);
        else if (pressIdx_ == kSound) openOptions();
        else if (pressIdx_ == kUI) { if (hooks_.toggleUI) hooks_.toggleUI(); }
        break;
    case kPArrow:
        if (pressIdx_ == kArrowL) setPage(page_ - 1, true); else setPage(page_ + 1, true);
        break;
    case kPStrip: {                                                              // selectItem: describe; tocar el ya elegido lo equipa (equipItem:)
        if (hitStrip(p) != pressIdx_) break;
        const std::string id = ids_[static_cast<size_t>(pressIdx_)];
        if (selected_ == id) {
            if (!equipped(id)) {
                for (int i = 0; i < 3; ++i) if (slots_[i].empty()) { slots_[i] = id; LOGI("PAUSA equipa %s en la ranura %d", id.c_str(), i + 1); commitSlots(); break; }
            }
        } else selectItem(id);
        break;
    }
    case kPSlot:
        if (hitSlot(p) == pressIdx_ && !slots_[pressIdx_].empty()) selectItem(slots_[pressIdx_]);
        break;
    default: break;
    }
    press_ = kPNone;
}

}  // namespace fl
