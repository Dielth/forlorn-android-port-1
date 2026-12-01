// Ruedas con pinchos que ruedan ('rolling', RollingBlock) y su generador ('BlockObjectSpawner'). Reconstruido de RollingBlock::initRollingBlock:/update:/
// activateObject: y BlockObjectSpawner::initObjectSpawner:/spawnObject (ver docs/DEV_NOTES.md, Milestone 40):
//  - [V] el generador (spawnGroupID, interval, maxObjects; 0 = sin limite) dispara cada `interval` s mientras su seccion esta activa: toma al azar una rueda
//    INACTIVA del grupo `globalGroupID == spawnGroupID`, la reinicia, la despierta, la coloca en SU posicion y la activa (tambien ocurre con rueda ya activa: no)
//  - [V] la rueda es un MovableBlock (tipo 4 = danino por contacto: takeDamage(damage, dmgType) con empuje (4,4)): gravedad propia (yVel -= 0,5*g*dt si yVel > -7),
//    avanza `bSpeed` puntos por fotograma en X (-2 = izquierda) contra el mundo, y gira RotateBy(duracion = pi*ancho*escala*inset/|bSpeed|/60, +-360)
//    para rodar sin deslizar; las ruedas 'trap_wheel' y 'trap_wheel_small' usan inset 0,8 (zona de dano reducida)
//  - [V] si cae por debajo del nivel (y < 0) se reinicia (vuelve a su sitio de origen, que se ve: las ruedas aparcadas forman la maquina de la captura 16);
//    al salir de las secciones activas tambien se desactiva
//  - [?] seccion activa = vista ampliada (400 x 300), el sonido OOT_Boulder_Loop, rozamiento y pushEffect no se portan
#pragma once

#include "Collision.h"
#include "LevelData.h"
#include "cocos2d.h"

#include <functional>
#include <string>
#include <vector>

namespace fl {

class RollingBlocks {
public:
    struct Hooks {
        std::function<cocos2d::Sprite*(const BlockDef*)> spriteOf;
        std::function<cocos2d::Size(const BlockDef&)> frameSize;
        std::function<void(const cocos2d::Vec2& from, const cocos2d::Vec2& kick, int damage, int type)> damagePlayer;
        std::function<void(const std::string&)> log;
    };
    void build(const LevelDef& level, CollisionWorld* world, const Hooks& hooks);
    // dtSec en segundos; view = vista actual; playerBox = caja del jugador
    void update(float dtSec, const Box& view, const Box& playerBox, bool playerDead);
    void reset();
    int wheelCount() const { return static_cast<int>(wheels_.size()); }
    int spawnerCount() const { return static_cast<int>(spawners_.size()); }
    int spawned() const { return spawned_; }

private:
    struct Wheel {
        const BlockDef* def = nullptr;
        cocos2d::Sprite* sprite = nullptr;
        cocos2d::Vec2 home, pos;
        float w = 0, h = 0, vy = 0, speed = 0, spinDegPerSec = 0, inset = 1.0f;
        bool active = false;
    };
    struct Spawner {
        const BlockDef* def = nullptr;
        cocos2d::Vec2 pos;
        float timer = 0;
        bool wasActive = false;
        std::vector<int> wheels;                 // indices en wheels_ del grupo
    };
    void spawn(Spawner& sp);
    void deactivate(Wheel& w);

    std::vector<Wheel> wheels_;
    std::vector<Spawner> spawners_;
    CollisionWorld* world_ = nullptr;
    Hooks hooks_;
    int spawned_ = 0;
    unsigned rng_ = 12345u;
};

}  // namespace fl
