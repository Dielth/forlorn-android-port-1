// Jugador: fisica reconstruida del binario original (ver docs/DEV_NOTES.md, sección «binary analysis with Ghidra»). Unidades: puntos y "fotogramas de 60 FPS".
//   dt = min(5, dt_segundos * 60)                      (PlayLayer::update:)
//   caja 28 x 80 centrada en la posicion               (Player::init: spriteWidth/Height; BaseGameEntity::rect)
//   X: +-0.3 por fotograma hasta |vx| = 3.0; al soltar con friccion 1.0 se detiene al instante      (Player::update:)
//   Salto: vy = 6.0; mientras se mantiene y jumpHeight < 12 (fotogramas) vy no cambia; despues vy -= 0.6*dt   (Player::mainJump:)
//   Caida: vy -= 0.5*gravity*dt (gravity = 0.6 * modificador 1.0), minimo -7.0                           (GameManager::init)
#pragma once

#include "Collision.h"
#include "cocos2d.h"

#include <algorithm>
#include <string>

namespace fl {

struct PlayerInput {
    bool left = false, right = false;
    bool jumpHeld = false;       // boton de salto mantenido
    bool jumpPressed = false;    // flanco: acaba de pulsarse en este fotograma
    bool attackPressed = false;  // flanco: pulsar ataque (cuerpo a cuerpo si hay un enemigo al alcance, si no dispara; Player::pushButton:5)
    bool stancePressed = false;  // flanco: cambiar de postura Hielo <-> Fuego (Player::pushButton:7 -> switchStance)
    bool enemyNear = false;      // Player::lookForEnemy: hay un enemigo/objeto golpeable dentro del alcance cuerpo a cuerpo
    bool attackHeld = false;     // boton de ataque mantenido (arrastrar bloques: releaseButton:5 suelta)
    int dashDir = 0;             // flanco: doble toque en la cruceta, -1 izquierda / +1 derecha (pushButton:11/12 -> Player::dodge:)
    bool airDashAllowed = false; // kItemWings (en el aire solo se puede esquivar con ese objeto)
};

// Tipos de danio del original: 0 proyectil de Fuego, 1 proyectil de Hielo, 2 melee de Fuego, 3 melee de Hielo, 4 magia, 5 fisico.
enum class Stance { Frost = 0, Fire = 1 };

class Player {
public:
    static constexpr float kWidth = 28.0f, kHeight = 80.0f;      // Player::init [V]
    static constexpr float kSpeed = 3.0f;                         // Player::init setSpeed [V]
    static constexpr float kAccel = 0.3f;                         // Player::update DAT_00016510/14 [V]
    static constexpr float kGravity = 0.6f;                       // GameManager::init global_gravity [V]
    static constexpr float kJumpVel = 6.0f;                       // Player::mainJump [V]
    static constexpr float kJumpHoldMax = 12.0f;                  // Player::mainJump [V]
    static constexpr float kTerminalVel = -7.0f;                  // Player::mainJump / Actor::applyGravity: [V]

    void init(cocos2d::Node* parent, int z, const cocos2d::Vec2& spawn);
    void step(float dtSeconds, const PlayerInput& in, const CollisionWorld& world);
    void respawn(const cocos2d::Vec2& p);
    // ---- combate (hito 6). Salud en cuartos de corazon (cada corazon = 4; partida nueva = 12 = 3 corazones, GameManager::loadSaveNumber).
    static constexpr int kMaxHealth = 12;
    static bool godMode;                           // debug.fl.god 1: el jugador no recibe danio (pruebas con bot)
    static bool melee3Unlocked;                    // kItemMelee3: sin el, el combo es de 2 golpes
    void heal(int n) { if (!dead_) health_ = std::min(kMaxHealth, health_ + n); }       // ItemManager::instantUse: kItemHealth
    int health() const { return health_; }
    void setHealth(int h) { health_ = std::max(1, std::min(kMaxHealth, h)); }          // depuracion (debug.fl.hp)
    bool dead() const { return dead_; }
    float deadTime() const { return deadT_; }
    void restoreHealth() { health_ = kMaxHealth; dead_ = false; deadT_ = 0; immuneT_ = 1.0f; hurtT_ = 0; }
    // Player::takeDamage: resta max(1, danio); empuje 'kick' alejandose de 'from'. Devuelve true si el golpe cuenta.
    // type: 0/2 Fuego, 1/3 Hielo, 4 magia, 5 fisico (Player::takeDamage:: -> la postura Fuego ignora 0/2 y la de Hielo 1/3)
    bool takeDamage(const cocos2d::Vec2& from, const cocos2d::Vec2& kick, int damage, int type = 5);
    // Golpe cuerpo a cuerpo: true una vez por ataque en el instante del golpe; 'out' = caja de impacto (getControlRect: 1)
    bool consumeSwing(Box* out, int* damage);
    // Disparo (proyectil): true una vez por disparo, cuando acaba el retardo de lanzamiento. pos = origen del proyectil, dir = -1/+1.
    struct Shot { cocos2d::Vec2 pos; int dir = 1; int type = 1; };
    bool consumeShot(Shot* out);
    Stance stance() const { return stance_; }
    void setStance(Stance s) { stance_ = s; animState_ = -1; }
    void toggleStance() { setStance(stance_ == Stance::Frost ? Stance::Fire : Stance::Frost); stanceCd_ = 0.5f; }
    int meleeType() const { return stance_ == Stance::Frost ? 3 : 2; }
    int projType() const { return stance_ == Stance::Frost ? 1 : 0; }
    Box meleeRect() const;                       // getControlRect: 1 (100 de ancho delante del jugador)
    Box box() const { return {pos_.x - kWidth / 2, pos_.y - h_ / 2, pos_.x + kWidth / 2, pos_.y + h_ / 2}; }
    void loseHealth(int n);
    void setVisible(bool v) { if (sprite_) sprite_->setVisible(v); }
    void nudge(const cocos2d::Vec2& d) { pos_ += d; if (sprite_) sprite_->setPosition(pos_); }   // lo lleva una plataforma
    void detachSprite() { sprite_ = nullptr; }     // para copias de simulacion
    void propel(float vx, float vy);               // Actor::propellActor: (bloques 'bouncy')                        // danio sin empuje (caida al vacio)
    bool immune() const { return immuneT_ > 0; }
    // Esquivar (Player::dodge:, doble toque en la cruceta): en suelo rueda (+-10, 0.4 s, giro de 400 grados, caja de 40 de alto); en el aire solo con kItemWings
    bool dodging() const { return dodging_; }
    cocos2d::Sprite* sprite() const { return sprite_; }
    void setGhost(bool on) { ghostOn_ = on; }                 // activateGhostTrail (poción de tiempo): estela fantasma mientras dura
    void setQuickBoots(int rank) { bootsRank_ = rank; }       // kItemQuickBoots: esquiva x(1 + 0,5*rango) y estela fantasma (GhostTrailEffect)
    // Golpe de espada que acierta (Player::performSwingAttack tras PlayLayer::swingAttack devolver YES): el tiempo del jugador se frena 0,1 s
    // (x0,7; x0,4 en el golpe 3) y un golpe AEREO lo deja flotando (yVel = 0, gravedad x0,4 durante 0,2 s). Valores del desensamblado [V; orden de argumentos de
    // applyGravityModifer:forDuration: inferido].
    void onSwingHit();
    cocos2d::Vec2 swingKnock() const;               // retroceso (x, y) que PlayLayer::swingAttack da al enemigo segun el golpe: (0,2) (1,3) (3,5)
    bool jumping() const { return isJumping_; }
    // Empujar/tirar de bloques 'movable' (modo 1 = empujar, 2 = tirar: fijan la animacion Push/Pull; side = lado donde esta el bloque -1/+1)
    void setBlockMode(int mode, int side = 0) { blockMode_ = mode; blockSide_ = side; }
    int blockMode() const { return blockMode_; }
    float height() const { return h_; }
    int comboStage() const { return stage_; }        // coloca al jugador y anula velocidades (reaparecer / teletransporte)

    const cocos2d::Vec2& position() const { return pos_; }
    float vx() const { return vx_; }
    float vy() const { return vy_; }
    bool onGround() const { return onGround_; }
    bool facingLeft() const { return facingLeft_; }
    float lastApexY() const { return apexY_; }
    float groundY() const { return takeoffY_; }

private:
    void stepOnce(float dt, const PlayerInput& in, const CollisionWorld& world);
    void updateAnimation(float dt);
    cocos2d::SpriteFrame* frame(const char* fmt, int idx);

    cocos2d::Sprite* sprite_ = nullptr;
    cocos2d::Vec2 pos_;
    float vx_ = 0, vy_ = 0, friction_ = 1.0f;
    bool onGround_ = false, isJumping_ = false, canJump_ = false, upKeyDown_ = false, upKeyHeld_ = false;
    bool facingLeft_ = false, fadeVelocity_ = false;
    float jumpHeight_ = 0;
    float animT_ = 0;
    int animState_ = -1;
    float apexY_ = 0, takeoffY_ = 0;
    unsigned frames_ = 0;
    // esquiva (Player::dodge:)
    bool dodging_ = false, dodgeAir_ = false;
    float dodgeT_ = 0, h_ = kHeight;
    int blockMode_ = 0, blockSide_ = 0;
    float dodgeSpin_ = 0;
    float hitStopT_ = 0, hitStopScale_ = 1.0f, gravMod_ = 1.0f, gravModT_ = 0, trailT_ = 0;
    int bootsRank_ = 0;
    bool ghostOn_ = false;
    bool attackQueued_ = false;      // ataque pulsado durante un golpe de suelo: encadena el siguiente (handleMeleeCombo)
    void startDodge(int dir, bool air);
    void endDodge();
    // combate
    int health_ = kMaxHealth, stage_ = 0;
    bool dead_ = false, swingPending_ = false, swingNow_ = false, attackGround_ = true;
    float immuneT_ = 0, hurtT_ = 0, deadT_ = 0, attackT_ = 0, attackDur_ = 0, swingDelay_ = 0, comboT_ = 0, atkAnimT_ = 0;
    void startAttack();
    void startShot();
    int castFrames(const char* fmt);
    std::string pfx() const { return stance_ == Stance::Frost ? "Frost_" : "Fire_"; }
    Stance stance_ = Stance::Frost;
    float stanceCd_ = 0, bulletCd_ = 0, shotT_ = 0, castDur_ = 0;
    bool shotPending_ = false, shotNow_ = false, shotGround_ = true;
    int castAlt_ = 0;
    int castCount_[2][3] = {{0, 0, 0}, {0, 0, 0}};
};

}  // namespace fl

