#include "Checkpoints.h"
#include "SaveSlot.h"

#include "Particles.h"

#include <android/log.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

USING_NS_CC;

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FLGAME", __VA_ARGS__)

namespace fl {

namespace {
std::string keyFor(const std::string& level) { return slotPrefix() + "fl_cp_" + level; }

bool overlap(const Box& a, const Box& b) { return a.l < b.r && a.r > b.l && a.b < b.t && a.t > b.b; }

// posicion (en el bloque, desde su esquina inferior izquierda), recorrido, duracion, curva y balanceo de cada piedra: constantes de setupStones (significado inferido)
struct StoneDef { float x, y, rise, dur, rate, hover; };
const StoneDef kStones[5] = {
    {33.0f, 41.0f, 12.0f, 2.0f, 2.2f, 5.0f},
    {19.0f, 30.0f, 12.0f, 1.2f, 1.0f, 5.0f},
    {15.0f, 27.0f, 14.0f, 1.5f, 1.4f, 5.0f},
    {38.0f, 25.0f, 14.0f, 1.3f, 1.8f, 8.0f},
    {46.0f, 28.0f, 12.0f, 1.4f, 2.0f, 6.0f},
};

struct Saved { std::string last; bool fire = false; std::set<std::string> done; bool valid = false; };

Saved readSaved(const std::string& level) {
    Saved s;
    auto ud = UserDefault::getInstance();
    const std::string v = ud ? ud->getStringForKey(keyFor(level).c_str(), "") : "";
    if (v.empty()) return s;
    const size_t a = v.find(';'), b = a == std::string::npos ? a : v.find(';', a + 1);
    if (a == std::string::npos || b == std::string::npos) return s;
    s.last = v.substr(0, a); s.fire = v.substr(a + 1, b - a - 1) == "1";
    size_t pos = b + 1;
    while (pos < v.size()) {
        size_t e = v.find(',', pos);
        if (e == std::string::npos) e = v.size();
        if (e > pos) s.done.insert(v.substr(pos, e - pos));
        pos = e + 1;
    }
    s.valid = !s.last.empty();
    return s;
}
}  // namespace

Vec2 CheckpointSystem::spawnFor(const BlockDef& b, const Size& sz, float playerHeight) {
    return Vec2(b.pos.x, b.pos.y - sz.height * 0.5f + playerHeight * 0.5f + 5.0f);      // BlockCheckpoint::activateCheckpoint [verificado]
}

bool CheckpointSystem::savedStart(const LevelDef& level, const std::string& levelName, const std::function<Size(const BlockDef&)>& frameSize, float playerHeight, Vec2* pos, bool* fire) {
    const Saved s = readSaved(levelName);
    if (!s.valid) return false;
    for (const auto& b : level.blocks) {
        if (b.type != "checkpoint" || b.id != s.last) continue;
        const Size sz = frameSize ? frameSize(b) : Size(61, 30);
        if (pos) *pos = spawnFor(b, sz, playerHeight);
        if (fire) *fire = s.fire;
        return true;
    }
    return false;
}

void CheckpointSystem::clearSaved(const std::string& levelName) {
    auto ud = UserDefault::getInstance();
    if (!ud) return;
    ud->setStringForKey(keyFor(levelName).c_str(), "");
    ud->flush();
}

void CheckpointSystem::save(const std::string& lastUid, bool fire) const {
    auto ud = UserDefault::getInstance();
    if (!ud) return;
    std::string d;
    for (const auto& u : done_) { if (!d.empty()) d += ","; d += u; }
    ud->setStringForKey(keyFor(level_).c_str(), lastUid + ";" + (fire ? "1" : "0") + ";" + d);       // GameManager::passedCheckpoint:
    ud->flush();
}

int CheckpointSystem::activatedCount() const {
    int n = 0;
    for (const auto& c : cps_) n += c.active ? 1 : 0;
    return n;
}

void CheckpointSystem::build(const LevelDef& level, Node* actionLayer, const std::string& levelName, const Hooks& hooks, float playerHeight) {
    hooks_ = hooks; layer_ = actionLayer; level_ = levelName; playerH_ = playerHeight;
    cps_.clear(); done_.clear();
    const Saved sv = readSaved(levelName);
    auto cache = SpriteFrameCache::getInstance();
    auto fu = FileUtils::getInstance();
    if (!cache->getSpriteFrameByName("shine_circleStrong_half.png")) {
        for (const std::string& f : {std::string("lightSheet-hd.plist"), std::string("lightSheet.plist")})
            if (fu->isFileExist(f)) { cache->addSpriteFramesWithFile(f); break; }
    }
    for (const auto& b : level.blocks) {
        if (b.type != "checkpoint") continue;
        Cp c;
        c.def = &b;
        c.sprite = hooks_.spriteOf ? hooks_.spriteOf(&b) : nullptr;
        const Size sz = hooks_.frameSize ? hooks_.frameSize(b) : Size(61, 30);
        c.box = Box{b.pos.x - sz.width / 2, b.pos.y - sz.height / 2, b.pos.x + sz.width / 2, b.pos.y + sz.height / 2};
        if (!b.invisible && layer_) {
            const int z = c.sprite && c.sprite->getParent() ? c.sprite->getParent()->getLocalZOrder() : 0;
            const Vec2 origin(c.box.l, c.box.b);
            for (int i = 0; i < 5; ++i) {                    // piedras: dos fotogramas, apagada (_off) y encendida
                char off[48], on[48];
                snprintf(off, sizeof off, "checkpoint_stone_%02d_off.png", i + 1);
                snprintf(on, sizeof on, "checkpoint_stone_%02d.png", i + 1);
                Stone& s = c.stones[i];
                s.off = Sprite::createWithSpriteFrameName(off);
                s.lit = Sprite::createWithSpriteFrameName(on);
                s.rise = kStones[i].rise; s.dur = kStones[i].dur; s.rate = kStones[i].rate; s.hover = kStones[i].hover;
                if (!s.off || !s.lit) { s.off = s.lit = nullptr; continue; }
                s.off->setPosition(origin + Vec2(kStones[i].x, kStones[i].y));
                s.lit->setPosition(origin + Vec2(kStones[i].x, kStones[i].y));
                s.lit->setOpacity(0);
                layer_->addChild(s.off, z); layer_->addChild(s.lit, z);
            }
            c.godray = Sprite::createWithSpriteFrameName("shine_circleStrong_half.png");
            if (c.godray) {
                c.godray->setAnchorPoint(Vec2(0.5f, 0.0f));
                c.godray->setPosition(Vec2(b.pos.x, c.box.b));
                c.godray->setScaleY(250.0f / std::max(1.0f, c.godray->getContentSize().height));     // alto 250 [verificado]; el ancho final se supone
                c.godray->setScaleX(0.0f);
                c.godray->setOpacity(160);
                c.godray->setBlendFunc(BlendFunc::ADDITIVE);
                c.godray->setVisible(false);
                layer_->addChild(c.godray, z);
            }
            c.shine = createParticle("shineMedium.plist");
            c.sparkle = createParticle("checkpointSparkle.plist");
            for (ParticleSystemQuad* p : {c.shine, c.sparkle}) {
                if (!p) continue;
                p->setPositionType(ParticleSystem::PositionType::RELATIVE);
                p->setPosition(Vec2(b.pos.x, c.box.t));
                p->setAutoRemoveOnFinish(false);
                p->stopSystem();
                layer_->addChild(p, z + 1);
            }
        }
        if (sv.done.count(b.id)) { activate(c, sv.fire, true); }
        cps_.push_back(std::move(c));
    }
    done_ = sv.done;
    LOGI("CHECKPOINTS %zu en el nivel (%zu ya activados, ultimo guardado '%s')", cps_.size(), sv.done.size(), sv.last.c_str());
}

void CheckpointSystem::activate(Cp& c, bool fire, bool restored) {
    if (c.active) return;
    c.active = true;
    const BlockDef& b = *c.def;
    if (!restored) {
        if (!c.firstCall) {                                  // primera colision: llama a su grupo una sola vez (callGroupID)
            c.firstCall = true;
            if (!b.switchGroupID.empty() && b.switchGroupID != "0" && hooks_.callGroup) hooks_.callGroup(b.switchGroupID);
        }
        done_.insert(b.id);
        const Size sz(c.box.r - c.box.l, c.box.t - c.box.b);
        const Vec2 spawn = spawnFor(b, sz, playerH_);
        if (hooks_.activated) hooks_.activated(spawn, b.id);
        save(b.id, fire);
        LOGI("CHECKPOINT %s activado: reaparece en (%.0f,%.0f) postura %s", b.id.c_str(), spawn.x, spawn.y, fire ? "Fuego" : "Hielo");
    }
    if (b.invisible || !layer_) return;
    // piedras: suben y se encienden; despues oscilan (runCheckpointAnimation / runHoverAnimation:)
    for (auto& s : c.stones) {
        if (!s.off || !s.lit) continue;
        const float rise = s.rise, amp = s.hover, dur = s.dur, rate = s.rate;
        auto bob = [&](Node* n) {
            n->runAction(RepeatForever::create(Sequence::create(EaseInOut::create(MoveBy::create(1.0f, Vec2(0, amp)), 2.0f), EaseInOut::create(MoveBy::create(1.0f, Vec2(0, -amp)), 2.0f), nullptr)));
        };
        if (restored) {
            s.off->setPositionY(s.off->getPositionY() + rise); s.lit->setPositionY(s.lit->getPositionY() + rise);
            s.lit->setOpacity(255);
            bob(s.off); bob(s.lit);
        } else {
            for (Node* n : {static_cast<Node*>(s.off), static_cast<Node*>(s.lit)}) {
                n->runAction(Sequence::create(EaseInOut::create(MoveBy::create(dur, Vec2(0, rise)), rate), CallFunc::create([n, amp]() {
                    n->runAction(RepeatForever::create(Sequence::create(EaseInOut::create(MoveBy::create(1.0f, Vec2(0, amp)), 2.0f), EaseInOut::create(MoveBy::create(1.0f, Vec2(0, -amp)), 2.0f), nullptr)));
                }), nullptr));
            }
            s.lit->runAction(FadeIn::create(dur));
        }
    }
    if (c.godray) {
        c.godray->setVisible(true);
        if (restored) { c.godray->setScaleX(0.8f); c.godray->setOpacity(160); }
        else c.godray->runAction(ScaleTo::create(0.5f, 0.8f, c.godray->getScaleY()));
    }
    if (!restored) {
        if (c.shine) c.shine->resetSystem();
        if (c.sparkle) c.sparkle->resetSystem();
        // texto "Checkpoint" (goldFont): sube y se desvanece [duraciones y escalas aproximadas]
        Label* t = nullptr;
        for (const char* f : {"goldFont-hd.fnt", "goldFont.fnt"}) {
            if (!FileUtils::getInstance()->isFileExist(f)) continue;
            t = Label::createWithBMFont(f, "Checkpoint");
            if (t) break;
        }
        if (t) {
            const int z = c.sprite && c.sprite->getParent() ? c.sprite->getParent()->getLocalZOrder() : 0;
            t->setPosition(Vec2(b.pos.x, b.pos.y + 20.0f));
            t->setScale(0.2f);
            layer_->addChild(t, z + 2);
            t->runAction(Sequence::create(
                Spawn::create(EaseExponentialInOut::create(ScaleTo::create(0.6f, 0.7f)), EaseExponentialInOut::create(MoveBy::create(0.6f, Vec2(0, 45.0f))), nullptr),
                DelayTime::create(1.0f),
                Spawn::create(FadeOut::create(0.5f), ScaleTo::create(0.5f, 0.9f), nullptr),
                RemoveSelf::create(), nullptr));
        }
    }
}

void CheckpointSystem::update(float, const Box& pb, bool fire) {
    for (auto& c : cps_) {
        if (c.active) continue;
        if (overlap(pb, c.box)) activate(c, fire, false);
    }
}

}  // namespace fl
