// Colision del nivel: AABB para bloques 'solid' (y plataformas de un solo sentido) y suelo curvo (polilineas).
// Estructura tomada del analisis del binario: el nivel se divide en secciones de 200x200 (PlayLayer::sectionForPos:),
// la caja de una entidad esta CENTRADA en su posicion con spriteWidth x spriteHeight (BaseGameEntity::rect), y los
// bloques intercambian ancho/alto cuando estan rotados 90 grados (Block::rect).
#pragma once

#include "LevelData.h"
#include "cocos2d.h"

#include <functional>
#include <unordered_map>
#include <vector>

namespace fl {

struct Box { float l, b, r, t; };            // izquierda, abajo, derecha, arriba

struct Solid {
    Box box;
    Box home{0, 0, 0, 0};                     // caja original (los bloques enganchados a una plataforma movil se desplazan respecto a ella)
    bool oneWay = false;                      // solo se aterriza desde arriba
    float friction = 1.0f;                    // Block::blockFriction (por defecto 1.0)
    int blockIndex = -1;
    bool enabled = true;                      // false: bloque que aun no ha aparecido (spawnedByTrigger)
    bool playerOnly = false;                  // BlockDef::playerExclusive: no detiene proyectiles ni enemigos
    bool dynamic = false;                     // plataforma movil: no esta en la rejilla, su caja se actualiza cada fotograma
};

struct Curve {
    std::vector<cocos2d::Vec2> pts;           // ordenados por x
    Box bounds;
    float friction = 1.0f;
    bool passable = false;                    // 'passable': solo se pisa desde arriba (una via)
    bool enabled = true;
    int blockIndex = -1;
};

struct MoveResult {
    bool hitLeft = false, hitRight = false, hitCeiling = false, landed = false, stepped = false;
    float groundFriction = 1.0f;
};

class CollisionWorld {
public:
    // frameSize(b): tamano en puntos del rectangulo de textura del bloque ya multiplicado por escala (y compensacion sd)
    void build(const LevelDef& level, const std::function<cocos2d::Size(const BlockDef&)>& frameSize);
    size_t solidCount() const { return solids_.size(); }
    size_t curveCount() const { return curves_.size(); }

    // Mueve la caja 'pos' (centro) de tamano w x h: primero X y luego Y, resolviendo contra el mundo.
    // prevBottom: parte inferior de la caja en el fotograma anterior (para plataformas de un solo sentido y curvas).
    // stepUp: altura maxima (puntos) de un escalon que se sube sin saltar. Player::collisionReact:: trata como suelo un solido cuya cara superior
    // queda a <= 10 por encima de los pies si el jugador no esta saltando (los salientes de 2-3 px de las cadenas del nivel 2 no deben bloquear).
    MoveResult moveX(cocos2d::Vec2& pos, float w, float h, float dx, float stepUp = 0.0f) const;
    MoveResult moveY(cocos2d::Vec2& pos, float w, float h, float dy, bool snapToGround) const;
    // true si hay suelo a menos de 'eps' puntos por debajo de los pies
    bool groundedProbe(const cocos2d::Vec2& pos, float w, float h, float eps, float* friction) const;
    // indice (en LevelDef::blocks) del bloque que hay bajo los pies, o -1 (plataformas moviles anadidas a mano: -1). Para el material de los pasos.
    int groundBlock(const cocos2d::Vec2& pos, float w, float h, float eps) const;

    // Superficie mas alta (cara superior de un solido o suelo curvo) en la columna x con yTo <= y <= yFrom.
    // La usa la lluvia para colocar los salpicones (equivale al barrido hacia abajo con willCollide: del original).
    bool surfaceBelow(float x, float yFrom, float yTo, float* surfaceY) const;
    // true si la caja toca un solido no atravesable (los proyectiles se detienen al chocar: Projectile::collisionReact:)
    bool overlapsSolid(const Box& b) const;

    // Zonas de rebote ('bouncy', BlockBouncy): al tocarlas el original llama propellActor:(bounceX, bounceY).
    // Plataformas moviles / estaticas anadidas a mano
    int addDynamic(const Box& b, bool oneWay);
    void setDynamicEnabled(int idx, bool en) { if (idx >= 0 && idx < static_cast<int>(solids_.size())) solids_[idx].enabled = en; }
    void moveDynamic(int idx, const Box& b) { if (idx >= 0 && idx < static_cast<int>(solids_.size())) solids_[idx].box = b; }
    // Bloques que aparecen/desaparecen por grupo (spawnedByTrigger): activa o desactiva su colision
    void setBlockEnabled(int blockIndex, bool en);
    // Bloque enganchado a una plataforma movil ('lockedTo', BaseGameEntity::updateChildren): su caja = original + desplazamiento
    void shiftBlockSolids(int blockIndex, float dx, float dy);
    void enableAll();
    void resetEnabled(const LevelDef& level);                // estado inicial de los bloques que aparecen por grupo (BaseGameEntity::resetObject)
    void addStaticSolid(const Box& b, bool oneWay);     // lo usa el explorador (posiciones extremas de las plataformas moviles)
    bool bounceAt(const Box& playerBox, cocos2d::Vec2* vel, Box* zone = nullptr) const;
    size_t bounceCount() const { return bounce_.size(); }

    const std::vector<Solid>& solids() const { return solids_; }
    const std::vector<Curve>& curves() const { return curves_; }

private:
    static long long key(int cx, int cy) { return (static_cast<long long>(cx) << 32) ^ static_cast<unsigned int>(cy); }
    void insertSolid(int idx);
    void insertCurve(int idx);
    void candidates(const Box& area, std::vector<int>& solids, std::vector<int>& curves) const;
    static bool overlap(const Box& a, const Box& b) { return a.l < b.r && a.r > b.l && a.b < b.t && a.t > b.b; }
    // altura del suelo curvo en x, si x cae dentro del tramo de la curva
    static bool curveHeightAt(const Curve& c, float x, float* y);

    std::vector<Solid> solids_;
    std::vector<Curve> curves_;
    struct BounceZone { Box box; cocos2d::Vec2 vel; };
    std::vector<BounceZone> bounce_;
    std::vector<int> dynIdx_;
    std::unordered_map<long long, std::vector<int>> solidGrid_, curveGrid_;
    static constexpr float kCell = 200.0f;
};

}  // namespace fl
