#include "Projectiles.h"

#include "Particles.h"

#include <android/log.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

USING_NS_CC;

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FLGAME", __VA_ARGS__)

namespace fl {

struct ProjectileSystem::Proj {
    enum State { Flying, Hit, Absorb, Bounce, Fade, Done } st = Flying;
    int type = 1, dir = 1, damage = 1;
    bool hostile = false;
    std::string name;
    Vec2 pos, vel, kick;
    float scale = 1.0f, life = 2.0f;
    float t = 0, stT = 0;
    Sprite* sprite = nullptr;
    ParticleSystemQuad* tail = nullptr;
};

ProjectileSystem::ProjectileSystem() {}
ProjectileSystem::~ProjectileSystem() {}

void ProjectileSystem::loadDefs() {
    if (loaded_) return;
    loaded_ = true;
    auto cache = SpriteFrameCache::getInstance();
    auto fu = FileUtils::getInstance();
    for (const std::string& f : {std::string("Effects_spritesheet_01-hd.plist"), std::string("Effects_spritesheet_01.plist")})
        if (fu->isFileExist(f)) { cache->addSpriteFramesWithFile(f); break; }
    // valores por defecto = projectileAnimation.plist (kProjFire_Fireball / kProjFrost_Frostbolt); se sobrescriben si el archivo existe
    auto mk = [](float d, int n) { Anim a; a.delay = d; a.frames = n; return a; };     // C++11: sin inicializacion con llaves de miembros con valor por defecto
    defs_[0].name = "Fireball"; defs_[0].start = mk(0.06f, 5); defs_[0].middle = mk(0.085f, 9); defs_[0].hit = mk(0.06f, 5); defs_[0].absorb = mk(0.06f, 7); defs_[0].hitEffect = "fireHit.plist";
    defs_[1].name = "Frostbolt"; defs_[1].start = mk(0.04f, 6); defs_[1].middle = mk(0.04f, 8); defs_[1].hit = mk(0.04f, 4); defs_[1].absorb = mk(0.05f, 5); defs_[1].hitEffect = "frostHit.plist";
    if (!fu->isFileExist("data/projectileAnimation.plist")) return;
    ValueMap root = fu->getValueMapFromFile("data/projectileAnimation.plist");
    const char* keys[2] = {"kProjFire_Fireball", "kProjFrost_Frostbolt"};
    for (int i = 0; i < 2; ++i) {
        auto it = root.find(keys[i]);
        if (it == root.end() || it->second.getType() != Value::Type::MAP) continue;
        const ValueMap& m = it->second.asValueMap();
        auto getAnim = [&](const char* k, Anim& a) {
            auto f = m.find(k);
            if (f == m.end() || f->second.getType() != Value::Type::MAP) return;
            const ValueMap& am = f->second.asValueMap();
            auto d = am.find("delay"); if (d != am.end()) a.delay = d->second.asFloat();
            auto n = am.find("frames"); if (n != am.end()) a.frames = std::max(1, n->second.asInt());
        };
        getAnim("start", defs_[i].start); getAnim("middle", defs_[i].middle); getAnim("hit", defs_[i].hit); getAnim("absorb", defs_[i].absorb);
        auto w = m.find("width"); if (w != m.end()) defs_[i].w = w->second.asFloat();
        auto h = m.find("height"); if (h != m.end()) defs_[i].h = h->second.asFloat();
        auto he = m.find("hitEffect"); if (he != m.end()) defs_[i].hitEffect = he->second.asString();
    }
}

void ProjectileSystem::init(Node* parent, const CollisionWorld* world) {
    parent_ = parent; world_ = world;
    loadDefs();
}

int ProjectileSystem::activeCount() const {
    int n = 0;
    for (const auto& p : list_) n += p->st == Proj::Flying ? 1 : 0;
    return n;
}

const ProjectileSystem::HDef& ProjectileSystem::hdef(const std::string& name) {
    auto it = hdefs_.find(name);
    if (it != hdefs_.end()) return it->second;
    HDef d;
    auto fu = FileUtils::getInstance();
    if (fu->isFileExist("data/projectileAnimation.plist")) {
        ValueMap root = fu->getValueMapFromFile("data/projectileAnimation.plist");
        auto f = root.find(name);
        if (f != root.end() && f->second.getType() == Value::Type::MAP) {
            const ValueMap& m = f->second.asValueMap();
            auto w = m.find("width"); if (w != m.end()) d.w = w->second.asFloat();
            auto h = m.find("height"); if (h != m.end()) d.h = h->second.asFloat();
            auto hi = m.find("hit");
            if (hi != m.end() && hi->second.getType() == Value::Type::MAP) {
                const ValueMap& hm = hi->second.asValueMap();
                auto dl = hm.find("delay"); if (dl != hm.end()) d.hitDelay = dl->second.asFloat();
                auto fr = hm.find("frames"); if (fr != hm.end()) d.hitFrames = std::max(1, fr->second.asInt());
            }
            auto mi = m.find("middle");
            if (mi != m.end() && mi->second.getType() == Value::Type::MAP) {
                const ValueMap& mm = mi->second.asValueMap();
                auto dl = mm.find("delay"); if (dl != mm.end()) d.middleDelay = dl->second.asFloat();
                auto fr = mm.find("frames"); if (fr != mm.end()) d.middleFrames = std::max(0, fr->second.asInt());
            }
        }
    }
    return hdefs_[name] = d;
}

int ProjectileSystem::hostileCount() const {
    int n = 0;
    for (const auto& p : list_) n += (p->hostile && p->st == Proj::Flying) ? 1 : 0;
    return n;
}

void ProjectileSystem::spawnHostile(const HostileSpec& s) {
    if (!parent_) return;
    std::unique_ptr<Proj> p(new Proj());
    p->hostile = true; p->name = s.name; p->pos = s.pos; p->vel = s.vel; p->kick = s.kick; p->life = s.life; p->scale = s.scale > 0 ? s.scale : 1.0f;
    p->damage = std::max(1, s.damage);
    p->type = s.name.find("Fire") != std::string::npos ? 0 : (s.name.find("Frost") != std::string::npos ? 1 : 4);   // Projectile::getProjTypeFromName:
    p->sprite = Sprite::createWithSpriteFrameName(s.name + "_start_001.png");
    if (!p->sprite) p->sprite = Sprite::createWithSpriteFrameName(s.name + "_middle_001.png");
    if (!p->sprite) p->sprite = Sprite::create();
    p->sprite->setPosition(p->pos);
    p->sprite->setScale(p->scale);
    p->sprite->setRotation(CC_RADIANS_TO_DEGREES(std::atan2(s.vel.y, -s.vel.x)));
    parent_->addChild(p->sprite, 19990);
    hdef(s.name);
    ++hostileFired_;
    list_.push_back(std::move(p));
}

void ProjectileSystem::spawn(const Vec2& pos, int dir, int type, int damage) {
    if (!parent_) return;
    std::unique_ptr<Proj> p(new Proj());
    p->type = type == 0 ? 0 : 1; p->dir = dir < 0 ? -1 : 1; p->damage = std::max(1, damage); p->pos = pos;
    const Def& d = defs_[p->type];
    char name[64];
    snprintf(name, sizeof name, "%s_start_001.png", d.name.c_str());
    p->sprite = Sprite::createWithSpriteFrameName(name);
    if (!p->sprite) p->sprite = Sprite::create();
    p->sprite->setPosition(pos);
    p->sprite->setFlippedX(p->dir == 1);                    // el arte mira a la izquierda (Projectile::activateObject: flipX si direccion == 1)
    parent_->addChild(p->sprite, 20000);
    if (auto ps = createParticle(p->type == 0 ? "Fireball_tail2.plist" : "Frostbolt_tail.plist")) {
        ps->setPositionType(ParticleSystem::PositionType::RELATIVE);
        ps->setPosition(pos);
        ps->setAutoRemoveOnFinish(true);
        parent_->addChild(ps, 19999);
        ps->retain();                                       // lo retenemos: la auto-eliminacion al terminar lo quitaria del arbol
        p->tail = ps;
    }
    ++fired_;
    LOGI("PROYECTIL disparado: %s en (%.0f,%.0f) dir=%d", d.name.c_str(), pos.x, pos.y, p->dir);
    list_.push_back(std::move(p));
}

void ProjectileSystem::clear() {
    for (auto& p : list_) {
        if (p->tail) { p->tail->stopSystem(); p->tail->release(); p->tail = nullptr; }
        if (p->sprite) p->sprite->removeFromParent();
    }
    list_.clear();
}

void ProjectileSystem::update(float dtFrames, const HitFn& hit) {
    const float dtS = dtFrames / 60.0f;
    for (auto& up : list_) {
        Proj& p = *up;
        p.stT += dtS;
        if (p.hostile) {
            const HDef& hd = hdef(p.name);
            if (p.st == Proj::Flying) {
                p.t += dtS;
                float left = dtFrames;
                while (left > 1e-4f && p.st == Proj::Flying) {
                    const float s = std::min(1.0f, left);
                    left -= s;
                    p.pos += p.vel * s;
                    const Box b = {p.pos.x - hd.w * 0.5f * p.scale, p.pos.y - hd.h * 0.5f * p.scale, p.pos.x + hd.w * 0.5f * p.scale, p.pos.y + hd.h * 0.5f * p.scale};
                    if (playerHit_ && playerHit_(b, p.damage, p.type, p.pos, p.kick)) { p.st = Proj::Hit; p.stT = 0; }
                    else if (world_ && world_->overlapsSolid(b)) { p.st = Proj::Hit; p.stT = 0; }
                }
                if (p.st == Proj::Flying && p.t >= p.life) { p.st = Proj::Fade; p.stT = 0; }
            }
            char hn[96];
            hn[0] = 0;
            if (p.st == Proj::Flying) {
                if (hd.middleFrames > 0) snprintf(hn, sizeof hn, "%s_middle_%03d.png", p.name.c_str(), 1 + static_cast<int>(p.t / hd.middleDelay) % hd.middleFrames);
            } else if (p.st == Proj::Hit) {
                snprintf(hn, sizeof hn, "%s_hit_%03d.png", p.name.c_str(), std::min(hd.hitFrames, 1 + static_cast<int>(p.stT / hd.hitDelay)));
                if (p.stT >= hd.hitFrames * hd.hitDelay) p.st = Proj::Done;
            } else if (p.st == Proj::Fade) {
                p.sprite->setOpacity(static_cast<GLubyte>(std::max(0.0f, 255.0f * (1.0f - p.stT / 0.2f))));
                if (p.stT >= 0.2f) p.st = Proj::Done;
            }
            if (hn[0]) if (auto fr = SpriteFrameCache::getInstance()->getSpriteFrameByName(hn)) p.sprite->setSpriteFrame(fr);
            p.sprite->setPosition(p.pos);
            continue;
        }
        const Def& d = defs_[p.type];
        if (p.st == Proj::Flying) {
            p.t += dtS;
            // avance de 10 por fotograma, en subpasos de <= 1 fotograma para no atravesar paredes ni enemigos
            float left = dtFrames;
            while (left > 1e-4f && p.st == Proj::Flying) {
                const float s = std::min(1.0f, left);
                left -= s;
                p.pos.x += p.dir * 10.0f * s;
                const Box b = {p.pos.x - d.w * 0.5f, p.pos.y - d.h * 0.5f, p.pos.x + d.w * 0.5f, p.pos.y + d.h * 0.5f};
                const int r = hit ? hit(b, p.damage, p.type, p.pos) : 0;
                if (r == 1) { p.st = Proj::Hit; p.stT = 0; if (sound_) sound_(p.type == 0 ? "kProjFire_Fireball_hit" : "kProjFrost_Frostbolt_hit", p.pos); }
                else if (r == 3) { p.st = Proj::Bounce; p.stT = 0; }
                else if (r == 2) { p.st = Proj::Absorb; p.stT = 0; }
                else if (world_ && world_->overlapsSolid(b)) { p.st = Proj::Hit; p.stT = 0; if (sound_) sound_(p.type == 0 ? "kProjFire_Fireball_hit" : "kProjFrost_Frostbolt_hit", p.pos); LOGI("PROYECTIL choca con un solido en (%.0f,%.0f)", p.pos.x, p.pos.y); }
                if (r != 0) LOGI("PROYECTIL objetivo en (%.0f,%.0f): resultado %d", p.pos.x, p.pos.y, r);
            }
            if (p.st == Proj::Flying && p.t >= 0.6f) { p.st = Proj::Fade; p.stT = 0; LOGI("PROYECTIL fin de alcance en (%.0f,%.0f)", p.pos.x, p.pos.y); }      // maxDuration -> fadeAndDeactivate
            if (p.st != Proj::Flying && p.tail) p.tail->stopSystem();
        }
        // ---- animacion
        char name[64];
        switch (p.st) {
            case Proj::Flying: {
                const float startLen = d.start.frames * d.start.delay;
                if (p.t < startLen) snprintf(name, sizeof name, "%s_start_%03d.png", d.name.c_str(), std::min(d.start.frames, 1 + static_cast<int>(p.t / d.start.delay)));
                else snprintf(name, sizeof name, "%s_middle_%03d.png", d.name.c_str(), 1 + static_cast<int>((p.t - startLen) / d.middle.delay) % d.middle.frames);
                break;
            }
            case Proj::Hit:
                snprintf(name, sizeof name, "%s_hit_%03d.png", d.name.c_str(), std::min(d.hit.frames, 1 + static_cast<int>(p.stT / d.hit.delay)));
                if (p.stT >= d.hit.frames * d.hit.delay) p.st = Proj::Done;
                break;
            case Proj::Absorb:
                snprintf(name, sizeof name, "%s_absorb_%03d.png", d.name.c_str(), std::min(d.absorb.frames, 1 + static_cast<int>(p.stT / d.absorb.delay)));
                if (p.stT >= d.absorb.frames * d.absorb.delay) p.st = Proj::Done;
                break;
            case Proj::Bounce:                       // Projectile::bounceOffAndFade: rebota y se desvanece (0.7 s en el original)
                snprintf(name, sizeof name, "%s_start_001.png", d.name.c_str());
                p.pos += Vec2(-p.dir * 2.0f * dtFrames, (3.0f - p.stT * 12.0f) * dtFrames);
                p.sprite->setOpacity(static_cast<GLubyte>(std::max(0.0f, 255.0f * (1.0f - p.stT / 0.7f))));
                if (p.stT >= 0.7f) p.st = Proj::Done;
                break;
            case Proj::Fade:
                snprintf(name, sizeof name, "%s_middle_001.png", d.name.c_str());
                p.sprite->setOpacity(static_cast<GLubyte>(std::max(0.0f, 255.0f * (1.0f - p.stT / 0.2f))));
                if (p.stT >= 0.2f) p.st = Proj::Done;
                break;
            default: name[0] = 0; break;
        }
        if (name[0]) if (auto fr = SpriteFrameCache::getInstance()->getSpriteFrameByName(name)) p.sprite->setSpriteFrame(fr);
        p.sprite->setPosition(p.pos);
        if (p.tail && p.st == Proj::Flying) p.tail->setPosition(p.pos);
    }
    // limpia los terminados
    for (auto it = list_.begin(); it != list_.end();) {
        if ((*it)->st == Proj::Done) {
            if ((*it)->tail) { (*it)->tail->stopSystem(); (*it)->tail->release(); (*it)->tail = nullptr; }
            (*it)->sprite->removeFromParent();
            it = list_.erase(it);
        } else ++it;
    }
}

}  // namespace fl
