#include "Movable.h"

#include <algorithm>
#include <cmath>

USING_NS_CC;

namespace fl {

namespace {
constexpr float kPushSpeed = Player::kSpeed * 0.5f;          // xVelocity * 0.5 (Player::update:) [V]
constexpr float kGravity = Player::kGravity * 0.5f;          // MovableBlock::update: gravity * -0.5 * dt [V]
}

void MovableBlocks::build(const LevelDef& level, CollisionWorld* world, const Hooks& hooks) {
    world_ = world; hooks_ = hooks; blocks_.clear(); pulled_ = -1;
    for (const auto& b : level.blocks) {
        if (b.type != "movable") continue;
        Size sz = hooks.frameSize ? hooks.frameSize(b) : Size::ZERO;
        if (sz.width <= 0 || sz.height <= 0) continue;
        const float rot = std::fmod(std::fabs(b.rotation), 180.0f);
        if (std::fabs(rot - 90.0f) < 1.0f) std::swap(sz.width, sz.height);
        MB m;
        m.def = &b; m.sprite = hooks.spriteOf ? hooks.spriteOf(&b) : nullptr;
        m.w = sz.width; m.h = sz.height; m.start = m.pos = b.pos;
        m.solidIdx = world->addDynamic(boxOf(m), false);
        blocks_.push_back(m);
    }
    if (hooks_.log) hooks_.log("MOVABLES bloques=" + std::to_string(blocks_.size()));
}

void MovableBlocks::place(MB& m) {
    if (m.sprite) m.sprite->setPosition(m.pos);
    if (world_) world_->moveDynamic(m.solidIdx, boxOf(m));
}

void MovableBlocks::reset() {
    pulled_ = -1;
    for (auto& m : blocks_) { m.pos = m.start; m.vy = 0; place(m); }
}

float MovableBlocks::moveX(MB& m, float dx) {
    if (!world_ || std::fabs(dx) < 1e-4f) return 0;
    world_->setDynamicEnabled(m.solidIdx, false);               // no chocar consigo mismo (los demas bloques si cuentan: checkForCollisionWithMovable:)
    Vec2 p = m.pos;
    world_->moveX(p, m.w, m.h, dx);
    world_->setDynamicEnabled(m.solidIdx, true);
    const float moved = p.x - m.pos.x;
    m.pos = p;
    place(m);
    return moved;
}

// MovableBlock::collisionReact:: clasifica cada solido que toca por la posicion del CENTRO de la caja [V]: si el centro esta a la izquierda/derecha
// del solido y por debajo de su cara superior, es un choque lateral y la caja se desplaza en X hasta quedar pegada (x = minX - w/2 / maxX + w/2);
// solo si el centro esta por encima de la cara superior aterriza encima. El nivel 2 coloca la caja (5257.9, 1084.3) con 4 px de solape contra
// un muro: sin esta regla el port la subia de golpe encima de la repisa (+129 px) y no se podia tirar de ella.
void MovableBlocks::sideDepenetrate(MB& m) {
    for (int pass = 0; pass < 3; ++pass) {
        bool moved = false;
        for (const auto& so : world_->solids()) {
            if (so.dynamic || !so.enabled || so.oneWay) continue;
            const Box bb = boxOf(m);
            if (!(bb.l < so.box.r && bb.r > so.box.l && bb.b < so.box.t && bb.t > so.box.b)) continue;
            if (m.pos.y >= so.box.t) continue;                               // centro por encima: aterriza (lo resuelve moveY)
            if (m.pos.x <= so.box.l) { m.pos.x = so.box.l - m.w / 2; moved = true; }
            else if (m.pos.x >= so.box.r) { m.pos.x = so.box.r + m.w / 2; moved = true; }
        }
        if (!moved) break;
    }
}

void MovableBlocks::gravity(MB& m, float dt) {
    if (!world_) return;
    world_->setDynamicEnabled(m.solidIdx, false);
    const Vec2 before = m.pos;
    sideDepenetrate(m);
    world_->setDynamicEnabled(m.solidIdx, true);
    if (hooks_.log && (m.pos - before).length() > 0.01f)
        hooks_.log("MOVABLES caja desplazada de lado " + std::to_string(m.pos.x - before.x) + " (choque lateral, como collisionReact::)");
    if (m.vy > -7.0f) m.vy -= kGravity * dt;                    // MovableBlock::update: [V]
    world_->setDynamicEnabled(m.solidIdx, false);
    Vec2 p = m.pos;
    const MoveResult r = world_->moveY(p, m.w, m.h, m.vy * dt, false);
    world_->setDynamicEnabled(m.solidIdx, true);
    m.pos = p;
    if (r.landed) m.vy = 0;                                       // hitGround: yVel = 0 (la particula movable_landing_snow no se porta: [?])
    else if (r.hitCeiling && m.vy > 0) m.vy = 0;
    place(m);
}

void MovableBlocks::update(float dt, Player& pl, PlayerInput& in) {
    if (blocks_.empty()) return;
    if (pushSfxCd_ > 0) pushSfxCd_ -= dt;
    for (auto& m : blocks_) gravity(m, dt);
    if (hooks_.log && logFrames_ < 600 && ++logFrames_ % 150 == 1)
        for (size_t i = 0; i < blocks_.size(); ++i)
            hooks_.log("MOVABLES caja " + std::to_string(i) + " tam=" + std::to_string(blocks_[i].w) + "x" + std::to_string(blocks_[i].h) +
                       " inicio=(" + std::to_string(blocks_[i].start.x) + "," + std::to_string(blocks_[i].start.y) + ") ahora=(" +
                       std::to_string(blocks_[i].pos.x) + "," + std::to_string(blocks_[i].pos.y) + ")");

    const Box pb = pl.box();
    const int dir = in.right ? 1 : (in.left ? -1 : 0);
    const bool ground = pl.onGround() && !pl.dead() && !pl.dodging();

    // ---- tirar (Player::pushButton:5 -> lookForPullable; releaseButton:5)
    if (pulled_ >= 0 && (!in.attackHeld || !ground)) { pulled_ = -1; if (pl.blockMode() == 2) pl.setBlockMode(0); }
    if (pulled_ < 0 && ground && in.attackPressed) {
        const int face = pl.facingLeft() ? -1 : 1;
        // getControlRect:3: caja delante del jugador [alcance 32: supuesto]
        const Box cr = face > 0 ? Box{pb.r, pb.b, pb.r + 32.0f, pb.t} : Box{pb.l - 32.0f, pb.b, pb.l, pb.t};
        for (size_t i = 0; i < blocks_.size(); ++i) {
            const Box bb = boxOf(blocks_[i]);
            if (cr.l < bb.r && cr.r > bb.l && cr.b < bb.t && cr.t > bb.b) {
                pulled_ = static_cast<int>(i); pullSide_ = face;
                // offsetPlayerX: el jugador queda pegado al bloque
                pl.nudge(Vec2(face > 0 ? bb.l - pb.r : bb.r - pb.l, 0));
                in.attackPressed = false;                         // el ataque se usa para agarrar: no golpea ni dispara
                if (hooks_.log) hooks_.log("MOVABLES agarra bloque " + std::to_string(i) + " lado " + std::to_string(face));
                break;
            }
        }
    }
    if (pulled_ >= 0) {
        in.attackPressed = false;
        MB& m = blocks_[pulled_];
        if (dir == -pullSide_) {                                  // caminar en sentido contrario al bloque: ambos a media velocidad
            const float moved = moveX(m, dir * kPushSpeed * dt);
            if (std::fabs(moved) > 1e-3f) {
                pl.nudge(Vec2(moved, 0));
                pl.setBlockMode(2, pullSide_);
                if (pushSfxCd_ <= 0 && hooks_.sfx) { hooks_.sfx("OOT_Block_Push"); pushSfxCd_ = 40.0f; }
            } else pl.setBlockMode(0);
            in.left = in.right = false;                           // el jugador ya se ha movido con el bloque
        } else pl.setBlockMode(2, pullSide_);                     // agarrado y quieto
        return;
    }

    // ---- empujar: andar contra el bloque en el suelo [I]
    int pushed = -1;
    if (ground && dir != 0) {
        for (size_t i = 0; i < blocks_.size(); ++i) {
            const Box bb = boxOf(blocks_[i]);
            const bool vOverlap = pb.b < bb.t - 6.0f && pb.t > bb.b + 4.0f;
            const bool touching = dir > 0 ? (pb.r > bb.l - 4.0f && pb.r < bb.l + 4.0f && pb.l < bb.l)
                                          : (pb.l < bb.r + 4.0f && pb.l > bb.r - 4.0f && pb.r > bb.r);
            if (vOverlap && touching) {
                const float moved = moveX(blocks_[i], dir * kPushSpeed * dt);
                if (std::fabs(moved) > 1e-3f) {
                    pl.nudge(Vec2(moved, 0));
                    in.left = in.right = false;                   // el jugador avanza con el bloque
                    pushed = static_cast<int>(i);
                    if (pushSfxCd_ <= 0 && hooks_.sfx) { hooks_.sfx("OOT_Block_Push"); pushSfxCd_ = 40.0f; }
                }
                break;
            }
        }
    }
    if (pushed >= 0) pl.setBlockMode(1, dir);
    else if (pl.blockMode() == 1) pl.setBlockMode(0);
}

}  // namespace fl
