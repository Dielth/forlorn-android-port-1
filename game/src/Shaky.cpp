#include "Shaky.h"

#include <algorithm>
#include <cmath>

USING_NS_CC;

namespace fl {

namespace {
constexpr float kShakeStep = 0.05f;      // MoveBy(0.05, +-5, 0) [V]
constexpr int kShakeRepeats = 3;         // CCRepeat times 3 [V]
constexpr float kShakeAmp = 5.0f;
constexpr float kFallTime = 0.7f;        // MoveBy(0.7, (0,-300)) con CCEaseIn rate 2 [V]
constexpr float kFallDist = 300.0f;
constexpr float kFallWait = 0.2f;        // CCDelayTime(0.2) antes de sleepAndDeactivate [V]
constexpr float kDefaultRespawn = 3.0f;  // delay 0 -> 3.0 (PlayLayer::createBlock:) [V]
constexpr float kFadeIn = 0.5f;          // [?]
}

void ShakyBlocks::build(const LevelDef& level, CollisionWorld* world, const Hooks& hooks) {
    world_ = world; hooks_ = hooks; blocks_.clear(); started_ = 0;
    for (size_t i = 0; i < level.blocks.size(); ++i) {
        const BlockDef& b = level.blocks[i];
        if (b.type != "shaky") continue;
        SB sb;
        sb.def = &b; sb.index = static_cast<int>(i);
        sb.sprite = hooks.spriteOf ? hooks.spriteOf(&b) : nullptr;
        sb.start = sb.sprite ? sb.sprite->getPosition() : b.pos;
        blocks_.push_back(std::move(sb));
    }
    // hijos: lockedTo = ID del 'shaky' (decorado y solidos)
    int kids = 0;
    for (size_t i = 0; i < level.blocks.size(); ++i) {
        const BlockDef& c = level.blocks[i];
        if (c.lockedTo.empty() || c.lockedTo == "0") continue;
        if (c.type != "disabled" && c.type != "solid") continue;
        for (auto& sb : blocks_) {
            if (sb.def->trapID.empty() || sb.def->trapID == "0" || sb.def->trapID != c.lockedTo || sb.def == &c) continue;
            Child ch;
            ch.def = &c; ch.sprite = hooks.spriteOf ? hooks.spriteOf(&c) : nullptr; ch.blockIndex = static_cast<int>(i);
            ch.start = ch.sprite ? ch.sprite->getPosition() : c.pos;
            sb.children.push_back(ch);
            ++kids;
            break;
        }
    }
    if (hooks.log) hooks.log("SHAKY bloques=" + std::to_string(blocks_.size()) + " hijos=" + std::to_string(kids));
}

void ShakyBlocks::setOffset(SB& b, const Vec2& off) {
    if (b.sprite) b.sprite->setPosition(b.start + off);
    if (world_) world_->shiftBlockSolids(b.index, off.x, off.y);
    for (const auto& c : b.children) {
        if (c.sprite) c.sprite->setPosition(c.start + off);
        if (world_ && c.def->type == "solid") world_->shiftBlockSolids(c.blockIndex, off.x, off.y);
    }
}

void ShakyBlocks::setVisible(SB& b, bool v) {
    if (b.sprite && !b.def->invisible) b.sprite->setVisible(v);
    for (const auto& c : b.children) if (c.sprite && !c.def->invisible) c.sprite->setVisible(v);
}

void ShakyBlocks::start(SB& b) {
    if (b.st != kIdle) return;                              // runningShaky
    b.st = kShake; b.t = 0; ++started_;
    if (hooks_.log) hooks_.log("SHAKY empieza a temblar bloque en (" + std::to_string(static_cast<int>(b.def->pos.x)) + "," + std::to_string(static_cast<int>(b.def->pos.y)) + ")");
}

void ShakyBlocks::respawn(SB& b) {
    b.st = kIdle; b.t = 0;
    setOffset(b, Vec2::ZERO);
    if (world_) {
        world_->setBlockEnabled(b.index, true);
        for (const auto& c : b.children) if (c.def->type == "solid") world_->setBlockEnabled(c.blockIndex, true);
    }
    setVisible(b, true);
    auto fadeIn = [&](Sprite* s, unsigned char op) { if (!s) return; s->stopAllActions(); s->setOpacity(0); s->runAction(FadeTo::create(kFadeIn, op)); };     // reactivateShaky: opacidad 0 -> base
    fadeIn(b.sprite, b.def->opacity);
    for (const auto& c : b.children) fadeIn(c.sprite, c.def->opacity);
    if (hooks_.log) hooks_.log("SHAKY reaparece bloque en (" + std::to_string(static_cast<int>(b.def->pos.x)) + "," + std::to_string(static_cast<int>(b.def->pos.y)) + ")");
}

void ShakyBlocks::update(float dt, int groundBlock) {
    for (auto& b : blocks_) {
        if (b.st == kIdle) {
            if (groundBlock == b.index && !b.def->activateByTrigger) start(b);
            continue;
        }
        b.t += dt;
        if (b.st == kShake) {
            const float total = 2 * kShakeStep * kShakeRepeats;
            if (b.t < total) {
                const float ph = std::fmod(b.t, 2 * kShakeStep) / kShakeStep;         // 0..1 ida, 1..2 vuelta
                setOffset(b, Vec2((ph < 1 ? ph : 2 - ph) * kShakeAmp, 0));
            } else {
                setOffset(b, Vec2::ZERO);
                if (world_) {                                  // disableBlock: dormido y sus hijos tambien
                    world_->setBlockEnabled(b.index, false);
                    for (const auto& c : b.children) if (c.def->type == "solid") world_->setBlockEnabled(c.blockIndex, false);
                }
                b.st = kFall; b.t = 0;
            }
        } else if (b.st == kFall) {
            const float u = std::min(1.0f, b.t / kFallTime);
            setOffset(b, Vec2(0, -kFallDist * u * u));         // CCEaseIn rate 2
            if (b.t >= kFallTime + kFallWait) {
                setVisible(b, false);                          // sleepAndDeactivate
                b.st = b.def->dontReactivate ? kGone : kWait; b.t = 0;
            }
        } else if (b.st == kWait) {
            const float delay = b.def->actionDelay > 0 ? b.def->actionDelay : kDefaultRespawn;
            if (b.t >= delay) respawn(b);
        }
    }
}

void ShakyBlocks::groupCall(const std::string& group, int mode) {
    if (group.empty() || group == "0" || mode != 0) return;
    for (auto& b : blocks_) if (b.def->groupID == group) start(b);
}

void ShakyBlocks::reset() {
    for (auto& b : blocks_) {
        if (b.st != kIdle || (b.sprite && !b.sprite->isVisible() && !b.def->invisible)) {
            b.st = kIdle; b.t = 0;
            setOffset(b, Vec2::ZERO);
            if (world_) {
                world_->setBlockEnabled(b.index, true);
                for (const auto& c : b.children) if (c.def->type == "solid") world_->setBlockEnabled(c.blockIndex, true);
            }
            setVisible(b, true);
            if (b.sprite) { b.sprite->stopAllActions(); b.sprite->setOpacity(b.def->opacity); }
        }
    }
}

}  // namespace fl
