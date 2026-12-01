// Cerraduras de combinacion ('BlockCombinationLock' + 'CombinationLockImage'; 2 en Level002: puertas de piedra 'lockDoor' y 'lockDoor2').
// Reconstruido de BlockCombinationLock::initCombinationLock:/takeDamage:::/runFinalLockAnimation y CombinationLockImage::* (ver docs/DEV_NOTES.md, Milestone 35):
//  - [V] el bloque en si NO se dibuja (su textura 'door_sword_fire.png' del plist es solo un marcador); se dibujan tantas "fichas" como palabras tiene
//    `combination` separadas por espacio, apiladas en vertical: y_i = alto/2 - i*paso - 20 con paso = (alto - 40*n)/max(n-1,1) + 40 (alto = size.y)
//  - [V] tipos: RB = 0 (circulo fuego), BB = 1 (circulo hielo), RS = 2 (espada fuego), BS = 3 (espada hielo); circulo -> 'door_circle', espada -> 'door_sword'
//    girada -45 grados; color fuego si tipo es 0 o 2, hielo si es 1 o 3; sobre la ficha hay una luz ('<ficha>_<elemento>.png') y un destello ('..._flash.png')
//  - [V] solo cuenta la ficha ACTIVA (activeLock). Tipo de golpe: 0/1 = bola de fuego / hielo, 2/3 = espada de fuego / hielo. testKey: acierta si
//    tipo == golpe, o (0 con golpe 2) o (1 con golpe 3): el circulo acepta tambien la espada de su elemento; la espada solo la espada
//  - [V] acierto -> la ficha se apaga (luz 0, destello 255 que se desvanece) y se pasa a la siguiente; con la ultima: grupo passGroupID (abre la puerta)
//    y, 0,6 s despues, destello final en todas las fichas. Fallo -> parpadeo del destello; llama a failGroupID una vez y, con resetOnFail, reinicia
//  - [V] particulas 'fireLockEffect' / 'frostLockEffect' sobre cada ficha mientras esta sin abrir
//  - [?] duraciones exactas de los parpadeos (0,3 s supuesto, el resto de valores de la secuencia vienen de registros VFP), caja de golpe = size del bloque
#pragma once

#include "Collision.h"
#include "LevelData.h"
#include "cocos2d.h"

#include <functional>
#include <vector>

namespace fl {

class CombinationLocks {
public:
    struct Hooks {
        std::function<cocos2d::Sprite*(const BlockDef*)> spriteOf;   // sprite del bloque (se oculta; de su padre y z se toman las fichas)
        std::function<void(const std::string&)> callGroup;           // PlayLayer::activateGroupID:
        std::function<void(const std::string&)> sfx;
        std::function<void(const std::string&)> log;
    };
    void build(const LevelDef& level, const Hooks& hooks);
    // Un golpe (espada o proyectil) con tipo 0..3 sobre 'rect'. Devuelve true si alcanzo alguna cerradura sin abrir.
    bool hit(const Box& rect, int type);
    // Player::lookForEnemy -> willHitEnemy: la cerradura sin abrir esta en el registro de colisiones (registerForCollision:) y cuenta como objeto golpeable
    bool willHit(const Box& rect) const;
    void setOffset(const BlockDef* def, const cocos2d::Vec2& off);       // cerradura enganchada a una puerta ('lockedTo'): sube con ella
    void reset();                                                      // BlockCombinationLock::resetObject
    int count() const { return static_cast<int>(locks_.size()); }

private:
    struct Img {
        int type = 0;
        bool unlocked = false;
        cocos2d::Sprite* base = nullptr;
        cocos2d::Sprite* light = nullptr;
        cocos2d::Sprite* flash = nullptr;
        cocos2d::ParticleSystemQuad* shine = nullptr;
    };
    struct Lock {
        const BlockDef* def = nullptr;
        Box box{0, 0, 0, 0}, home{0, 0, 0, 0};
        cocos2d::Node* node = nullptr;
        std::vector<Img> imgs;
        size_t active = 0;
        bool opened = false, failCalled = false;
    };
    static int keyType(const std::string& w);
    bool testKey(Lock& lk, Img& im, int key);
    void resetImg(Img& im, bool light);
    void finalAnim(Lock& lk);

    std::vector<Lock> locks_;
    Hooks hooks_;
};

}  // namespace fl
