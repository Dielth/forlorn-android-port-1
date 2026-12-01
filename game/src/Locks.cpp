#include "Locks.h"

#include "Particles.h"

#include <algorithm>
#include <sstream>

USING_NS_CC;

namespace fl {

int CombinationLocks::keyType(const std::string& w) {
    if (w == "RS") return 2;
    if (w == "RB") return 0;
    if (w == "BS") return 3;
    return 1;                                                    // BB (y cualquier otra) = circulo de hielo
}

void CombinationLocks::build(const LevelDef& level, const Hooks& hooks) {
    hooks_ = hooks; locks_.clear();
    auto* cache = SpriteFrameCache::getInstance();
    for (const auto& b : level.blocks) {
        if (b.type != "BlockCombinationLock") continue;
        Sprite* marker = hooks.spriteOf ? hooks.spriteOf(&b) : nullptr;
        if (!marker || !marker->getParent()) continue;
        marker->setVisible(false);                               // la textura del bloque es solo un marcador
        const float comp = marker->getScaleX() / std::max(0.01f, b.scale.x);
        Lock lk;
        lk.def = &b;
        const float w = b.lockSize.x > 0 ? b.lockSize.x : 59.0f, h = b.lockSize.y > 0 ? b.lockSize.y : 107.0f;
        lk.box = {b.pos.x - w / 2, b.pos.y - h / 2, b.pos.x + w / 2, b.pos.y + h / 2};
        lk.home = lk.box;
        lk.node = Node::create();
        lk.node->setPosition(b.pos);
        marker->getParent()->addChild(lk.node, marker->getLocalZOrder());
        std::vector<std::string> words;
        { std::istringstream is(b.combination); std::string t; while (is >> t) words.push_back(t); }
        const int n = static_cast<int>(words.size());
        const float step = n == 0 ? 0 : (h - 40.0f * n) / static_cast<float>(std::max(n - 1, 1)) + 40.0f;
        for (int i = 0; i < n; ++i) {
            Img im;
            im.type = keyType(words[i]);
            const bool sword = im.type == 2 || im.type == 3;
            const bool fire = im.type == 0 || im.type == 2;
            const std::string stem = sword ? "door_sword" : "door_circle";
            const std::string el = fire ? "fire" : "frost";
            auto fb = cache->getSpriteFrameByName(stem + ".png");
            auto fli = cache->getSpriteFrameByName(stem + "_" + el + ".png");
            auto ff = cache->getSpriteFrameByName(stem + "_" + el + "_flash.png");
            if (!fb || !fli || !ff) { if (hooks.log) hooks.log("LOCK faltan frames de " + stem + "_" + el); continue; }
            im.base = Sprite::createWithSpriteFrame(fb);
            im.base->setScale(comp);
            im.base->setPosition(Vec2(0, h / 2 - i * step - 20.0f));
            if (sword) im.base->setRotation(-45.0f);
            lk.node->addChild(im.base, 0);
            const Size cs = im.base->getContentSize();
            im.light = Sprite::createWithSpriteFrame(fli);
            im.flash = Sprite::createWithSpriteFrame(ff);
            im.light->setPosition(cs.width / 2, cs.height / 2);
            im.flash->setPosition(cs.width / 2, cs.height / 2);
            im.flash->setOpacity(0);
            im.base->addChild(im.light, 1);
            im.base->addChild(im.flash, 2);
            im.shine = fl::createParticle(fire ? "fireLockEffect.plist" : "frostLockEffect.plist");
            if (im.shine) {
                im.shine->setPosition(im.base->getPosition());
                im.shine->setAutoRemoveOnFinish(false);
                lk.node->addChild(im.shine, 3);
            }
            lk.imgs.push_back(im);
        }
        locks_.push_back(std::move(lk));
    }
    if (hooks.log) hooks.log("CERRADURAS bloques=" + std::to_string(locks_.size()));
}

void CombinationLocks::resetImg(Img& im, bool light) {
    if (!im.base) return;
    im.base->stopAllActions(); im.light->stopAllActions(); im.flash->stopAllActions();
    im.base->setOpacity(255);
    im.unlocked = false;
    if (light) { im.light->setOpacity(255); im.flash->setOpacity(0); }
    if (im.shine) { im.shine->setVisible(true); im.shine->resetSystem(); }     // showParticles
}

void CombinationLocks::setOffset(const BlockDef* def, const Vec2& off) {
    for (auto& lk : locks_) {
        if (lk.def != def) continue;
        lk.node->setPosition(def->pos + off);
        lk.box = {lk.home.l + off.x, lk.home.b + off.y, lk.home.r + off.x, lk.home.t + off.y};
    }
}

void CombinationLocks::reset() {
    for (auto& lk : locks_) {
        lk.node->stopAllActions();
        for (auto& im : lk.imgs) resetImg(im, true);
        lk.active = 0; lk.opened = false; lk.failCalled = false;
    }
}

bool CombinationLocks::testKey(Lock& lk, Img& im, int key) {
    (void)lk;
    // CombinationLockImage::testKey: tipo == golpe, o circulo de fuego con espada de fuego, o circulo de hielo con espada de hielo
    const bool ok = im.type == key || (im.type == 0 && key == 2) || (im.type == 1 && key == 3);
    im.light->stopAllActions(); im.flash->stopAllActions();
    if (ok) {                                                    // runPassAnimation
        im.unlocked = true;
        if (im.shine) im.shine->stopSystem();
        im.light->setOpacity(0);
        im.flash->setOpacity(255);
        im.flash->runAction(Sequence::create(DelayTime::create(0.3f), FadeOut::create(0.3f), nullptr));
    } else {                                                     // runFailAnimation
        im.light->setOpacity(255);
        im.flash->setOpacity(0);
        im.flash->runAction(Sequence::create(FadeIn::create(0.15f), FadeOut::create(0.3f), nullptr));
    }
    return ok;
}

void CombinationLocks::finalAnim(Lock& lk) {                    // runFinalLockAnimation -> runFinalAnimation:
    for (auto& im : lk.imgs) {
        im.flash->stopAllActions();
        im.light->setOpacity(0);
        im.flash->setOpacity(0);
        if (lk.def->fadeOnComplete) {
            auto base = im.base;
            im.flash->runAction(Sequence::create(DelayTime::create(0.1f), FadeIn::create(0.3f), CallFunc::create([base]() {
                base->stopAllActions(); base->runAction(FadeOut::create(0.3f));
            }), nullptr));
        } else {
            im.flash->runAction(Sequence::create(DelayTime::create(0.1f), FadeIn::create(0.3f), FadeOut::create(0.3f), nullptr));
        }
    }
}

bool CombinationLocks::willHit(const Box& r) const {
    for (const auto& lk : locks_)
        if (!lk.opened && !lk.imgs.empty() && r.l < lk.box.r && r.r > lk.box.l && r.b < lk.box.t && r.t > lk.box.b) return true;
    return false;
}

bool CombinationLocks::hit(const Box& rect, int type) {
    bool any = false;
    for (auto& lk : locks_) {
        if (lk.opened || lk.imgs.empty()) continue;
        if (!(rect.l < lk.box.r && rect.r > lk.box.l && rect.b < lk.box.t && rect.t > lk.box.b)) continue;
        any = true;
        Img& im = lk.imgs[lk.active];
        if (!testKey(lk, im, type)) {
            if (!lk.failCalled) { lk.failCalled = true; if (!lk.def->failGroupID.empty() && lk.def->failGroupID != "0" && hooks_.callGroup) hooks_.callGroup(lk.def->failGroupID); }
            if (lk.def->resetOnFail) { for (auto& o : lk.imgs) resetImg(o, true); lk.active = 0; }
            if (hooks_.log) hooks_.log("CERRADURA fallo: golpe " + std::to_string(type) + " contra ficha " + std::to_string(lk.active) + " (tipo " + std::to_string(im.type) + ")");
            continue;
        }
        if (hooks_.log) hooks_.log("CERRADURA acierto: ficha " + std::to_string(lk.active) + " (tipo " + std::to_string(im.type) + ") con golpe " + std::to_string(type));
        if (++lk.active < lk.imgs.size()) continue;
        lk.opened = true;                                          // todas abiertas
        if (!lk.def->passGroupID.empty() && lk.def->passGroupID != "0" && hooks_.callGroup) hooks_.callGroup(lk.def->passGroupID);
        if (hooks_.log) hooks_.log("CERRADURA abierta -> grupo '" + lk.def->passGroupID + "'");
        Lock* p = &lk;
        lk.node->runAction(Sequence::create(DelayTime::create(0.6f), CallFunc::create([this, p]() { finalAnim(*p); }), nullptr));
    }
    return any;
}

}  // namespace fl
