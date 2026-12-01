// Proyectiles del jugador (Frostbolt / Fireball), reconstruidos de Player::fireProjectile:data:, Projectile::* y
// PlayLayer::handleProjectileCollision: (ver docs/DEV_NOTES.md, Milestone 8, análisis del binario).
//   - velocidad 10 por fotograma (x escala del jugador), duracion maxima 0.6 s (Player::init maxBulletDuration), 0.4 s entre disparos
//   - animacion start -> middle (en bucle) -> hit / absorb; tamano de colision del plist (15 x 22); cola de particulas (Frostbolt_tail / Fireball_tail2)
//   - al chocar con un solido: animacion 'hit' (deactivateObject:5); si el objetivo lo rechaza: 'absorb' (4) o rebote (3, inmune a distancia)
#pragma once

#include "Collision.h"
#include "cocos2d.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace fl {

class ProjectileSystem {
public:
    ProjectileSystem();
    ~ProjectileSystem();
    // Resultado de intentar danar al objetivo: 0 = no hay objetivo en la caja, 1 = recibio el danio, 2 = lo rechazo, 3 = lo rechazo y es inmune a distancia
    using HitFn = std::function<int(const Box& rect, int damage, int type, const cocos2d::Vec2& from)>;
    void init(cocos2d::Node* parent, const CollisionWorld* world);
    // ---- proyectiles hostiles (los de los trampas 'trap' y los de los lanzadores 'Caster'): hacen danio al jugador
    //   name = clave de projectileAnimation.plist (kProjFire_Dot, kProjFrost_Dot...); vel en puntos por fotograma; life en segundos
    struct HostileSpec { std::string name; cocos2d::Vec2 pos, vel, kick{4.0f, 4.0f}; float life = 2.0f, scale = 1.0f; int damage = 1; };
    // Devuelve true si el proyectil queda consumido (alcanzo al jugador, aunque su postura lo ignore)
    using PlayerHitFn = std::function<bool(const Box& rect, int damage, int type, const cocos2d::Vec2& from, const cocos2d::Vec2& kick)>;
    void setPlayerHit(PlayerHitFn f) { playerHit_ = std::move(f); }
    using SoundFn = std::function<void(const std::string& name, const cocos2d::Vec2& pos)>;
    void clear();                                                        // al reaparecer: desaparecen todos los proyectiles
    void setSound(SoundFn f) { sound_ = std::move(f); }                  // hitSound de projectileAnimation.plist al chocar (Projectile::deactivateObject:)
    void spawnHostile(const HostileSpec& s);
    int hostileCount() const;
    // type: 0 Fuego (Fireball), 1 Hielo (Frostbolt). Velocidad en puntos por fotograma, direccion -1/+1
    void spawn(const cocos2d::Vec2& pos, int dir, int type, int damage = 1);
    void update(float dtFrames, const HitFn& hit);
    int activeCount() const;
    int firedCount() const { return fired_; }
    int hostileFired() const { return hostileFired_; }

private:
    struct Proj;
    struct Anim { float delay = 0.05f; int frames = 1; };
    struct Def { std::string name, hitEffect; Anim start, middle, hit, absorb; float w = 15, h = 22; };
    void loadDefs();
    cocos2d::Node* parent_ = nullptr;
    const CollisionWorld* world_ = nullptr;
    std::vector<std::unique_ptr<Proj>> list_;
    Def defs_[2];
    bool loaded_ = false;
    int fired_ = 0, hostileFired_ = 0;
    PlayerHitFn playerHit_;
    struct HDef { float w = 10, h = 10; float hitDelay = 0.06f; int hitFrames = 5, middleFrames = 0; float middleDelay = 0.08f; };
    std::map<std::string, HDef> hdefs_;
    SoundFn sound_;
    const HDef& hdef(const std::string& name);
};

}  // namespace fl
