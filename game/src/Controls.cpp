#include "Controls.h"

#include <algorithm>

USING_NS_CC;

namespace fl {

Controls* Controls::create(const Size& design) {
    auto c = new (std::nothrow) Controls();
    if (c && c->init(design)) { c->autorelease(); return c; }
    delete c;
    return nullptr;
}

bool Controls::init(const Size& design) {
    if (!Node::init()) return false;
    auto cache = SpriteFrameCache::getInstance();
    for (const char* sheet : {"UISheet-hd.plist", "UISheet.plist"}) {
        if (FileUtils::getInstance()->isFileExist(sheet)) { cache->addSpriteFramesWithFile(sheet); break; }
    }
    // [S] disposicion supuesta: D-pad abajo a la izquierda; ataque y salto abajo a la derecha
    dpad_ = Sprite::createWithSpriteFrameName("Dpad_Btn.png");
    jump_ = Sprite::createWithSpriteFrameName("Jump_Btn.png");
    attack_ = Sprite::createWithSpriteFrameName("Attack_Btn.png");
    if (!dpad_ || !jump_ || !attack_) return true;     // defensivo: sin sprites no hay controles tactiles, pero no hay crash
    const float m = 8.0f;
    dpad_->setPosition(Vec2(m + dpad_->getContentSize().width / 2 + 2, m + dpad_->getContentSize().height / 2));
    jump_->setPosition(Vec2(design.width - m - jump_->getContentSize().width / 2, m + jump_->getContentSize().height / 2));
    attack_->setPosition(Vec2(jump_->getPositionX() - jump_->getContentSize().width / 2 - attack_->getContentSize().width / 2 - 6,
                              m + attack_->getContentSize().height / 2 + 2));
    for (Sprite* s : {dpad_, jump_, attack_}) { s->setOpacity(215); addChild(s); }

    // retrato del mago = boton de pausa (ControlLayer: menuIcon.png, ancla (0,1), posicion (2, alto-3)) [verificado]
    menu_ = Sprite::createWithSpriteFrameName("menuIcon.png");
    if (menu_) { menu_->setAnchorPoint(Vec2(0, 1)); menu_->setPosition(Vec2(2.0f, design.height - 3.0f)); addChild(menu_); }
    // hueco de objeto rapido arriba a la derecha (FLItemButton, mochila): posicion y escala medidas de la captura, no del binario [medido]
    item_ = Sprite::createWithSpriteFrameName("interface_item_slot.png");
    if (item_) { item_->setScale(0.55f); item_->setPosition(Vec2(design.width - 29.0f, design.height - 26.0f)); addChild(item_); }

    auto l = EventListenerTouchAllAtOnce::create();
    l->onTouchesBegan = [this](const std::vector<Touch*>& ts, Event*) {
        if (!enabled_) return;
        for (Touch* t : ts) {
            const int r = roleAt(t->getLocation());
            roleOfTouch_[t->getID()] = r;
            if (r == kDpad) {
                dpadX_[t->getID()] = t->getLocation().x;
                // ControlLayer::ccTouchBegan: doble toque en la cruceta (<= 0,25 s, mismo lado) -> pushButton:11 (izquierda) / 12 (derecha) = Player::dodge:
                const int dir = (dpad_ && t->getLocation().x < dpad_->getPositionX()) ? 2 : 1;
                if (lastTapT_ < 0 || dir != lastTapDir_) { lastTapT_ = clock_; lastTapDir_ = dir; }
                else if (clock_ - lastTapT_ <= 0.25f) { dashEdge_ = dir == 1 ? 1 : -1; lastTapT_ = -1; lastTapDir_ = 0; }
                else { lastTapT_ = clock_; lastTapDir_ = dir; }
            }
            else if (r == kJump) { jumpHeld_ = true; jumpEdge_ = true; }
            else if (r == kAttack) { attackHeld_ = true; attackEdge_ = true; }
            else if (r == kMenu) menuEdge_ = true;
            else if (r == kItem) { itemTouch_ = t->getID(); itemHold_ = 0; fanOpen_ = false; fanPos_ = t->getLocation(); }   // startItemTimer
            else if (r == kAction) actionEdge_ = true;
            else if (r == kNone && stanceOn_) stanceEdge_ = true;     // cualquier otro toque: cambia de postura (pushButton:7)
        }
        refresh();
    };
    l->onTouchesMoved = [this](const std::vector<Touch*>& ts, Event*) {
        if (!enabled_) return;
        for (Touch* t : ts) {
            auto it = roleOfTouch_.find(t->getID());
            if (it != roleOfTouch_.end() && it->second == kDpad) dpadX_[t->getID()] = t->getLocation().x;
            if (t->getID() == itemTouch_) fanPos_ = t->getLocation();
        }
        refresh();
    };
    auto release = [this](const std::vector<Touch*>& ts, Event*) {
        for (Touch* t : ts) {
            auto it = roleOfTouch_.find(t->getID());
            if (it == roleOfTouch_.end()) continue;
            if (it->second == kJump) jumpHeld_ = false;
            if (it->second == kAttack) attackHeld_ = false;
            if (it->second == kDpad) dpadX_.erase(t->getID());
            if (it->second == kItem && t->getID() == itemTouch_) {                  // ControlLayer::releasedItemTouch:
                if (fanOpen_) { fanReleaseEdge_ = true; fanReleasePos_ = t->getLocation(); }
                else if (item_ && item_->getBoundingBox().containsPoint(t->getLocation())) itemEdge_ = true;     // toque corto dentro del boton: activa el objeto
                fanOpen_ = false; itemTouch_ = -1;
            }
            roleOfTouch_.erase(it);
        }
        refresh();
    };
    l->onTouchesEnded = release;
    l->onTouchesCancelled = release;
    _eventDispatcher->addEventListenerWithSceneGraphPriority(l, this);
    scheduleUpdate();
    return true;
}

int Controls::roleAt(const Vec2& p) const {
    auto hit = [&](Sprite* s, float grow) {
        if (!s) return false;
        Rect r = s->getBoundingBox();
        r.origin.x -= grow; r.origin.y -= grow; r.size.width += 2 * grow; r.size.height += 2 * grow;
        return r.containsPoint(p);
    };
    if (hit(menu_, 0)) return kMenu;
    if (hit(dpad_, 14)) return kDpad;
    if (hit(jump_, 10)) return kJump;
    if (hit(attack_, 10)) return kAttack;
    if (hit(item_, 0)) return kItem;
    if (actionOn_ && actionRect_.containsPoint(p)) return kAction;
    if (ignoreRect_.containsPoint(p)) return kIgnored;
    return kNone;
}

void Controls::refresh() {
    left_ = right_ = false;
    if (dpad_) {
        const float cx = dpad_->getPositionX();
        for (auto& kv : dpadX_) {
            if (kv.second < cx - 4) left_ = true;
            else if (kv.second > cx + 4) right_ = true;
        }
    }
    auto setFrame = [](Sprite* s, const char* up, const char* down, bool pressed) {
        if (!s) return;
        auto f = SpriteFrameCache::getInstance()->getSpriteFrameByName(pressed ? down : up);
        if (f) s->setSpriteFrame(f);
    };
    setFrame(dpad_, "Dpad_Btn.png", "Dpad_Btn_Dwn.png", left_ || right_);
    setFrame(jump_, "Jump_Btn.png", "Jump_Btn_Dwn.png", jumpHeld_);
    setFrame(attack_, "Attack_Btn.png", "Attack_Btn_Dwn.png", attackHeld_);
}

void Controls::releaseAll() {
    roleOfTouch_.clear(); dpadX_.clear();
    jumpHeld_ = attackHeld_ = jumpEdge_ = attackEdge_ = stanceEdge_ = menuEdge_ = itemEdge_ = actionEdge_ = false;
    fanOpen_ = fanOpenEdge_ = fanReleaseEdge_ = false; itemTouch_ = -1;
    refresh();
}

void Controls::update(float dt) {
    clock_ += dt;
    if (itemTouch_ >= 0 && !fanOpen_ && enabled_) {
        itemHold_ += dt;
        if (itemHold_ >= 0.2f) { fanOpen_ = true; fanOpenEdge_ = true; }               // CCDelayTime 0,2 -> showItemSelectMenu [verificado]
    }
}

void Controls::setEnabled(bool on) {
    if (on == enabled_) return;
    enabled_ = on;
    if (!on) releaseAll();
}

PlayerInput Controls::poll() {
    PlayerInput in;
    in.left = left_; in.right = right_; in.jumpHeld = jumpHeld_;
    in.jumpPressed = jumpEdge_; in.attackPressed = attackEdge_; in.stancePressed = stanceEdge_;
    in.attackHeld = attackHeld_; in.dashDir = dashEdge_;
    jumpEdge_ = attackEdge_ = stanceEdge_ = false; dashEdge_ = 0;
    return in;
}

}  // namespace fl
