#include "Fireflies.h"

#include <algorithm>
#include <cmath>

USING_NS_CC;

namespace fl {

namespace {
constexpr float kChaseRadius = 70.0f;      // Firefly::update: DAT 70.0 [supuesto: es el radio de activacion]
constexpr float kPickupDist = 20.0f;       // scale * 0.5 * 20 en el original; con el sprite de 11 puntos se usa un minimo de 14
constexpr float kFadeFrames = 18.0f;       // fadeAction: tween de 0,1 s en el original; se alarga para que se vea [supuesto]
}

void FireflySystem::build(const LevelDef& level, Node* parent, int z, const Hooks& hooks) {
    hooks_ = hooks; f_.clear(); collected_ = 0;
    if (!parent || level.fireflies.empty()) return;
    auto cache = SpriteFrameCache::getInstance();
    for (const char* sheet : {"FireflySheet-hd.plist", "FireflySheet.plist"})
        if (FileUtils::getInstance()->isFileExist(sheet)) { cache->addSpriteFramesWithFile(sheet); break; }
    if (!cache->getSpriteFrameByName("smallFairy.png")) { if (hooks_.log) hooks_.log("FIREFLIES falta smallFairy.png: sin luciernagas"); return; }
    for (const auto& d : level.fireflies) {
        F f; f.start = f.pos = d.pos; f.scale = d.scale;
        f.body = Sprite::createWithSpriteFrameName("smallFairy.png");
        f.flash = Sprite::createWithSpriteFrameName("smallFairy.png");
        if (!f.body || !f.flash) continue;
        f.body->setBlendFunc(BlendFunc::ADDITIVE);                    // se dibuja en la hoja 'blendedSheet' (mezcla aditiva)
        f.flash->setBlendFunc(BlendFunc::ADDITIVE);
        f.body->setPosition(f.pos); f.flash->setPosition(f.pos);
        f.body->setVisible(false); f.flash->setVisible(false);
        parent->addChild(f.body, z); parent->addChild(f.flash, z);
        f_.push_back(f);
    }
    if (hooks_.log) hooks_.log("FIREFLIES luciernagas=" + std::to_string(f_.size()));
}

void FireflySystem::reset() {
    for (auto& f : f_) {
        if (f.done) continue;                                         // skipReset: las recogidas no reaparecen
        f.pos = f.start; f.chasing = false; f.speed = 0; f.fade = -1.0f; f.visible = false;
        if (f.body) { f.body->setVisible(false); f.body->setOpacity(255); }
        if (f.flash) f.flash->setVisible(false);
    }
}

void FireflySystem::update(float dt, const Vec2& player, const Rect& view) {
    const Rect act(view.origin.x - 150.0f, view.origin.y - 150.0f, view.size.width + 300.0f, view.size.height + 300.0f);
    for (auto& f : f_) {
        if (f.done || !f.body) continue;
        const bool inSection = act.containsPoint(f.start) || f.chasing;
        if (!inSection) { if (f.visible) { f.visible = false; f.body->setVisible(false); f.flash->setVisible(false); } continue; }
        if (!f.visible) { f.visible = true; f.body->setVisible(true); f.flash->setVisible(true); }   // activateObject: visible + idle
        f.t += dt;
        const float dist = f.pos.getDistance(player);
        if (!f.chasing) {
            if (dist < kChaseRadius * std::max(1.0f, f.scale)) { f.chasing = true; f.speed = 1.5f; if (hooks_.log) hooks_.log("FIREFLIES empieza a perseguir"); }
            else f.pos = f.start + Vec2(std::sin(f.t * 0.035f) * 4.0f, std::sin(f.t * 0.0523f) * 9.0f);   // idle: sube y baja (bezier de 2 s)
        }
        if (f.chasing && f.fade < 0.0f) {
            f.speed = std::min(7.0f, f.speed + 0.12f * dt);                                // speedBoost
            const Vec2 to = player + Vec2(0, 10.0f) - f.pos;
            const float len = to.length();
            if (len > 0.001f) f.pos += to / len * std::min(len, f.speed * dt);
            if (f.pos.getDistance(player + Vec2(0, 10.0f)) < std::max(14.0f, kPickupDist * 0.5f * f.scale)) f.fade = 0.0f;   // runOnce: dormir + fadeAction
        }
        float op = 1.0f, sc = f.scale;
        if (f.fade >= 0.0f) {
            f.fade += dt;
            const float u = std::min(1.0f, f.fade / kFadeFrames);
            op = 1.0f - u; sc = f.scale * (1.0f - 0.9f * u);                               // encoge hasta 0,1 y desvanece
            if (u >= 1.0f) {                                                              // Firefly::pickup -> pickupFirefly; chaseFinished (skipReset)
                f.done = true; ++collected_;
                f.body->setVisible(false); f.flash->setVisible(false);
                if (hooks_.sfx) hooks_.sfx("fireflyPickup");
                if (hooks_.log) hooks_.log("FIREFLIES recogida " + std::to_string(collected_) + "/" + std::to_string(f_.size()));
                continue;
            }
        }
        const float pulse = 1.0f + 0.1f * std::sin(f.t * 0.13f);                          // tween de escala en bucle (1 -> 1,1 -> 1)
        f.body->setPosition(f.pos); f.flash->setPosition(f.pos);
        f.body->setScale(sc * pulse * 1.5f);
        f.flash->setScale(sc * 4.0f * (0.8f + 0.2f * std::sin(f.t * 0.2f)));              // flashSprite: destello que late
        f.body->setOpacity(static_cast<GLubyte>(255.0f * op));
        f.flash->setOpacity(static_cast<GLubyte>(110.0f * op * (0.6f + 0.4f * std::sin(f.t * 0.2f + 1.0f))));
    }
}

}  // namespace fl
