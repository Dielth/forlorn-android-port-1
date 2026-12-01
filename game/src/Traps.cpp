#include "Traps.h"

#include "Particles.h"

#include <android/log.h>

#include <algorithm>
#include <cmath>
#include <map>

USING_NS_CC;

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FLGAME", __VA_ARGS__)

namespace fl {

namespace {
// LaserBeam::laserDirection: 1 derecha, 2 arriba, 3 izquierda, 4 abajo
Vec2 dirVec(int dir) {
    switch (dir) {
        case 1: return Vec2(1, 0);
        case 2: return Vec2(0, 1);
        case 4: return Vec2(0, -1);
        default: return Vec2(-1, 0);
    }
}
bool overlaps(const Box& a, const Box& b) { return a.l < b.r && a.r > b.l && a.b < b.t && a.t > b.b; }
}  // namespace

void TrapSystem::clearNodes() {
    for (auto& t : traps_) {
        if (t.beam) { t.beam->removeFromParent(); t.beam = nullptr; }
        if (t.hitFx) { t.hitFx->removeFromParent(); t.hitFx = nullptr; }
        if (t.shineFx) { t.shineFx->removeFromParent(); t.shineFx = nullptr; }
    }
}

void TrapSystem::reset(const LevelDef& level) {
    const Hooks h = hooks_;
    clearNodes();
    build(level, h);
}

void TrapSystem::build(const LevelDef& level, const Hooks& hooks) {
    hooks_ = hooks;
    traps_.clear(); unsupported_ = 0; shots_ = 0; orphans_ = 0; laserHits_ = 0; falls_ = 0; riders_ = 0;
    std::map<std::string, int> areaById;                       // ID del trap -> indice
    std::map<std::string, const BlockDef*> movingById;         // ID del bloque 'moving' -> bloque (padre de unos pinchos)
    for (const auto& b : level.blocks)
        if (b.type == "moving" && !b.trapID.empty()) movingById[b.trapID] = &b;
    bool anyLaser = false;
    for (const auto& b : level.blocks) {
        if (b.type != "trap" && b.type != "damaging" && b.type != "trapLaser" && b.type != "trapFalling") continue;
        T t;
        t.d = &b;
        t.pos = b.pos;
        t.kind = b.type == "damaging" ? kDamaging : (b.type == "trapLaser" ? kLaser : (b.type == "trapFalling" ? kFalling : (b.bType == "Area" ? kArea : kShooter)));
        if (t.kind == kDamaging || t.kind == kFalling) {
            Size sz = hooks_.frameSize ? hooks_.frameSize(b) : Size::ZERO;
            if (sz.width <= 0 || sz.height <= 0) continue;
            const float rot = std::fmod(std::fabs(b.rotation), 180.0f);
            if (std::fabs(rot - 90.0f) < 1.0f) std::swap(sz.width, sz.height);
            t.sz = sz;
            t.box = {b.pos.x - sz.width / 2, b.pos.y - sz.height / 2, b.pos.x + sz.width / 2, b.pos.y + sz.height / 2};
            t.boxH = b.boxHeight;
        } else if (t.kind == kLaser) {
            // TrapLaser::updateLaserDirection: rotacion (+180 con flipX) -90 -> abajo, 90 -> arriba, 180 -> derecha, otra -> izquierda
            float r = b.rotation;
            if (b.flipX) r = std::fmod(r + 180.0f, 360.0f);
            t.dir = std::fabs(r + 90.0f) < 0.01f ? 4 : (std::fabs(r - 90.0f) < 0.01f ? 2 : (std::fabs(r - 180.0f) < 0.01f ? 1 : 3));
            t.frost = b.laserType == "Frost";
            t.maxLen = b.maxLaserLength > 0 ? b.maxLaserLength : 500.0f;
            anyLaser = true;
        } else {
            // el arte mira a la izquierda; rotacion horaria theta -> rumbo (-cos, sin); flipX lo refleja (Trap::fireProjectile)
            const float th = b.rotation * 3.14159265f / 180.0f;
            t.heading = Vec2((b.flipX ? 1.0f : -1.0f) * std::cos(th), std::sin(th));
        }
        t.speed = b.bSpeed; t.interval = b.bInt; t.dur = b.bDur; t.delay = b.actionDelay;
        t.isChild = t.kind != kLaser && t.kind != kFalling && !b.lockedTo.empty() && b.lockedTo != "0";
        if (t.kind == kDamaging && t.isChild) {
            auto mv = movingById.find(b.lockedTo);
            if (mv != movingById.end()) { t.riderOf = mv->second; t.isChild = false; ++riders_; }
        }
        t.dormant = b.spawnedByTrigger && !t.isChild;
        t.active = !t.dormant && !t.isChild;
        if (t.kind == kArea && !b.trapID.empty()) areaById[b.trapID] = static_cast<int>(traps_.size());
        traps_.push_back(std::move(t));
    }
    if (anyLaser) {                                            // atlas del haz (frostLaser_01.png / fireLaser_01.png)
        auto fu = FileUtils::getInstance();
        for (const std::string& f : {std::string("laserTest-hd.plist"), std::string("laserTest.plist")})
            if (fu->isFileExist(f)) { SpriteFrameCache::getInstance()->addSpriteFramesWithFile(f); break; }
    }
    // hijos -> padre (lockedTo = ID del trap)
    for (size_t i = 0; i < traps_.size(); ++i) {
        T& c = traps_[i];
        if (!c.isChild) continue;
        auto it = areaById.find(c.d->lockedTo);
        if (it == areaById.end()) { ++orphans_; c.active = false; if (hooks_.setVisible) hooks_.setVisible(c.d, false); continue; }     // su padre no existe: se queda apagado
        c.parent = it->second;
        traps_[it->second].children.push_back(static_cast<int>(i));
        if (hooks_.setVisible) hooks_.setVisible(c.d, false);
    }
    int areas = 0, shooters = 0, dam = 0, kids = 0, lasers = 0, ice = 0;
    for (const auto& t : traps_) { areas += t.kind == kArea; shooters += t.kind == kShooter; dam += t.kind == kDamaging; kids += t.isChild; lasers += t.kind == kLaser; ice += t.kind == kFalling; }
    LOGI("TRAPS areas=%d disparadores=%d daninos=%d hijos=%d huerfanos=%d sobre_plataforma=%d lasers=%d carambanos=%d", areas, shooters, dam, kids, orphans_, riders_, lasers, ice);
}

int TrapSystem::activeCount() const {
    int n = 0;
    for (const auto& t : traps_) n += t.active ? 1 : 0;
    return n;
}

int TrapSystem::litLasers() const {
    int n = 0;
    for (const auto& t : traps_) n += (t.kind == kLaser && t.lit) ? 1 : 0;
    return n;
}

void TrapSystem::setChildren(T& a, bool on) {
    for (int ci : a.children) {
        T& c = traps_[ci];
        if (on && !c.active) { c.active = true; c.t = 0; c.started = false; c.nextFire = 0; }
        else if (!on) c.active = false;
        if (hooks_.setVisible) hooks_.setVisible(c.d, on && !c.d->invisible);
    }
}

void TrapSystem::fireShot(T& t) {
    ProjectileSystem::HostileSpec s;
    s.name = t.d->bType;
    s.pos = t.pos;
    s.vel = t.heading * t.speed;
    s.life = t.dur > 0 ? t.dur : 5.0f;
    ++shots_;
    if (hooks_.fire) hooks_.fire(s);
}

void TrapSystem::groupCall(const std::string& group, int mode) {
    if (group.empty() || group == "0") return;
    for (size_t i = 0; i < traps_.size(); ++i) {
        T& t = traps_[i];
        if (t.d->groupID != group) continue;
        if ((mode == 0 || mode == 2) && (t.dormant || t.paused)) {
            t.dormant = false; t.paused = false; t.active = true; t.t = 0; t.started = false; t.nextFire = 0;
        } else if (mode == 1) {
            t.dormant = true; t.active = false; t.started = false;
            if (t.kind == kArea) setChildren(t, false);
        } else if (mode == 3) t.paused = true;
    }
}

// ---------------------------------------------------------------- lasers

void TrapSystem::ensureBeam(T& t) {
    if (t.beam || !parent_) return;
    Sprite* sp = Sprite::createWithSpriteFrameName(t.frost ? "frostLaser_01.png" : "fireLaser_01.png");
    if (!sp) return;
    static const float rot[5] = {0.0f, 0.0f, -90.0f, -180.0f, 90.0f};     // LaserBeam::setDirection: rotacion del sprite (arte hacia la derecha)
    sp->setAnchorPoint(Vec2(0.0f, 0.5f));
    sp->setRotation(rot[t.dir]);
    sp->setBlendFunc(BlendFunc::ADDITIVE);
    sp->setVisible(false);
    parent_->addChild(sp, 19980);
    t.beam = sp;
    t.beamW = std::max(1.0f, sp->getContentSize().width);
    t.thick = sp->getContentSize().height * 0.8f;                           // LaserBeam::rect: alto = spriteHeight * 0.8
    // impacto (laserHitFire/Frost.plist) y brillo a lo largo del haz (laserBeamParticle.plist); LaserBeam::setDirection fija sus direcciones
    t.hitFx = createParticle(t.frost ? "laserHitFrost.plist" : "laserHitFire.plist");
    if (t.hitFx) {
        t.hitFx->setPositionType(ParticleSystem::PositionType::FREE);
        const bool vert = t.dir == 2 || t.dir == 4;
        t.hitFx->setPosVar(vert ? Vec2(10.0f, 3.0f) : Vec2(3.0f, 10.0f));
        if (t.hitFx->getEmitterMode() == ParticleSystem::Mode::GRAVITY) {
            static const Vec2 grav[5] = {Vec2(0, 0), Vec2(-200, 0), Vec2(0, -200), Vec2(200, 0), Vec2(0, 200)};
            static const float ang[5] = {0, 180, 270, 0, 90};
            t.hitFx->setGravity(grav[t.dir]);
            t.hitFx->setAngle(ang[t.dir]);
        }
        t.hitFx->stopSystem();
        parent_->addChild(t.hitFx, 19985);
    }
    t.shineFx = createParticle("laserBeamParticle.plist");
    if (t.shineFx) {
        t.shineFx->setPositionType(ParticleSystem::PositionType::GROUPED);
        t.shineFx->setStartColor(t.frost ? Color4F(0.7f, 0.7f, 1.0f, 1.0f) : Color4F(1.0f, 0.7f, 0.7f, 1.0f));
        t.shineFx->setRotation(rot[t.dir]);
        t.shineFx->stopSystem();
        parent_->addChild(t.shineFx, 19984);
    }
}

void TrapSystem::laserOn(T& t) {
    if (t.lit) return;
    t.lit = true; t.len = 0; t.effLen = 0; t.reported = false; t.blocked = false;
    ensureBeam(t);
    if (t.beam) { t.beam->setScaleX(0.0f); t.beam->setVisible(true); }
    if (t.shineFx) t.shineFx->resetSystem();
    if (hooks_.setFrame) {                                                  // Trap::showLight: el emisor se enciende
        std::string on = t.d->texture;
        const size_t p = on.rfind("_off.png");
        if (p != std::string::npos) { on.replace(p, 8, "_on.png"); hooks_.setFrame(t.d, on); }
    }
}

void TrapSystem::laserOff(T& t) {
    if (!t.lit) return;
    t.lit = false; t.len = 0; t.effLen = 0; t.blocked = false;
    if (t.beam) t.beam->setVisible(false);
    if (t.hitFx) t.hitFx->stopSystem();
    if (t.shineFx) t.shineFx->stopSystem();
    if (hooks_.setFrame) hooks_.setFrame(t.d, t.d->texture);
}

void TrapSystem::updateLaser(T& t, float ds, float df, bool near, const Box& pb) {
    if (!near) {                                                            // fuera de la zona: el original lo desactiva con su seccion
        if (t.wasNear || t.lit) { laserOff(t); t.t = 0; t.started = false; }
        t.wasNear = false;
        return;
    }
    t.wasNear = true;
    t.t += ds;
    if (t.childOffT >= 0 && t.lit) { t.childOffT -= ds; if (t.childOffT <= 0) { t.childOffT = -1; laserOff(t); } }
    if (!t.started && t.t >= t.delay) { t.started = true; t.nextFire = t.t; }
    if (t.started && t.t >= t.nextFire) {                                   // TrapLaser::fireProjectile = activateLaser (+ apagado a los bDur s si no es permanente)
        laserOn(t);
        if (t.dur > 0) t.childOffT = t.dur;
        t.nextFire = t.interval > 0 ? t.t + t.interval : 1e9f;
    }
    if (!t.lit) return;
    // LaserBeam::update: crece 10 * speedMod por fotograma hasta maxLaserLength; collisionReact/doGroundCheck lo cortan contra el suelo
    t.len = std::min(t.maxLen, t.effLen + 10.0f * df);
    const Vec2 d = dirVec(t.dir);
    const float lim = std::min(t.maxLen, t.len + 12.0f);
    auto solidAtS = [&](float s) {
        if (!hooks_.solidAt) return false;
        const Vec2 p = t.pos + d * s;
        return hooks_.solidAt(Box{p.x - 2.0f, p.y - 2.0f, p.x + 2.0f, p.y + 2.0f});
    };
    float start = 0, freeLen = lim;
    bool hit = false;
    if (solidAtS(0)) {                                                      // emisor empotrado en una pared: se ignora el tramo inicial (hasta 48 puntos)
        float s = 6;
        while (s <= 48 && solidAtS(s)) s += 6;
        if (s > 48) { freeLen = 0; hit = true; start = lim + 1; }
        else start = s;
    }
    for (float s = start; s <= lim; s += 6.0f)
        if (solidAtS(s)) { freeLen = s; hit = true; break; }
    t.effLen = std::max(0.0f, std::min(t.len, freeLen));
    const bool blockedNow = hit && freeLen <= t.len + 6.0f;
    if (blockedNow && !t.blocked && t.hitFx) t.hitFx->resetSystem();
    if (!blockedNow && t.blocked && t.hitFx) t.hitFx->stopSystem();
    t.blocked = blockedNow;
    if (t.beam) {
        t.beam->setPosition(t.pos);
        t.beam->setScaleX(t.effLen / t.beamW);
        t.beam->setVisible(t.effLen > 0.5f);
    }
    if (t.hitFx && t.blocked) t.hitFx->setPosition(t.pos + d * std::max(0.0f, t.effLen - 10.0f));
    if (t.shineFx) {
        t.shineFx->setPosition(t.pos + d * (t.effLen * 0.5f));
        t.shineFx->setPosVar(Vec2(t.effLen / 2.2f, 0.0f));
    }
    if (!t.reported && (t.len >= t.maxLen || t.blocked)) {
        t.reported = true;
        LOGI("LASER %s dir=%d largo=%.0f (libre %.0f, max %.0f)%s", t.frost ? "Frost" : "Fire", t.dir, t.effLen, hit ? freeLen : t.maxLen, t.maxLen, t.blocked ? " cortado por un solido" : "");
    }
    // danio: caja del haz (largo x 0.8 de alto del sprite)
    if (t.effLen > 1.0f) {
        const float h = t.thick * 0.5f;
        Box bx;
        if (t.dir == 1) bx = Box{t.pos.x, t.pos.y - h, t.pos.x + t.effLen, t.pos.y + h};
        else if (t.dir == 3) bx = Box{t.pos.x - t.effLen, t.pos.y - h, t.pos.x, t.pos.y + h};
        else if (t.dir == 2) bx = Box{t.pos.x - h, t.pos.y, t.pos.x + h, t.pos.y + t.effLen};
        else bx = Box{t.pos.x - h, t.pos.y - t.effLen, t.pos.x + h, t.pos.y};
        if (overlaps(bx, pb) && hooks_.damagePlayer) {
            if (++laserHits_ <= 3) LOGI("LASER %s toca al jugador (largo %.0f)", t.frost ? "Frost" : "Fire", t.effLen);
            hooks_.damagePlayer(Vec2((bx.l + bx.r) * 0.5f, (bx.b + bx.t) * 0.5f), Vec2(4.0f, 4.0f), 1, t.frost ? 1 : 0);   // Projectile: damage 1, projType 1 = Hielo / 0 = Fuego
        }
    }
}

// ---------------------------------------------------------------- carambanos

void TrapSystem::updateFalling(T& t, float ds, const Box& pb) {
    if (t.fstate == 0) {
        // TrapFalling::rect con boxModified: zona bajo el carambano, el doble de ancho y boxHeight de alto
        const Box z{t.pos.x - t.sz.width, t.pos.y - t.sz.height * 0.5f - t.boxH, t.pos.x + t.sz.width, t.pos.y - t.sz.height * 0.5f};
        if (overlaps(z, pb)) { t.fstate = 1; t.ft = 0; ++falls_; LOGI("CARAMBANO activado en (%.0f,%.0f)", t.pos.x, t.pos.y); }
        return;
    }
    if (t.fstate == 3) {                                                    // restablecido al alejarse el jugador (resetObject al volver a cargar su seccion)
        if (std::fabs((pb.l + pb.r) * 0.5f - t.pos.x) > 1500.0f) {
            t.fstate = 0; t.off = Vec2::ZERO;
            if (hooks_.setOffset) hooks_.setOffset(t.d, t.off);
            if (hooks_.setVisible) hooks_.setVisible(t.d, !t.d->invisible);
        }
        return;
    }
    t.ft += ds;
    if (t.fstate == 1) {                                                    // CCRepeat(CCSequence(MoveBy(0.05,(5,0)), MoveBy(0.05,(-5,0))), 3)
        if (t.ft >= 0.3f) { t.fstate = 2; t.ft -= 0.3f; t.off = Vec2::ZERO; }
        else {
            const float c = std::fmod(t.ft, 0.1f);
            t.off = Vec2(c < 0.05f ? 5.0f * (c / 0.05f) : 5.0f * (1.0f - (c - 0.05f) / 0.05f), 0.0f);
        }
    }
    if (t.fstate == 2) {                                                    // CCEaseIn(MoveBy(0.7, (0,-300)), 2) y 0.2 s de espera antes de sleepAndDeactivate
        const float p = std::min(1.0f, t.ft / 0.7f);
        t.off = Vec2(0.0f, -300.0f * p * p);
        if (t.ft >= 0.9f) {
            t.fstate = 3;
            if (hooks_.setVisible) hooks_.setVisible(t.d, false);
            return;
        }
    }
    if (hooks_.setOffset) hooks_.setOffset(t.d, t.off);
    // changeBoundingBox(1): tipo 6 -> danio por contacto (takeDamage con empuje (4,4) y tipo fisico 5)
    const Vec2 c = t.pos + t.off;
    const Box bx{c.x - t.sz.width / 2, c.y - t.sz.height / 2, c.x + t.sz.width / 2, c.y + t.sz.height / 2};
    if (overlaps(bx, pb) && hooks_.damagePlayer) hooks_.damagePlayer(c, Vec2(4.0f, 4.0f), 1, 5);
}

// ---------------------------------------------------------------- bucle

void TrapSystem::update(float dtSec, const Box& view, const Box& pb) {
    const float m = 700.0f;
    const float ds = std::min(0.1f, dtSec);
    const float df = std::min(5.0f, dtSec * 60.0f);
    for (size_t i = 0; i < traps_.size(); ++i) {
        T& t = traps_[i];
        if (t.kind == kFalling) { updateFalling(t, ds, pb); continue; }
        if (t.kind == kLaser) {
            if (!t.active || t.paused) { if (t.lit) laserOff(t); t.wasNear = false; continue; }
            const float mm = m + t.maxLen;
            const bool nearL = t.pos.x > view.l - mm && t.pos.x < view.r + mm && t.pos.y > view.b - mm && t.pos.y < view.t + mm;
            updateLaser(t, ds, df, nearL, pb);
            continue;
        }
        if (!t.active || t.paused) continue;
        if (t.kind == kDamaging) {                                          // los hijos solo estan activos mientras su padre los tiene encendidos
            Box bx = t.box;
            if (t.riderOf) {                                                // pinchos sobre una plataforma movil: viajan con ella
                Vec2 pp = t.riderOf->pos; bool vis = true;
                if (hooks_.spriteState && hooks_.spriteState(t.riderOf, &pp, &vis)) {
                    const Vec2 delta = pp - t.riderOf->pos;
                    if (delta != t.riderDelta) { t.riderDelta = delta; if (hooks_.setOffset) hooks_.setOffset(t.d, delta); }
                    bx = Box{t.box.l + delta.x, t.box.b + delta.y, t.box.r + delta.x, t.box.t + delta.y};
                    if (!vis) continue;                                     // la plataforma aun no ha aparecido
                }
            }
            if (overlaps(bx, pb) && hooks_.damagePlayer) {
                ++contacts_;
                // PlayLayer::collisionCheckObject (bloques tipo 4/6): takeDamage(pos, kick (4,4), block.damage, block.dmgType);
                // dmgType = getDamageTypeFromString(damageType): Fire 0, Frost 1, Magic 4, otro (Physical) 5 -> la postura correspondiente es inmune
                const std::string& dt = t.d->damageType;
                const int dmgType = dt == "Fire" ? 0 : (dt == "Frost" ? 1 : (dt == "Magic" ? 4 : 5));
                hooks_.damagePlayer(Vec2((bx.l + bx.r) * 0.5f, (bx.b + bx.t) * 0.5f), Vec2(4.0f, 4.0f), std::max(1, t.d->damagePoints), dmgType);
            }
            continue;
        }
        const bool near = t.isChild ? true : (t.pos.x > view.l - m && t.pos.x < view.r + m && t.pos.y > view.b - m && t.pos.y < view.t + m);
        if (!near && !(t.kind == kArea && t.childOffT >= 0)) continue;
        t.t += ds;
        if (t.kind == kArea) {
            if (t.childOffT >= 0) { t.childOffT -= ds; if (t.childOffT <= 0) { t.childOffT = -1; setChildren(t, false); } }
            if (!t.started && t.t >= t.delay) { t.started = true; t.nextFire = t.t; }
            if (t.started && t.t >= t.nextFire) {
                setChildren(t, true);                                       // TrapArea::fireProjectile -> activateChildren
                if (t.dur >= 0) t.childOffT = t.dur;                        // y a los bDur segundos deactivateChildren (-1 = permanente)
                t.nextFire = t.interval > 0 ? t.t + t.interval : 1e9f;
            }
        } else {
            if (!t.started && t.t >= t.delay) { t.started = true; t.nextFire = t.t; }
            if (t.started && t.t >= t.nextFire) {
                fireShot(t);
                t.nextFire = t.interval > 0 ? t.t + t.interval : 1e9f;
            }
        }
    }
}

}  // namespace fl
