#include "Collision.h"

#include <algorithm>
#include <cmath>

USING_NS_CC;

namespace fl {

void CollisionWorld::build(const LevelDef& level, const std::function<Size(const BlockDef&)>& frameSize) {
    dynIdx_.clear(); bounce_.clear(); solids_.clear(); curves_.clear(); solidGrid_.clear(); curveGrid_.clear();
    for (size_t i = 0; i < level.blocks.size(); ++i) {
        const BlockDef& b = level.blocks[i];
        if (b.type == "bouncy") {
            Size bs = frameSize(b);
            if (bs.width > 0 && bs.height > 0) {
                // Block::rect: la caja NO sigue la rotacion del dibujo; solo intercambia ancho y alto cuando esta girado 90 grados [V]
                // (antes se usaba la caja alineada que contiene al bloque rotado: zona demasiado grande en las setas inclinadas)
                const float rot90 = std::fmod(std::fabs(b.rotation), 180.0f);
                const bool swapWH = std::fabs(rot90 - 90.0f) < 1.0f;
                const float ex = swapWH ? bs.height : bs.width;
                const float ey = swapWH ? bs.width : bs.height;
                BounceZone z;
                z.box = {b.pos.x - ex / 2, b.pos.y - ey / 2, b.pos.x + ex / 2, b.pos.y + ey / 2};
                z.vel = Vec2(b.bounceX, b.bounceY);
                bounce_.push_back(z);
            }
            continue;
        }
        const bool isSolid = b.type == "solid";
        const bool isShaky = b.type == "shaky";            // plataformas 'shaky' estaticas por ahora (sin temblor ni caida)
        if (isSolid || isShaky) {
            Size s = frameSize(b);
            if (s.width <= 0 || s.height <= 0) continue;
            // Block::rect: ancho y alto se intercambian si el bloque esta rotado 90 grados
            const float rot = std::fmod(std::fabs(b.rotation), 180.0f);
            if (std::fabs(rot - 90.0f) < 1.0f) std::swap(s.width, s.height);
            Solid so;
            so.box = {b.pos.x - s.width / 2, b.pos.y - s.height / 2, b.pos.x + s.width / 2, b.pos.y + s.height / 2};
            so.home = so.box;
            so.oneWay = b.passable;                     // ShakyBlock: sin la clave passable es un solido normal (PlayLayer::createBlock: solo llama a setPassable en los moving)
            so.blockIndex = static_cast<int>(i);
            so.playerOnly = b.playerExclusive;
            so.enabled = !b.spawnedByTrigger;
            solids_.push_back(so);
            insertSolid(static_cast<int>(solids_.size()) - 1);
        } else if (b.type == "curved" && b.points.size() >= 2) {
            Curve c;
            c.pts = b.points;
            c.passable = b.passable;
            c.blockIndex = static_cast<int>(i);
            c.enabled = !b.spawnedByTrigger;
            std::sort(c.pts.begin(), c.pts.end(), [](const Vec2& a, const Vec2& d) { return a.x < d.x; });
            c.bounds = {c.pts.front().x, 1e9f, c.pts.back().x, -1e9f};
            for (const auto& p : c.pts) { c.bounds.b = std::min(c.bounds.b, p.y); c.bounds.t = std::max(c.bounds.t, p.y); }
            curves_.push_back(c);
            insertCurve(static_cast<int>(curves_.size()) - 1);
        }
    }
}

void CollisionWorld::resetEnabled(const LevelDef& level) {
    for (auto& s : solids_) {
        if (s.dynamic || s.blockIndex < 0 || s.blockIndex >= static_cast<int>(level.blocks.size())) continue;
        s.enabled = !level.blocks[s.blockIndex].spawnedByTrigger;
    }
    for (auto& c : curves_) {
        if (c.blockIndex < 0 || c.blockIndex >= static_cast<int>(level.blocks.size())) continue;
        c.enabled = !level.blocks[c.blockIndex].spawnedByTrigger;
    }
}

void CollisionWorld::insertSolid(int idx) {
    const Box& b = solids_[idx].box;
    for (int cx = static_cast<int>(std::floor(b.l / kCell)); cx <= static_cast<int>(std::floor(b.r / kCell)); ++cx)
        for (int cy = static_cast<int>(std::floor(b.b / kCell)); cy <= static_cast<int>(std::floor(b.t / kCell)); ++cy)
        {
            auto& cell = solidGrid_[key(cx, cy)];
            if (std::find(cell.begin(), cell.end(), idx) == cell.end()) cell.push_back(idx);     // idempotente: los bloques enganchados se reinsertan al moverse
        }
}

void CollisionWorld::shiftBlockSolids(int blockIndex, float dx, float dy) {
    for (size_t i = 0; i < solids_.size(); ++i) {
        Solid& so = solids_[i];
        if (so.blockIndex != blockIndex || so.dynamic) continue;
        so.box = {so.home.l + dx, so.home.b + dy, so.home.r + dx, so.home.t + dy};
        insertSolid(static_cast<int>(i));                    // las celdas antiguas quedan con el indice (inofensivo: se comprueba la caja actual)
    }
}

void CollisionWorld::insertCurve(int idx) {
    const Box& b = curves_[idx].bounds;
    for (int cx = static_cast<int>(std::floor(b.l / kCell)); cx <= static_cast<int>(std::floor(b.r / kCell)); ++cx)
        for (int cy = static_cast<int>(std::floor((b.b - 40) / kCell)); cy <= static_cast<int>(std::floor((b.t + 40) / kCell)); ++cy)
            curveGrid_[key(cx, cy)].push_back(idx);
}

void CollisionWorld::candidates(const Box& a, std::vector<int>& solids, std::vector<int>& curves) const {
    solids.clear(); curves.clear();
    for (int cx = static_cast<int>(std::floor(a.l / kCell)); cx <= static_cast<int>(std::floor(a.r / kCell)); ++cx) {
        for (int cy = static_cast<int>(std::floor(a.b / kCell)); cy <= static_cast<int>(std::floor(a.t / kCell)); ++cy) {
            auto it = solidGrid_.find(key(cx, cy));
            if (it != solidGrid_.end()) solids.insert(solids.end(), it->second.begin(), it->second.end());
            auto jt = curveGrid_.find(key(cx, cy));
            if (jt != curveGrid_.end()) curves.insert(curves.end(), jt->second.begin(), jt->second.end());
        }
    }
    for (int d : dynIdx_) solids.push_back(d);
    solids.erase(std::remove_if(solids.begin(), solids.end(), [this](int i) { return !solids_[i].enabled; }), solids.end());
    curves.erase(std::remove_if(curves.begin(), curves.end(), [this](int i) { return !curves_[i].enabled; }), curves.end());
    std::sort(solids.begin(), solids.end()); solids.erase(std::unique(solids.begin(), solids.end()), solids.end());
    std::sort(curves.begin(), curves.end()); curves.erase(std::unique(curves.begin(), curves.end()), curves.end());
}

bool CollisionWorld::curveHeightAt(const Curve& c, float x, float* y) {
    if (x < c.pts.front().x || x > c.pts.back().x) return false;
    for (size_t i = 0; i + 1 < c.pts.size(); ++i) {
        const Vec2& a = c.pts[i]; const Vec2& d = c.pts[i + 1];
        if (x >= a.x && x <= d.x) {
            const float dx = d.x - a.x;
            *y = dx < 1e-4f ? std::max(a.y, d.y) : a.y + (d.y - a.y) * (x - a.x) / dx;
            return true;
        }
    }
    return false;
}

MoveResult CollisionWorld::moveX(Vec2& pos, float w, float h, float dx, float stepUp) const {
    MoveResult r;
    if (dx == 0) return r;
    pos.x += dx;
    Box me = {pos.x - w / 2, pos.y - h / 2, pos.x + w / 2, pos.y + h / 2};
    std::vector<int> ss, cs;
    candidates(me, ss, cs);
    for (int i : ss) {
        const Solid& s = solids_[i];
        if (s.oneWay) continue;                         // las plataformas de un solo sentido no bloquean de lado
        me = {pos.x - w / 2, pos.y - h / 2, pos.x + w / 2, pos.y + h / 2};
        if (!overlap(me, s.box)) continue;
        if (stepUp > 0) {                                // escalon bajo: se sube en vez de bloquear (Player::collisionReact:: con +10)
            const float rise = s.box.t - (pos.y - h / 2);
            if (rise > 0 && rise <= stepUp) { pos.y = s.box.t + h / 2; r.stepped = true; continue; }
        }
        if (dx > 0) { pos.x = s.box.l - w / 2; r.hitRight = true; }
        else { pos.x = s.box.r + w / 2; r.hitLeft = true; }
    }
    return r;
}

MoveResult CollisionWorld::moveY(Vec2& pos, float w, float h, float dy, bool snapToGround) const {
    MoveResult r;
    const float prevBottom = pos.y - h / 2;
    pos.y += dy;
    Box me = {pos.x - w / 2, pos.y - h / 2, pos.x + w / 2, pos.y + h / 2};
    Box sweep = {me.l, std::min(me.b, prevBottom) - 12, me.r, std::max(me.t, prevBottom + h)};
    std::vector<int> ss, cs;
    candidates(sweep, ss, cs);
    // solidos
    for (int i : ss) {
        const Solid& s = solids_[i];
        me = {pos.x - w / 2, pos.y - h / 2, pos.x + w / 2, pos.y + h / 2};
        if (!overlap(me, s.box)) continue;
        if (dy <= 0) {
            // aterrizaje: los de un solo sentido solo si veniamos de arriba de su cara superior
            if (s.oneWay && prevBottom < s.box.t - 2.0f) continue;
            pos.y = s.box.t + h / 2; r.landed = true; r.groundFriction = s.friction;
        } else if (!s.oneWay) {
            pos.y = s.box.b - h / 2; r.hitCeiling = true;
        }
    }
    // Suelo curvo. CurvedBlock::checkCurveCollision:: + Player::collideWithGround::::: en una curva NO pasable, si la x del
    // jugador cae dentro de un tramo y sus pies quedan por debajo de la superficie, el jugador se coloca sobre ella SIN limite de
    // altura (la curva es terreno macizo por debajo de su linea). En una curva 'passable' solo si venia de arriba (+10).
    // Antes limitaba el escalon a 9 px y el jugador caia por los huecos entre curvas contiguas (bucle de caidas).
    float feet = pos.y - h / 2;
    if (dy <= 0 || snapToGround) {
        const float kMaxUp = 70.0f;      // limite de seguridad contra techos/curvas superpuestas (el original no lo tiene: suposicion)
        float best = 0; bool have = false; float bestFric = 1.0f;
        for (int i : cs) {
            float gy;
            const Curve& cv = curves_[i];
            if (!curveHeightAt(cv, pos.x, &gy)) continue;
            bool ok = false;
            if (!cv.passable) {
                const float up = gy - feet;                                  // >0: pies por debajo de la superficie
                ok = (up > 0 && up <= kMaxUp) || (up <= 0 && -up <= 10.0f && snapToGround);   // subir al terreno / bajar pegado a la pendiente
            } else {
                const bool crossed = prevBottom >= gy - 10.0f && feet <= gy;
                const bool walking = snapToGround && feet <= gy + 10.0f && feet >= gy - 9.0f;
                ok = crossed || walking;
            }
            if (!ok) continue;
            if (!have || std::fabs(gy - feet) < std::fabs(best - feet)) { best = gy; have = true; bestFric = cv.friction; }
        }
        if (have) { pos.y = best + h / 2; r.landed = true; r.groundFriction = bestFric; }
    }
    return r;
}

void CollisionWorld::setBlockEnabled(int blockIndex, bool en) {
    for (auto& so : solids_) if (so.blockIndex == blockIndex) so.enabled = en;
    for (auto& c : curves_) if (c.blockIndex == blockIndex) c.enabled = en;
}

void CollisionWorld::enableAll() {
    for (auto& so : solids_) so.enabled = true;
    for (auto& c : curves_) c.enabled = true;
}

int CollisionWorld::addDynamic(const Box& b, bool oneWay) {
    Solid so; so.box = b; so.oneWay = oneWay; so.dynamic = true;
    solids_.push_back(so);
    dynIdx_.push_back(static_cast<int>(solids_.size()) - 1);
    return static_cast<int>(solids_.size()) - 1;
}

void CollisionWorld::addStaticSolid(const Box& b, bool oneWay) {
    Solid so; so.box = b; so.oneWay = oneWay;
    solids_.push_back(so);
    insertSolid(static_cast<int>(solids_.size()) - 1);
}

bool CollisionWorld::bounceAt(const Box& pb, Vec2* vel, Box* zone) const {
    for (const auto& z : bounce_) {
        if (overlap(pb, z.box)) { if (vel) *vel = z.vel; if (zone) *zone = z.box; return true; }
    }
    return false;
}

bool CollisionWorld::overlapsSolid(const Box& b) const {
    std::vector<int> ss, cs;
    candidates(b, ss, cs);
    for (int i : ss) {
        const Solid& s = solids_[i];
        if (!s.enabled || s.oneWay || s.playerOnly) continue;
        if (overlap(s.box, b)) return true;
    }
    for (int i : cs) {
        const Curve& c = curves_[i];
        if (!c.enabled || c.passable) continue;
        float gy;
        if (curveHeightAt(c, (b.l + b.r) * 0.5f, &gy) && b.b < gy && b.t > gy - 40.0f) return true;     // terreno bajo la linea (se limita el grosor)
    }
    return false;
}

bool CollisionWorld::surfaceBelow(float x, float yFrom, float yTo, float* surfaceY) const {
    if (yFrom < yTo) std::swap(yFrom, yTo);
    Box col = {x - 1.0f, yTo, x + 1.0f, yFrom};
    std::vector<int> ss, cs;
    candidates(col, ss, cs);
    bool found = false;
    float best = yTo;
    for (int i : ss) {
        const Solid& s = solids_[i];
        if (x < s.box.l || x > s.box.r) continue;
        if (s.box.t > yFrom || s.box.t < yTo) continue;
        if (!found || s.box.t > best) { best = s.box.t; found = true; }
    }
    for (int i : cs) {
        float gy;
        if (!curveHeightAt(curves_[i], x, &gy)) continue;
        if (gy > yFrom || gy < yTo) continue;
        if (!found || gy > best) { best = gy; found = true; }
    }
    if (found && surfaceY) *surfaceY = best;
    return found;
}

bool CollisionWorld::groundedProbe(const Vec2& pos, float w, float h, float eps, float* friction) const {
    const float feet = pos.y - h / 2;
    Box probe = {pos.x - w / 2 + 0.5f, feet - eps, pos.x + w / 2 - 0.5f, feet + 1.0f};
    std::vector<int> ss, cs;
    candidates(probe, ss, cs);
    for (int i : ss) {
        const Solid& s = solids_[i];
        if (!overlap(probe, s.box)) continue;
        if (s.oneWay && feet < s.box.t - 3.0f) continue;
        if (friction) *friction = s.friction;
        return true;
    }
    for (int i : cs) {
        float gy;
        if (!curveHeightAt(curves_[i], pos.x, &gy)) continue;
        if (feet - gy <= eps && feet - gy >= -4.0f) { if (friction) *friction = curves_[i].friction; return true; }
    }
    return false;
}

int CollisionWorld::groundBlock(const Vec2& pos, float w, float h, float eps) const {
    const float feet = pos.y - h / 2;
    Box probe = {pos.x - w / 2 + 0.5f, feet - eps, pos.x + w / 2 - 0.5f, feet + 1.0f};
    std::vector<int> ss, cs;
    candidates(probe, ss, cs);
    for (int i : ss) {
        const Solid& s = solids_[i];
        if (!s.enabled || !overlap(probe, s.box)) continue;
        if (s.oneWay && feet < s.box.t - 3.0f) continue;
        return s.blockIndex;
    }
    for (int i : cs) {
        float gy;
        if (!curves_[i].enabled || !curveHeightAt(curves_[i], pos.x, &gy)) continue;
        if (feet - gy <= eps && feet - gy >= -4.0f) return curves_[i].blockIndex;
    }
    return -1;
}

}  // namespace fl
