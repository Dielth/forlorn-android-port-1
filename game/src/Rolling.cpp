#include "Rolling.h"

#include "Player.h"

#include <algorithm>
#include <cmath>

USING_NS_CC;

namespace fl {

namespace {
constexpr float kGravity = Player::kGravity * 0.5f;        // MovableBlock/RollingBlock::update: gravity * -0.5 * dt [V]
constexpr float kPi = 3.14159265f;
constexpr float kPadX = 400.0f, kPadY = 300.0f;            // seccion activa ~ vista ampliada [?]
constexpr float kKeepX = 700.0f, kKeepY = 500.0f;          // una rueda fuera de esto se desactiva
}

void RollingBlocks::build(const LevelDef& level, CollisionWorld* world, const Hooks& hooks) {
    world_ = world; hooks_ = hooks; wheels_.clear(); spawners_.clear(); spawned_ = 0;
    for (const auto& b : level.blocks) {
        if (b.type == "rolling") {
            Size sz = hooks.frameSize ? hooks.frameSize(b) : Size::ZERO;
            if (sz.width <= 0 || sz.height <= 0) continue;
            Wheel w;
            w.def = &b;
            w.sprite = hooks.spriteOf ? hooks.spriteOf(&b) : nullptr;
            w.home = w.pos = b.pos;
            w.w = sz.width; w.h = sz.height; w.speed = b.bSpeed;
            w.inset = (b.texture == "sn_frostlevel_trap_wheel.png" || b.texture == "sn_frostlevel_trap_wheel_small.png") ? 0.8f : 1.0f;
            const float circ = kPi * sz.width * w.inset;
            // RotateBy(circ/|speed|/60 s, -sign(speed) * -360): una vuelta por circunferencia recorrida
            w.spinDegPerSec = circ > 0 ? w.speed * 60.0f * 360.0f / circ : 0;
            // esperan dormidas en su sitio de origen (VISIBLES: forman la maquina del generador de las capturas 16/17) hasta que las suelta el generador
            wheels_.push_back(w);
        }
    }
    for (const auto& b : level.blocks) {
        if (b.type != "BlockObjectSpawner") continue;
        Spawner sp;
        sp.def = &b; sp.pos = b.pos; sp.timer = b.spawnInterval;
        for (size_t i = 0; i < wheels_.size(); ++i)
            if (!b.objSpawnGroupID.empty() && wheels_[i].def->globalGroupID == b.objSpawnGroupID) sp.wheels.push_back(static_cast<int>(i));
        spawners_.push_back(std::move(sp));
    }
    if (hooks.log) hooks.log("RODANTES ruedas=" + std::to_string(wheels_.size()) + " generadores=" + std::to_string(spawners_.size()));
}

void RollingBlocks::deactivate(Wheel& w) {
    w.active = false; w.vy = 0; w.pos = w.home;
    if (w.sprite) { w.sprite->setVisible(true); w.sprite->setPosition(w.home); w.sprite->setRotation(0); }      // resetObject: vuelve a su sitio de origen
}

void RollingBlocks::reset() {
    for (auto& w : wheels_) deactivate(w);
    for (auto& sp : spawners_) { sp.timer = sp.def->spawnInterval; sp.wasActive = false; }
}

void RollingBlocks::spawn(Spawner& sp) {
    std::vector<int> idle;
    int running = 0;
    for (int i : sp.wheels) { if (wheels_[i].active) ++running; else idle.push_back(i); }
    if (idle.empty()) return;
    if (sp.def->maxObjects != 0 && running >= sp.def->maxObjects) return;
    rng_ = rng_ * 1664525u + 1013904223u;
    Wheel& w = wheels_[idle[(rng_ >> 8) % idle.size()]];
    w.active = true; w.vy = 0; w.pos = sp.pos;
    if (w.sprite) { w.sprite->setPosition(w.pos); w.sprite->setRotation(0); w.sprite->setVisible(true); }
    ++spawned_;
    if (hooks_.log) hooks_.log("RODANTES suelta rueda en (" + std::to_string(static_cast<int>(sp.pos.x)) + "," + std::to_string(static_cast<int>(sp.pos.y)) + ")");
}

void RollingBlocks::update(float dtSec, const Box& view, const Box& playerBox, bool playerDead) {
    const float f = std::min(5.0f, dtSec * 60.0f);                 // unidades de fotograma de 60 FPS
    const Box act{view.l - kPadX, view.b - kPadY, view.r + kPadX, view.t + kPadY};
    for (auto& sp : spawners_) {
        const bool on = sp.pos.x > act.l && sp.pos.x < act.r && sp.pos.y > act.b && sp.pos.y < act.t;
        if (on && !sp.wasActive) sp.timer = sp.def->spawnInterval;          // al activarse la seccion arranca su temporizador
        sp.wasActive = on;
        if (!on || sp.def->spawnInterval <= 0) continue;
        sp.timer -= dtSec;
        if (sp.timer <= 0) { sp.timer += sp.def->spawnInterval; spawn(sp); }
    }
    const Box keep{view.l - kKeepX, view.b - kKeepY, view.r + kKeepX, view.t + kKeepY};
    for (auto& w : wheels_) {
        if (!w.active) continue;
        // gravedad y suelo (MovableBlock::update:)
        if (w.vy > -7.0f) w.vy -= kGravity * f;
        Vec2 p = w.pos;
        const MoveResult ry = world_->moveY(p, w.w, w.h, w.vy * f, false);
        if (ry.landed) w.vy = 0; else if (ry.hitCeiling && w.vy > 0) w.vy = 0;
        // avance horizontal (bSpeed puntos por fotograma); un escalon menor que el radio se sube: el original clasifica por el centro
        world_->moveX(p, w.w, w.h, w.speed * f, w.h * 0.5f);
        w.pos = p;
        if (w.sprite) { w.sprite->setPosition(p); w.sprite->setRotation(std::fmod(w.sprite->getRotation() + w.spinDegPerSec * dtSec, 360.0f)); }
#ifdef FL_DEBUG_HOOKS
        { static float acc = 0; acc += dtSec; if (acc > 0.3f) { acc = 0; float sy = -1; const bool has = world_->surfaceBelow(p.x, p.y + 60, p.y - 600, &sy);
            if (hooks_.log) hooks_.log("RODANTES_DIAG rueda (" + std::to_string((int)p.x) + "," + std::to_string((int)p.y) + ") vy=" + std::to_string(w.vy) + " h=" + std::to_string((int)w.h) + " suelo_bajo=" + (has ? std::to_string((int)sy) : std::string("-"))); } }
#endif
        if (p.y < 0 || p.x < keep.l || p.x > keep.r || p.y < keep.b || p.y > keep.t) { deactivate(w); continue; }
        // dano por contacto: Block tipo 4 -> takeDamage(damage, dmgType) con empuje (4,4)
        const float hw = w.w * w.inset * 0.5f, hh = w.h * w.inset * 0.5f;
        const Box bx{p.x - hw, p.y - hh, p.x + hw, p.y + hh};
        if (!playerDead && bx.l < playerBox.r && bx.r > playerBox.l && bx.b < playerBox.t && bx.t > playerBox.b && hooks_.damagePlayer)
            hooks_.damagePlayer(p, Vec2(4.0f, 4.0f), std::max(1, w.def->damagePoints), 5);
    }
}

}  // namespace fl
