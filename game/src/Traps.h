// Bloques 'trap' (Trap / TrapArea), 'damaging', 'trapLaser' (TrapLaser + LaserBeam) y 'trapFalling' (TrapFalling), reconstruidos de
// Trap::* / TrapArea::* / TrapLaser::* / LaserBeam::* / TrapFalling::* (ver docs/DEV_NOTES.md, Milestones 9 y 10, análisis del binario).
//   - trap con bType = nombre de proyectil (kProjFire_Dot, kProjFrost_Dot...): tras 'delay' segundos dispara y repite cada bInt segundos
//     (bInt 0 = un solo disparo). El proyectil sale con rumbo segun la rotacion del bloque (el arte mira a la izquierda: rotacion -90 = hacia
//     abajo), velocidad bSpeed por fotograma y vive bDur segundos.
//   - trap con bType = "Area" (TrapArea): cada ciclo ACTIVA a sus hijos (los bloques con lockedTo = su ID) y los desactiva a los bDur segundos
//     (bDur -1 = permanentes). Los hijos pueden ser otros traps (disparan mientras estan activos) o bloques 'damaging' (danan al contacto).
//   - 'damaging': danio por contacto siempre (takeDamage con empuje (4,4); el danio 1 es una suposicion). Si su lockedTo es el ID de un bloque
//     'moving' (pinchos sobre plataformas), viaja con ese bloque.
//   - 'trapLaser': haz de largo creciente (10 puntos por fotograma hasta maxLaserLength) que se corta contra los solidos; danio 1 de tipo
//     Fuego (laserType "Fire") o Hielo ("Frost"), asi que la postura del mismo elemento lo ignora. Direccion como los demas traps (rotacion).
//   - 'trapFalling' (carambano): al pisar la zona bajo el (boxHeight de alto, el doble de ancho) tiembla 0.3 s (+-5 puntos) y cae 300 puntos
//     en 0.7 s (EaseIn 2); danya al contacto mientras tiembla/cae; 0.2 s despues desaparece y se restablece al alejarse el jugador.
//   - spawnedByTrigger: no empieza hasta que lo llama su grupo (modo 0/2); modo 1 lo apaga; modo 3 lo pausa.
// NO incluido: BlockLaserExtender / BlockLaserReciever (espejos y receptores: no aparecen en los 6 niveles).
#pragma once

#include "LevelData.h"
#include "Projectiles.h"
#include "cocos2d.h"

#include <functional>
#include <string>
#include <vector>

namespace fl {

class TrapSystem {
public:
    struct Hooks {
        std::function<void(const ProjectileSystem::HostileSpec&)> fire;
        // danio por contacto con el jugador (la inmunidad y el tiempo de gracia los decide el jugador)
        std::function<void(const cocos2d::Vec2& from, const cocos2d::Vec2& kick, int damage, int type)> damagePlayer;
        std::function<void(const BlockDef*, bool)> setVisible;        // un hijo aparece/desaparece con su padre
        std::function<cocos2d::Size(const BlockDef&)> frameSize;
        std::function<void(const std::string&)> log;
        // posicion y visibilidad actuales del sprite de un bloque (el padre 'moving' de unos pinchos)
        std::function<bool(const BlockDef*, cocos2d::Vec2* pos, bool* visible)> spriteState;
        std::function<void(const BlockDef*, const cocos2d::Vec2& delta)> setOffset;     // sprite = posicion base + delta
        std::function<void(const BlockDef*, const std::string& frame)> setFrame;        // cambia el fotograma del sprite (laser _off -> _on)
        std::function<bool(const Box&)> solidAt;                                        // CollisionWorld::overlapsSolid
    };
    void setParent(cocos2d::Node* p) { parent_ = p; }           // capa donde se dibujan los haces
    void build(const LevelDef& level, const Hooks& hooks);
    void reset(const LevelDef& level);                          // al reaparecer: vuelve a construir los traps desde su estado inicial
    void clearNodes();
    // dtSec en segundos; view = vista actual (solo se simulan los traps cercanos: el original los activa por seccion)
    void update(float dtSec, const Box& view, const Box& playerBox);
    void groupCall(const std::string& group, int mode);
    int count() const { return static_cast<int>(traps_.size()); }
    int unsupported() const { return unsupported_; }
    int shotsFired() const { return shots_; }
    int activeCount() const;
    int litLasers() const;
    int laserHits() const { return laserHits_; }
    int icicleFalls() const { return falls_; }

private:
    enum Kind { kShooter, kArea, kDamaging, kLaser, kFalling };
    struct T {
        const BlockDef* d = nullptr;
        Kind kind = kShooter;
        cocos2d::Vec2 pos, heading;
        Box box{0, 0, 0, 0};
        float speed = 0, interval = 0, dur = 0, delay = 0;
        bool dormant = false, active = false, paused = false, isChild = false;
        float t = 0, nextFire = 0, childOffT = -1;
        bool started = false;
        std::vector<int> children;
        int parent = -1;
        // 'damaging' sobre un 'moving'
        const BlockDef* riderOf = nullptr;
        cocos2d::Vec2 riderDelta;
        // 'trapLaser'
        bool frost = false, lit = false, reported = false, wasNear = false;
        int dir = 3;                                  // 1 derecha, 2 arriba, 3 izquierda, 4 abajo (LaserBeam::laserDirection)
        float maxLen = 0, len = 0, effLen = 0, thick = 25.6f, beamW = 32.0f;
        cocos2d::Sprite* beam = nullptr;
        cocos2d::ParticleSystemQuad* hitFx = nullptr;
        cocos2d::ParticleSystemQuad* shineFx = nullptr;
        bool blocked = false;
        // 'trapFalling'
        int fstate = 0;                               // 0 reposo, 1 tiembla, 2 cae, 3 desaparecido
        float ft = 0, boxH = 0;
        cocos2d::Vec2 off;
        cocos2d::Size sz;
    };
    void setChildren(T& a, bool on);
    void fireShot(T& t);
    void laserOn(T& t);
    void laserOff(T& t);
    void updateLaser(T& t, float dtSec, float dtFrames, bool near, const Box& pb);
    void updateFalling(T& t, float dtSec, const Box& pb);
    void ensureBeam(T& t);
    std::vector<T> traps_;
    Hooks hooks_;
    cocos2d::Node* parent_ = nullptr;
    int unsupported_ = 0, shots_ = 0, contacts_ = 0, orphans_ = 0, laserHits_ = 0, falls_ = 0, riders_ = 0;
};

}  // namespace fl
