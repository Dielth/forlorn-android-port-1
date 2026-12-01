#include "Spotlight.h"

#include <algorithm>
#include <cmath>

USING_NS_CC;

namespace fl {

namespace {
constexpr float kFadeSeconds = 1.0f;     // [?] CCActionTween::actionWithDuration (el valor se pierde en el desensamblado)
}

Spotlight::~Spotlight() {
    if (lightRoot_) { lightRoot_->release(); lightRoot_ = nullptr; }
}

void Spotlight::build(Node* host, int z, const Size& vs) {
    if (rt_ || !host) return;
    lightRoot_ = Node::create();
    lightRoot_->retain();
    rt_ = RenderTexture::create(static_cast<int>(vs.width * k_), static_cast<int>(vs.height * k_), backend::PixelFormat::RGBA8888);
    if (!rt_) return;
    rt_->setPosition(Vec2(vs.width / 2, vs.height / 2));
    rt_->setScale(1.0f / k_);
    host->addChild(rt_, z);
    if (auto sp = rt_->getSprite()) {
        BlendFunc over = {backend::BlendFactor::SRC_ALPHA, backend::BlendFactor::ONE_MINUS_SRC_ALPHA};
        sp->setBlendFunc(over);
        sp->setOpacity(0);
    }
    rt_->setVisible(false);
    playerLight_ = Sprite::createWithSpriteFrameName("shine_circleStrong.png");
    if (playerLight_) {
        playerLight_->setScale(0.9f, 1.2f);
        addLight(playerLight_);
    }
    activate(175, false);                       // FLSpotLight::initWithParent:z: -> activateSpotlightSystemWithOpacity:0xAF Fade:NO
}

void Spotlight::addLight(Sprite* s) {
    if (!s || !lightRoot_) return;
    BlendFunc erase = {backend::BlendFactor::ZERO, backend::BlendFactor::ONE_MINUS_SRC_ALPHA};   // glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_ALPHA)
    s->setBlendFunc(erase);
    lightRoot_->addChild(s);
}

void Spotlight::activate(int opacity, bool fade) {
    if (!rt_) return;
    opacity = std::max(0, std::min(255, opacity));
    const bool wasActive = active_;
    active_ = true; alpha_ = opacity;
    rt_->setVisible(true);
    target_ = static_cast<float>(opacity);
    if (!wasActive && !fade) cur_ = target_;
    if (!fade) { cur_ = target_; rate_ = 0; }
    else rate_ = std::fabs(target_ - cur_) / kFadeSeconds;
}

void Spotlight::deactivate(bool fade) {
    if (!rt_ || !active_) return;
    active_ = false; alpha_ = 0;
    target_ = 0;
    if (!fade) { cur_ = 0; rate_ = 0; rt_->setVisible(false); }
    else rate_ = std::fabs(cur_ - 0.0f) / kFadeSeconds;
}

void Spotlight::update(float dt, const Vec2& worldPos, float worldScale, const Vec2& playerPos, bool playerVisible) {
    if (!rt_) return;
    if (cur_ != target_) {
        const float step = rate_ * dt;
        if (rate_ <= 0 || std::fabs(target_ - cur_) <= step) cur_ = target_;
        else cur_ += (target_ > cur_) ? step : -step;
    }
    if (!active_ && cur_ <= 0.0f) { rt_->setVisible(false); return; }      // stopSpotlightSystem: deja de actualizarse
    rt_->setVisible(true);
    if (auto sp = rt_->getSprite()) sp->setOpacity(static_cast<uint8_t>(std::max(0.0f, std::min(255.0f, cur_))));
    if (playerLight_) {
        playerLight_->setPosition(playerPos + Vec2(0, -2));                // PlayLayer::update: jugador + (0, -2)
        playerLight_->setVisible(playerVisible);
    }
    lightRoot_->setPosition(worldPos * k_);
    lightRoot_->setScale(worldScale * k_);
    auto renderer = Director::getInstance()->getRenderer();
    rt_->beginWithClear(0, 0, 0, 1);                                       // glClear(0,0,0,255): oscuridad total
    lightRoot_->visit(renderer, Mat4::IDENTITY, Node::FLAGS_TRANSFORM_DIRTY);
    rt_->end();
}

}  // namespace fl
