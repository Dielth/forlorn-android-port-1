// Bloques empujables ('movable', MovableBlock; 3 en Level002 y 1 en Level005). Reconstruido de MovableBlock::update:/collisionReact::/
// checkForCollisionWithMovable: y de Player::update:/pushButton:5/lookForPullable/releaseButton:5 (ver docs/DEV_NOTES.md, Milestone 24):
//  - [V] gravedad propia: yVel -= 0.5*gravity*dt si yVel > -7; pos.y += yVel*dt; al tocar el suelo con yVel < -4 suena/sale la particula de aterrizaje
//  - [V] es solido por los cuatro lados (collisionReact:: devuelve 1 izquierda, 2 derecha, 3 abajo, 4 encima y recoloca al actor)
//  - [V] el jugador lo mueve a la MITAD de su velocidad horizontal (pos.x += xVel*0.5*dt) si no choca con otro bloque movil (checkForCollisionWithMovable:)
//  - [V] tirar: pulsar ataque junto a un bloque (lookForPullable, caja getControlRect:3) en el suelo => animacion 'pull', mirando al bloque; mientras
//    se mantiene el ataque y se camina en sentido contrario, jugador y bloque avanzan a la mitad de velocidad; soltar el ataque lo suelta
//  - [I] empujar andando contra el (el binario lee isPushing pero no vi donde se activa; los tutoriales 'pushtut' y 'pulltut' de Level002 lo describen)
//  - [?] alcance exacto de getControlRect:3, particulas pusheffect_snow / movable_landing_snow, sonido OOT_Block_Push
#pragma once

#include "Collision.h"
#include "LevelData.h"
#include "Player.h"
#include "cocos2d.h"

#include <functional>
#include <vector>

namespace fl {

class MovableBlocks {
public:
    struct Hooks {
        std::function<cocos2d::Sprite*(const BlockDef*)> spriteOf;
        std::function<cocos2d::Size(const BlockDef&)> frameSize;
        std::function<void(const std::string&)> sfx;            // efectos de sonido por nombre
        std::function<void(const std::string&)> log;
    };
    void build(const LevelDef& level, CollisionWorld* world, const Hooks& hooks);
    // Un fotograma: 'dt' en unidades de fotograma de 60 FPS (1 = 1/60 s). Modifica 'in' (el tirar consume el ataque y las flechas).
    void update(float dt, Player& player, PlayerInput& in);
    void reset();                                               // MovableBlock::resetObject: vuelven a su posicion inicial
    int count() const { return static_cast<int>(blocks_.size()); }

private:
    struct MB {
        const BlockDef* def = nullptr;
        cocos2d::Sprite* sprite = nullptr;
        int solidIdx = -1;
        float w = 0, h = 0, vy = 0;
        cocos2d::Vec2 start, pos;
    };
    Box boxOf(const MB& m) const { return {m.pos.x - m.w / 2, m.pos.y - m.h / 2, m.pos.x + m.w / 2, m.pos.y + m.h / 2}; }
    void place(MB& m);
    float moveX(MB& m, float dx);                               // mueve el bloque en X contra el mundo (y otros bloques): devuelve lo movido
    void gravity(MB& m, float dt);

    std::vector<MB> blocks_;
    CollisionWorld* world_ = nullptr;
    Hooks hooks_;
    int pulled_ = -1, pullSide_ = 0;
    float pushSfxCd_ = 0;
    int logFrames_ = 0;
    void sideDepenetrate(MB& m);
};

}  // namespace fl
