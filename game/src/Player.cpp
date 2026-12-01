#include "Player.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

USING_NS_CC;

namespace fl {

namespace {
enum AnimState { kIdle = 0, kRun = 1, kJumpUp = 2, kJumpMid = 3, kJumpFall = 4, kHurt = 5, kDeath = 6, kAttack = 7, kCast = 8, kRoll = 9, kPush = 10, kPull = 11 };
constexpr float kDodgeSpeed = 10.0f;        // Player::dodge: DAT_000187d8/dc = +-10 [verificado]
constexpr float kDodgeTime = 0.4f;          // CCRotateBy / CCDelayTime 0x3ecccccd = 0,4 s [verificado en el desensamblado]
constexpr float kDodgeSpin = 400.0f;        // rotValue +-400 grados [verificado]
constexpr float kDodgeHeight = 40.0f;       // la posicion baja 20 al empezar y sube 20 al acabar (0xc1a00000 / 0x41a00000) -> caja de 40 de alto [inferido]
}

// C++11: las constantes estaticas usadas por referencia (std::max...) necesitan definicion fuera de la clase
constexpr float Player::kWidth;
constexpr float Player::kHeight;
constexpr float Player::kSpeed;
constexpr float Player::kAccel;
constexpr float Player::kGravity;
constexpr float Player::kJumpVel;
constexpr float Player::kJumpHoldMax;
constexpr float Player::kTerminalVel;
constexpr int Player::kMaxHealth;
bool Player::godMode = false;
bool Player::melee3Unlocked = true;

void Player::init(Node* parent, int z, const Vec2& spawn) {
    auto cache = SpriteFrameCache::getInstance();
    // el jugador empieza en postura "Frost" (Player::init: stance = "Frost"); el resto de posturas, mas adelante
    for (const char* base : {"Frost_Main_Character_spritesheet_01", "Fire_Main_Character_spritesheet_01"}) {
        for (const std::string sheet : {std::string(base) + "-hd.plist", std::string(base) + ".plist"})
            if (FileUtils::getInstance()->isFileExist(sheet)) { cache->addSpriteFramesWithFile(sheet); break; }
    }
    pos_ = spawn;
    sprite_ = Sprite::createWithSpriteFrameName("Frost_Idle1_Anim_001.png");
    if (!sprite_) sprite_ = Sprite::create();         // defensivo: sin frame no hay crash, solo no se dibuja
    sprite_->setPosition(pos_);
    parent->addChild(sprite_, z);
    onGround_ = false; canJump_ = false;
    apexY_ = takeoffY_ = pos_.y;
}

void Player::respawn(const Vec2& p) {
    if (dodging_) endDodge();
    blockMode_ = 0;
    pos_ = p;
    vx_ = vy_ = 0; friction_ = 1.0f; fadeVelocity_ = false;
    onGround_ = false; isJumping_ = false; canJump_ = false; upKeyDown_ = upKeyHeld_ = false;
    apexY_ = takeoffY_ = p.y;
    if (sprite_) sprite_->setPosition(pos_);
}

void Player::startAttack() {
    // combo de 3 golpes (melee1/2/3): se encadena si se pulsa dentro de 0.25 s tras el anterior
    attackGround_ = onGround_;
    if (!onGround_) stage_ = 0;
    else stage_ = (comboT_ > 0 && stage_ >= 1 && stage_ < (melee3Unlocked ? 3 : 2)) ? stage_ + 1 : 1;
    attackDur_ = stage_ == 3 ? 0.40f : 0.32f;                      // duracion total: suposicion (frames de la animacion)
    attackT_ = attackDur_;
    swingDelay_ = onGround_ ? 0.13f : 0.06f;                       // Player::performMeleeAttack: DAT 0.13 (suelo) / 0.06 (aire)
    swingPending_ = true; swingNow_ = false; atkAnimT_ = 0; animState_ = -1;
}

// Player::dodge: (pushButton:11 izquierda / 12 derecha): freezeActor + propellActor:(+-10, 0) + dodging + yVelocity = 0 + giro de 400 grados en 0,4 s
// y dodgeFinished al acabar. En el aire (airDash) solo con kItemWings: mismo impulso, sin gravedad (setGravityModifier) durante 0,4 s.
void Player::startDodge(int dir, bool air) {
    dodging_ = true; dodgeAir_ = air; dodgeT_ = kDodgeTime;
    vx_ = dir * kDodgeSpeed * (1.0f + 0.5f * static_cast<float>(bootsRank_)); fadeVelocity_ = true; vy_ = 0;      // Player::dodge: x(1 + rango*0,5) con kItemQuickBoots [V]
    trailT_ = 0;
    isJumping_ = false; upKeyDown_ = false; upKeyHeld_ = false; canJump_ = false;
    facingLeft_ = dir < 0;
    attackT_ = 0; swingPending_ = false; swingNow_ = false; shotPending_ = false; shotT_ = castDur_;
    if (!air) { h_ = kDodgeHeight; pos_.y -= (kHeight - kDodgeHeight) * 0.5f; }
    animState_ = -1; animT_ = 0;
    dodgeSpin_ = dir * kDodgeSpin;
}

void Player::endDodge() {                                   // Player::dodgeFinished / airDashFinished
    dodging_ = false; fadeVelocity_ = false;
    if (!dodgeAir_ && h_ != kHeight) { h_ = kHeight; pos_.y += (kHeight - kDodgeHeight) * 0.5f; }
    if (sprite_) sprite_->setRotation(0);
    animState_ = -1;
}

void Player::onSwingHit() {
    hitStopScale_ = stage_ == 3 ? 0.4f : 0.7f; hitStopT_ = 0.1f;
    if (stage_ == 0) { isJumping_ = false; upKeyDown_ = false; upKeyHeld_ = false; vy_ = 0; gravMod_ = 0.4f; gravModT_ = 0.2f; }
}

Vec2 Player::swingKnock() const {
    switch (stage_) {
        case 1: return Vec2(0.0f, 2.0f);
        case 2: return Vec2(1.0f, 3.0f);
        case 3: return Vec2(3.0f, 5.0f);
        default: return Vec2(2.0f, 2.0f);                    // golpe aereo: el binario no fija vector [?]; se conserva el anterior
    }
}

void Player::propel(float vx, float vy) {
    vx_ = vx; vy_ = vy; fadeVelocity_ = true;
    if (vy > 0) pos_.y += 8.0f;                                    // Actor::propellActor::: position += (0, 8) tras fijar yVelocity [V]
    onGround_ = false; isJumping_ = false; canJump_ = false; upKeyDown_ = false; upKeyHeld_ = false;
    animState_ = -1;
}

void Player::loseHealth(int n) {
    health_ = std::max(0, health_ - n);
    if (health_ <= 0 && !dead_) { dead_ = true; deadT_ = 0; animState_ = -1; }
}

bool Player::consumeSwing(Box* out, int* damage) {
    if (!swingNow_) return false;
    swingNow_ = false;
    if (out) {
        // getControlRect(1): 100 de ancho delante del jugador, altura de su caja
        const float x0 = facingLeft_ ? pos_.x - 100.0f : pos_.x;
        *out = {x0, pos_.y - kHeight / 2, x0 + 100.0f, pos_.y + kHeight / 2};
    }
    // PlayLayer::swingAttack (Player::performSwingAttack): danio 1 en golpes 1/2 y en el aire, 2 en el golpe 3 (combo)
    if (damage) *damage = stage_ == 3 ? 2 : 1;
    return true;
}

Box Player::meleeRect() const {
    const float x0 = facingLeft_ ? pos_.x - 100.0f : pos_.x;
    return {x0, pos_.y - kHeight / 2, x0 + 100.0f, pos_.y + kHeight / 2};
}

int Player::castFrames(const char* fmt) {
    int n = 0; char name[96];
    for (int i = 1; i <= 24; ++i) {
        snprintf(name, sizeof name, (pfx() + fmt).c_str(), i);
        if (!SpriteFrameCache::getInstance()->getSpriteFrameByName(name)) break;
        n = i;
    }
    return std::max(1, n);
}

// Player::pushButton:5 sin enemigo cerca: anima 'Cast_MainAttack' y, tras un breve retardo, lanza el proyectil de la postura
// (Frostbolt / Fireball) con un enfriamiento de 0.4 s (Player::init bulletCooldown). El retardo de lanzamiento no se pudo extraer: 0.12 s.
void Player::startShot() {
    bulletCd_ = 0.4f;
    shotGround_ = onGround_ && vy_ > -1.0f;
    shotT_ = 0; shotPending_ = true; shotNow_ = false;
    castAlt_ ^= 1;
    const int si = stance_ == Stance::Frost ? 0 : 1;
    const int k = shotGround_ ? castAlt_ : 2;
    if (castCount_[si][k] == 0) castCount_[si][k] = castFrames(shotGround_ ? (castAlt_ ? "Cast_MainAttack_2_Anim_%03d.png" : "Cast_MainAttack_1_Anim_%03d.png") : "Cast_MainAttack_Air_Anim_%03d.png");
    castDur_ = castCount_[si][k] * 0.04f;
    animState_ = -1;
}

bool Player::consumeShot(Shot* out) {
    if (!shotNow_) return false;
    shotNow_ = false;
    if (out) {
        out->dir = facingLeft_ ? -1 : 1;
        out->pos = pos_ + Vec2(out->dir * (kWidth * 0.5f + 20.0f), -5.0f);       // Player::fireProjectile:data: (spriteWidth/2 + 20, -5)
        out->type = projType();
    }
    return true;
}

bool Player::takeDamage(const Vec2& from, const Vec2& kick, int damage, int type) {
    if (dead_ || immuneT_ > 0 || godMode) return false;
    if (stance_ == Stance::Fire && (type | 2) == 2) return false;        // aura de Fuego: sin danio
    if (stance_ == Stance::Frost && (type | 2) == 3) return false;       // aura de Hielo: sin danio
    if (dodging_) endDodge();
    blockMode_ = 0;
    health_ = std::max(0, health_ - std::max(1, damage));
    immuneT_ = 1.5f;                                                // tiempo de inmunidad tras el golpe: suposicion
    hurtT_ = 0.35f;
    attackT_ = 0; swingPending_ = false; swingNow_ = false; stage_ = 0; comboT_ = 0; shotPending_ = false; shotNow_ = false; shotT_ = castDur_;
    const float dir = pos_.x >= from.x ? 1.0f : -1.0f;
    vx_ = dir * std::max(2.0f, std::fabs(kick.x)); fadeVelocity_ = true;
    vy_ = std::max(2.0f, kick.y); isJumping_ = false; upKeyDown_ = false; upKeyHeld_ = false; onGround_ = false; canJump_ = false;
    animState_ = -1;
    if (health_ <= 0) { dead_ = true; deadT_ = 0; }
    return true;
}

SpriteFrame* Player::frame(const char* fmt, int idx) {
    char name[96];
    snprintf(name, sizeof name, (pfx() + fmt).c_str(), idx);
    return SpriteFrameCache::getInstance()->getSpriteFrameByName(name);
}

void Player::step(float dtSeconds, const PlayerInput& in, const CollisionWorld& world) {
    // PlayLayer::update: dt' = min(5, dt*60). Se subdivide en pasos de <= 1 fotograma para no atravesar geometria.
    float dt = std::min(5.0f, std::max(0.0f, dtSeconds * 60.0f));
    PlayerInput local = in;
    const float ds = std::min(0.1f, std::max(0.0f, dtSeconds));
    if (gravModT_ > 0) { gravModT_ -= ds; if (gravModT_ <= 0) gravMod_ = 1.0f; }
    if (hitStopT_ > 0) { hitStopT_ -= ds; dt *= hitStopScale_; dtSeconds *= hitStopScale_; }          // Player::applyTimeWarp:forDuration:
    // ---- temporizadores de combate (segundos)
    if (immuneT_ > 0) immuneT_ -= ds;
    if (hurtT_ > 0) hurtT_ -= ds;
    if (comboT_ > 0) comboT_ -= ds;
    if (stanceCd_ > 0) stanceCd_ -= ds;
    if (bulletCd_ > 0) bulletCd_ -= ds;
    if (shotPending_ || shotT_ < castDur_) {
        shotT_ += ds;
        if (shotPending_ && shotT_ >= 0.12f) { shotPending_ = false; shotNow_ = true; }
    }
    if (dead_) { deadT_ += ds; local.left = local.right = local.jumpHeld = local.jumpPressed = false; }
    else if (hurtT_ > 0) { local.left = local.right = local.jumpHeld = local.jumpPressed = false; }
    if (dodging_) {                                                  // el jugador queda bloqueado (freezeActor) durante la esquiva
        dodgeT_ -= ds;
        local.left = local.right = local.jumpHeld = local.jumpPressed = false;
        if (dodgeT_ <= 0 || dead_) endDodge();
    } else if (!dead_ && hurtT_ <= 0 && attackT_ <= 0 && in.dashDir != 0 && (onGround_ || in.airDashAllowed)) {
        startDodge(in.dashDir, !onGround_);
        local.left = local.right = local.jumpHeld = local.jumpPressed = false;
    }
    if (!dead_ && hurtT_ <= 0 && in.stancePressed && stanceCd_ <= 0 && attackT_ <= 0) toggleStance();
    if (!dead_ && hurtT_ <= 0 && !dodging_ && in.attackPressed && attackT_ <= 0) {
        if (in.enemyNear) startAttack();
        else if (bulletCd_ <= 0) startShot();
    }
    if (!dead_ && !dodging_ && in.attackPressed && attackT_ > 0 && stage_ >= 1) attackQueued_ = true;   // pushButton:5 con meleeOnCooldown: attackKeyPressed = YES
    if (attackT_ > 0) {
        attackT_ -= ds; atkAnimT_ += ds;
        if (swingPending_ && (attackDur_ - attackT_) >= swingDelay_) { swingPending_ = false; swingNow_ = true; }
        if (attackGround_) local.left = local.right = false;      // en el suelo el ataque inmoviliza (Player::performMeleeAttack: locked = YES)
        if (attackT_ <= 0) {
            // Player::handleMeleeCombo (al acabar la animacion): si se pulso ataque DURANTE el golpe 1 o 2 (el 2 solo con kItemMelee3), encadena el siguiente;
            // si no, el combo se reinicia (no hay ventana posterior)
            comboT_ = 0;
            if (attackQueued_ && !dead_ && hurtT_ <= 0 && stage_ >= 1 && stage_ < (melee3Unlocked ? 3 : 2)) { comboT_ = 1.0f; startAttack(); }
            attackQueued_ = false;
        }
    } else attackQueued_ = false;
    while (dt > 1e-4f) {
        const float s = std::min(1.0f, dt);
        stepOnce(s, local, world);
        local.jumpPressed = false;                      // el flanco solo cuenta en el primer subpaso
        dt -= s;
    }
    ++frames_;
    if (!sprite_) return;                 // copia sin sprite (simulacion sin pantalla del explorador)
    updateAnimation(dtSeconds);
    sprite_->setPosition(pos_);
    sprite_->setFlippedX(facingLeft_);
}

void Player::stepOnce(float dt, const PlayerInput& in, const CollisionWorld& world) {
    // ---- teclas de salto (pushButton:4 / releaseButton)
    if (in.jumpPressed) upKeyDown_ = true;
    if (!in.jumpHeld) {
        upKeyDown_ = false;
        upKeyHeld_ = false;
        if (onGround_) canJump_ = true;
    }

    // ---- movimiento horizontal (Player::update:)
    if (!in.left && !in.right) {
        if (!fadeVelocity_ && friction_ == 1.0f) vx_ = 0;                // soltar con friccion normal: parada inmediata
    } else {
        if (in.left) { if (vx_ > -kSpeed) vx_ += -kAccel * dt * friction_; }
        else if (in.right) { if (vx_ < kSpeed) vx_ += kAccel * dt * friction_; }
        facingLeft_ = in.left;                                           // setFlipX(leftKeyDown)
    }
    if (blockMode_ == 2) facingLeft_ = blockSide_ < 0;                   // tirando de un bloque: mira hacia el (pushButton:5 -> setFlipX)
    if (fadeVelocity_ || friction_ != 1.0f || std::fabs(vx_) > kSpeed) {
        vx_ += vx_ * -0.05f * dt * friction_;                            // decaimiento (hielo, empujes)
        if (std::fabs(vx_) < 1.5f) fadeVelocity_ = false;
    }

    // ---- vertical (Player::mainJump:)
    float dy = 0;
    bool moved = true;
    if (dodging_ && dodgeAir_) { vy_ = 0; moved = false; }               // impulso aereo: sin gravedad mientras dura
    else if (upKeyDown_ && canJump_) {
        isJumping_ = true; canJump_ = false; onGround_ = false;
        vy_ = kJumpVel; jumpHeight_ = 0; upKeyHeld_ = true;
        takeoffY_ = pos_.y; apexY_ = pos_.y;
        dy = vy_ * dt * 0.5f;                                            // primer paso del salto: medio avance
    } else if (!isJumping_) {
        canJump_ = false;
        vy_ -= kGravity * gravMod_ * 0.5f * dt;                                     // caida: gravity * 0.5 * dt
        vy_ = std::max(vy_, kTerminalVel);
        dy = vy_ * dt;
    } else {
        if (vy_ <= 0) {                                                  // fin del ascenso
            isJumping_ = false; upKeyDown_ = false; upKeyHeld_ = false;
            moved = false;
        } else {
            if (upKeyHeld_ && jumpHeight_ < kJumpHoldMax) jumpHeight_ += dt;          // mantener: vy constante
            else vy_ -= kGravity * gravMod_ * dt;                                                // soltar / limite: gravedad completa
            dy = vy_ * dt;
        }
    }

    // ---- colision (X y luego Y)
    const MoveResult rx = world.moveX(pos_, kWidth, h_, vx_ * dt, isJumping_ ? 0.0f : 10.0f);      // escalon de hasta 10 si no salta [V: collisionReact:]
    if (rx.hitLeft || rx.hitRight) vx_ = 0;
    if (moved) {
        const bool snap = onGround_ && !isJumping_;
        const MoveResult ry = world.moveY(pos_, kWidth, h_, dy, snap);
        if (ry.hitCeiling) vy_ = std::min(vy_, 0.0f);
        if (ry.landed && vy_ <= 0.0f) {                                  // Player::hitGround
            vy_ = 0; onGround_ = true; isJumping_ = false; canJump_ = true; upKeyHeld_ = upKeyHeld_ && false;
            friction_ = ry.groundFriction;
        } else if (!ry.landed && onGround_ && !isJumping_) {
            float f = 1.0f;
            if (world.groundedProbe(pos_, kWidth, h_, 2.5f, &f)) { friction_ = f; }
            else onGround_ = false;                                       // salio de un borde: empieza a caer
        }
    }
    apexY_ = std::max(apexY_, pos_.y);
}

void Player::updateAnimation(float dtSeconds) {
    int st = kIdle;
    if (!onGround_) st = vy_ > 2.0f ? kJumpUp : (vy_ > -3.0f ? kJumpMid : kJumpFall);
    else if (std::fabs(vx_) > 0.2f) st = kRun;
    if (dead_) st = kDeath; else if (hurtT_ > 0) st = kHurt; else if (attackT_ > 0) st = kAttack; else if (shotT_ < castDur_) st = kCast;
    if (!dead_ && hurtT_ <= 0) {
        if (dodging_) st = kRoll;
        else if (onGround_ && attackT_ <= 0 && blockMode_ == 1) st = kPush;
        else if (onGround_ && attackT_ <= 0 && blockMode_ == 2) st = kPull;
    }
    if (st != animState_) { animState_ = st; animT_ = 0; }
    if (st == kRoll) sprite_->setRotation(dodgeSpin_ * std::min(1.0f, animT_ / kDodgeTime));        // CCRotateBy(0,4 s, +-400): el giro tipo bola
    else if (sprite_->getRotation() != 0) sprite_->setRotation(0);
    if (((dodging_ && bootsRank_ > 0) || ghostOn_) && sprite_->getParent()) {                                      // PlayerEffectsManager::ghostTrailRoll: GhostTrailEffect cada 0,03 s, aditiva, se desvanece en 0,3 s [V]
        trailT_ -= dtSeconds;
        if (trailT_ <= 0) {
            trailT_ = 0.03f;
            if (auto g = Sprite::createWithSpriteFrame(sprite_->getSpriteFrame())) {
                g->setPosition(sprite_->getPosition()); g->setFlippedX(sprite_->isFlippedX()); g->setRotation(sprite_->getRotation()); g->setScale(sprite_->getScale());
                g->setBlendFunc(BlendFunc::ADDITIVE); g->setOpacity(160); g->setColor(Color3B(150, 200, 255));
                sprite_->getParent()->addChild(g, sprite_->getLocalZOrder() - 1);
                g->runAction(Sequence::create(FadeOut::create(0.3f), RemoveSelf::create(), nullptr));
            }
        }
    }
    animT_ += dtSeconds;
    SpriteFrame* f = nullptr;
    const int idx = static_cast<int>(animT_ / 0.083f);              // PlayerAnimationManager: retardo 0.083 s
    switch (st) {
        case kIdle: f = frame("Idle1_Anim_%03d.png", idx % 6 + 1); break;
        case kRun: f = frame("Run_Anim_%03d.png", idx % 8 + 1); break;
        case kHurt: f = onGround_ ? frame("GetHit_Anim_%03d.png", std::min(6, idx + 1)) : frame("GetHit_Air_Anim_%03d.png", std::min(4, idx + 1)); break;
        case kDeath: f = frame("Death_Anim_%03d.png", std::min(5, idx + 1)); break;
        case kAttack: {
            // fotogramas de ataque: tramo de Frost_Attack_1_Anim por golpe del combo (1-7, 8-14, 15-20) o AttackAir (6); 0.04 s por fotograma
            const int k = static_cast<int>(atkAnimT_ / 0.04f);
            if (!attackGround_) f = frame("AttackAir_1_Anim_%03d.png", std::min(6, k + 1));
            else if (stage_ == 1) f = frame("Attack_1_Anim_%03d.png", std::min(7, k + 1));
            else if (stage_ == 2) f = frame("Attack_1_Anim_%03d.png", std::min(14, 8 + k));
            else f = frame("Attack_1_Anim_%03d.png", std::min(20, 15 + k));
            break;
        }
        case kCast: {
            const int k = static_cast<int>(shotT_ / 0.04f);
            const int n = castCount_[stance_ == Stance::Frost ? 0 : 1][shotGround_ ? castAlt_ : 2];
            f = shotGround_ ? frame(castAlt_ ? "Cast_MainAttack_2_Anim_%03d.png" : "Cast_MainAttack_1_Anim_%03d.png", std::min(n, k + 1))
                            : frame("Cast_MainAttack_Air_Anim_%03d.png", std::min(n, k + 1));
            break;
        }
        case kRoll: f = idx < 2 ? frame("toRoll_%03d.png", idx + 1) : frame("Roll_%03d.png", 1); break;     // animaciones toRoll (2) + roll (1)
        case kPush: f = frame("Push_Anim_%03d.png", idx % 6 + 1); break;
        case kPull: f = frame("Pull_Anim_%03d.png", idx % 6 + 1); break;
        case kJumpUp: f = frame("Jump_up_%03d.png", 1); break;
        case kJumpMid: f = frame("Jump_middle_%03d.png", 1); break;
        default: f = frame("Jump_fall_%03d.png", 1); break;
    }
    if (f) sprite_->setSpriteFrame(f);
}

}  // namespace fl

