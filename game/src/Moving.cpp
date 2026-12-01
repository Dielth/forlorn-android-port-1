#include "Moving.h"

#include "Player.h"

#include <android/log.h>

#include <algorithm>
#include <cmath>

USING_NS_CC;

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FLGAME", __VA_ARGS__)

namespace fl {

namespace {

float bounceOut(float t) {
    if (t < 1 / 2.75f) return 7.5625f * t * t;
    if (t < 2 / 2.75f) { t -= 1.5f / 2.75f; return 7.5625f * t * t + 0.75f; }
    if (t < 2.5f / 2.75f) { t -= 2.25f / 2.75f; return 7.5625f * t * t + 0.9375f; }
    t -= 2.625f / 2.75f; return 7.5625f * t * t + 0.984375f;
}

// Suavizados de CCEase* (getEasedAction::): nombre -> f(u), u en [0,1]
float ease(const std::string& n, float u) {
    u = std::max(0.0f, std::min(1.0f, u));
    if (n.empty() || n == "-" || n == "0") return u;
    if (n == "InOut") return u < 0.5f ? 0.5f * std::pow(2 * u, 2.0f) : 1 - 0.5f * std::pow(2 * (1 - u), 2.0f);
    if (n == "In") return std::pow(u, 2.0f);
    if (n == "Out") return 1 - std::pow(1 - u, 2.0f);
    if (n == "ExponentialIn") return u == 0 ? 0 : std::pow(2.0f, 10 * (u - 1));
    if (n == "ExponentialOut") return u == 1 ? 1 : 1 - std::pow(2.0f, -10 * u);
    if (n == "ExponentialInOut") { if (u == 0 || u == 1) return u; return u < 0.5f ? 0.5f * std::pow(2.0f, 10 * (2 * u - 1)) : 0.5f * (2 - std::pow(2.0f, -10 * (2 * u - 1))); }
    if (n == "SineIn") return 1 - std::cos(u * 1.5707963f);
    if (n == "SineOut") return std::sin(u * 1.5707963f);
    if (n == "SineInOut") return -0.5f * (std::cos(3.1415926f * u) - 1);
    if (n == "BounceOut") return bounceOut(u);
    if (n == "BounceIn") return 1 - bounceOut(1 - u);
    if (n == "BounceInOut") return u < 0.5f ? (1 - bounceOut(1 - 2 * u)) * 0.5f : bounceOut(2 * u - 1) * 0.5f + 0.5f;
    return u * u * (3 - 2 * u);          // desconocido: suave
}

}  // namespace

void MovingBlocks::build(const LevelDef& level, CollisionWorld* world,
                         const std::function<Sprite*(const BlockDef*)>& spriteOf,
                         const std::function<Size(const BlockDef&)>& frameSize,
                         const std::function<void(const std::string&)>& callGroup) {
    world_ = world; callGroup_ = callGroup;
    blocks_.clear();
    for (const auto& b : level.blocks) {
        const bool moving = b.type == "moving";
        const bool spring = b.type == "BlockSpring";
        if (!moving && !spring) continue;
        Size sz = frameSize(b);
        if (sz.width <= 0 || sz.height <= 0) continue;
        const float rot = std::fmod(std::fabs(b.rotation), 180.0f);
        if (std::fabs(rot - 90.0f) < 1.0f) std::swap(sz.width, sz.height);
        MB m;
        m.def = &b; m.sprite = spriteOf ? spriteOf(&b) : nullptr;
        m.w = sz.width; m.h = sz.height; m.oneWay = b.passable;
        m.start = m.pos = m.lastPos = b.pos;
        m.isSpring = spring;
        if (moving) {
            if (!b.checkpoints.empty()) {
                for (const auto& c : b.checkpoints) { Step s; s.delay = c.delay; s.dur = c.duration; s.delta = c.pos; s.ease = c.ease; s.group = c.spawnGroup; m.steps.push_back(s); }
            } else if (b.duration > 0 || b.target != Vec2::ZERO) {
                Step s; s.dur = b.duration; s.delta = b.target; s.ease = b.easingType; m.steps.push_back(s);
            }
            m.loop = b.actionType == "repeat";
            const bool once = b.actionType == "once";
            if (!once && !m.loop) {                          // ida y vuelta: secuencia + secuencia invertida
                std::vector<Step> rev;
                for (auto it = m.steps.rbegin(); it != m.steps.rend(); ++it) { Step r = *it; r.delta = Vec2(-r.delta.x, -r.delta.y); r.group.clear(); rev.push_back(r); }
                m.steps.insert(m.steps.end(), rev.begin(), rev.end());
                m.loop = true;
            }
            for (const auto& s : m.steps) m.total += s.delay + s.dur;
            m.groupFired.assign(m.steps.size(), 0);
            m.dormant = b.spawnedByTrigger;
            m.active = !m.dormant;
            m.startWait = b.actionDelay;
        } else {
            m.dormant = true;                                 // BlockSpring: se activa por grupo (aproximacion, ver docs)
        }
        // la plataforma ocupa su sitio en la colision (dinamica)
        m.solidIdx = world->addDynamic({m.pos.x - m.w / 2, m.pos.y - m.h / 2, m.pos.x + m.w / 2, m.pos.y + m.h / 2}, m.oneWay);
        // MovingBlock con spawnedByTrigger: VISIBLE y solido desde el principio, pero dormido (sin moverse) hasta que lo llama su grupo.
        // MovingBlock::activateObject: hace setVisible(YES) + addMovableBlock sin mirar spawnedByTrigger [V] (MovableBlock/Block::activateObject: si lo miran);
        // BlockWithAction::runSelectiveActivation solo arranca la accion con una llamada de grupo. Asi las puertas de piedra de las cerraduras
        // (sn_frostlevel_door_stone, 'lockDoor') estan cerradas hasta abrir la cerradura y los carambanos cuelgan hasta que caen.
        blocks_.push_back(std::move(m));
    }
    LOGI("MOVILES plataformas=%d (moving+BlockSpring)", count());
}

void MovingBlocks::resetAll() {
    for (auto& m : blocks_) {
        const bool moving = !m.isSpring;
        m.t = 0; m.finished = false; std::fill(m.groupFired.begin(), m.groupFired.end(), 0);
        m.startWait = moving ? m.def->actionDelay : 0;
        m.dormant = moving ? m.def->spawnedByTrigger : true;
        m.active = moving && !m.dormant;
        m.lastPos = m.start;
        setPos(m, m.start, world_);
        if (world_) world_->setDynamicEnabled(m.solidIdx, true);
        if (m.sprite) m.sprite->setVisible(!m.def->invisible);
    }
}

int MovingBlocks::movingCount() const {
    int n = 0;
    for (const auto& m : blocks_) n += m.isSpring ? 0 : 1;
    return n;
}

void MovingBlocks::setPos(MB& m, const Vec2& p, CollisionWorld* w) {
    m.pos = p;
    if (m.sprite) m.sprite->setPosition(p);
    if (w) w->moveDynamic(m.solidIdx, {p.x - m.w / 2, p.y - m.h / 2, p.x + m.w / 2, p.y + m.h / 2});
    if (!m.children.empty()) moveChildren(m, p - m.start);
}

void MovingBlocks::moveChildren(MB& m, const Vec2& off) {
    for (const auto& c : m.children) {
        if (c.sprite) c.sprite->setPosition(c.start + off);
        if (world_ && c.blockIndex >= 0 && c.def->type == "solid") world_->shiftBlockSolids(c.blockIndex, off.x, off.y);
        if (childExtra_) childExtra_(c.def, off);
    }
}

void MovingBlocks::attachChildren(const LevelDef& level, const std::function<Sprite*(const BlockDef*)>& spriteOf,
                                  const std::function<void(const BlockDef*, const Vec2&)>& extra) {
    childExtra_ = extra;
    int n = 0;
    for (size_t i = 0; i < level.blocks.size(); ++i) {
        const BlockDef& b = level.blocks[i];
        if (b.lockedTo.empty() || b.lockedTo == "0") continue;
        if (b.type != "disabled" && b.type != "solid" && b.type != "BlockCombinationLock") continue;   // dano, trampas e interruptores: sin enganchar (su zona es fija)
        for (auto& m : blocks_) {
            if (m.isSpring || m.def->type != "moving" || m.def->trapID != b.lockedTo || m.def == &b) continue;
            Child c;
            c.def = &b; c.sprite = spriteOf ? spriteOf(&b) : nullptr; c.blockIndex = static_cast<int>(i);
            c.start = c.sprite ? c.sprite->getPosition() : b.pos;
            m.children.push_back(c);
            ++n;
            break;
        }
    }
    LOGI("MOVILES bloques enganchados a plataformas (lockedTo)=%d", n);
}

void MovingBlocks::groupCall(const std::string& group, int mode) {
    if (group.empty() || group == "0") return;
    for (auto& m : blocks_) {
        if (m.def->groupID != group) continue;
        if ((mode == 0 || mode == 2) && m.dormant) {
            m.dormant = false; m.active = true; m.t = 0; m.startWait = m.def->actionDelay; m.finished = false;
            std::fill(m.groupFired.begin(), m.groupFired.end(), 0);
            LOGI("MOVILES grupo '%s' despierta bloque en (%.0f,%.0f): pasos=%zu espera=%.1f", group.c_str(), m.start.x, m.start.y, m.steps.size(), m.startWait);
            if (!m.isSpring) setPos(m, m.start, world_);                 // empieza siempre desde su posicion inicial
            if (!m.isSpring) { world_->setDynamicEnabled(m.solidIdx, true); if (m.sprite && !m.def->invisible) m.sprite->setVisible(true); }
        }
        else if (mode == 1 && !m.isSpring) { m.active = false; m.dormant = true; world_->setDynamicEnabled(m.solidIdx, false); if (m.sprite) m.sprite->setVisible(false); }
        else if (mode == 3) { m.active = false; }
    }
}

void MovingBlocks::resetGroup(const std::string& group) {
    if (group.empty() || group == "0") return;
    for (auto& m : blocks_) {
        if (m.def->groupID != group || m.isSpring) continue;
        setPos(m, m.start, world_);
        m.t = 0; m.finished = false; m.active = false;
        std::fill(m.groupFired.begin(), m.groupFired.end(), 0);
        if (m.def->spawnedByTrigger) {                    // vuelve a quedar dormido en su sitio (visible y solido) hasta que se le llame
            m.dormant = true;
        } else {
            m.active = true;
        }
    }
}

void MovingBlocks::update(float dt, Player& player, const Box&) {
    for (auto& m : blocks_) {
        if (!m.active || m.finished || m.steps.empty()) continue;
        if (m.startWait > 0) { m.startWait -= dt; continue; }
        m.t += dt;
        float t = m.t;
        if (m.loop && m.total > 0) t = std::fmod(m.t, m.total);
        else if (!m.loop && m.t >= m.total) { t = m.total; m.finished = true; LOGI("MOVILES bloque (%.0f,%.0f) termino su accion en (%.0f,%.0f)", m.start.x, m.start.y, m.pos.x, m.pos.y); }
        // posicion en la secuencia: suma de tramos completos + parcial con suavizado
        Vec2 p = m.start;
        float acc = 0;
        for (size_t i = 0; i < m.steps.size(); ++i) {
            const Step& s = m.steps[i];
            const float t0 = acc + s.delay, t1 = t0 + s.dur;
            if (t >= acc && m.groupFired[i] == 0 && !s.group.empty() && t >= t0 - 1e-4f) { m.groupFired[i] = 1; if (callGroup_) callGroup_(s.group); }
            if (t >= t1) { p += s.delta; }
            else if (t > t0) { p += s.delta * ease(s.ease, (t - t0) / std::max(0.0001f, s.dur)); break; }
            else break;
            acc = t1;
        }
        // al repetir, los avisos de grupo se rearman
        if (m.loop && m.total > 0 && m.t > m.total && std::fmod(m.t, m.total) < dt) std::fill(m.groupFired.begin(), m.groupFired.end(), 0);
        const Vec2 delta = p - m.pos;
        // el jugador se mueve con la plataforma si esta encima de ella
        const Vec2 pp = player.position();
        const float feet = pp.y - Player::kHeight / 2;
        const float top = m.pos.y + m.h / 2;
        if (std::fabs(feet - top) <= 4.0f && pp.x + Player::kWidth / 2 > m.pos.x - m.w / 2 && pp.x - Player::kWidth / 2 < m.pos.x + m.w / 2 && player.vy() <= 0.5f)
            player.nudge(delta);
        setPos(m, p, world_);
    }
}

std::vector<std::pair<Box, bool>> MovingBlocks::endpointBoxes() const {
    std::vector<std::pair<Box, bool>> out;
    for (const auto& m : blocks_) {
        Vec2 p = m.start;
        auto add = [&](const Vec2& q) { out.push_back({{q.x - m.w / 2, q.y - m.h / 2, q.x + m.w / 2, q.y + m.h / 2}, m.oneWay}); };
        const bool once = !m.loop && !m.isSpring;
        if (!once) add(p);                                   // un bloque 'once' no se queda en su posicion inicial: solo cuenta la final
        if (m.isSpring) { add(m.def->target); continue; }
        for (const auto& s : m.steps) { p += s.delta; if (!once) add(p); }
        if (once) add(p);
    }
    return out;
}

}  // namespace fl
