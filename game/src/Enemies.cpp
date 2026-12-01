#include "Enemies.h"

#include "Particles.h"

#include <android/log.h>
#include <sys/system_properties.h>
#include "DebugProps.h"

#include <algorithm>
#include <cstring>
#include <cmath>
#include <deque>
#include <cstdio>
#include <cstdlib>

USING_NS_CC;

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FLGAME", __VA_ARGS__)

namespace fl {

namespace {

std::map<std::string, EnemyDef> g_defs;
bool g_defsLoaded = false;
std::map<std::string, std::map<std::string, PartFrame>> g_rigs;      // animDesc -> nombre de fotograma -> piezas

std::string str(const ValueMap& m, const char* k, const std::string& d = "") {
    auto it = m.find(k);
    return it == m.end() ? d : it->second.asString();
}
float num(const ValueMap& m, const char* k, float d = 0) {
    auto it = m.find(k);
    return it == m.end() ? d : it->second.asFloat();
}
bool yes(const ValueMap& m, const char* k) {
    const std::string s = str(m, k);
    return s == "YES" || s == "1" || s == "true";
}

void loadDefs() {
    if (g_defsLoaded) return;
    g_defsLoaded = true;
    auto fu = FileUtils::getInstance();
    if (!fu->isFileExist("data/enemyDefinitions.plist")) { LOGI("ENEMIGOS aviso: falta data/enemyDefinitions.plist"); return; }
    ValueMap root = fu->getValueMapFromFile("data/enemyDefinitions.plist");
    for (auto& kv : root) {
        if (kv.second.getType() != Value::Type::MAP) continue;
        const ValueMap& m = kv.second.asValueMap();
        EnemyDef d;
        d.name = kv.first;
        d.aiType = str(m, "AIType");
        d.sheet = str(m, "spriteSheet");
        d.animDesc = str(m, "animDesc");
        d.texture = str(m, "texture");
        d.deathEffect = str(m, "deathEffect");
        d.spawnEffect = str(m, "spawnEffect");
        d.width = num(m, "width", 40); d.height = num(m, "height", 40);
        // NPC::setupNPC: speed -1 -> 1, -2 -> 2, -3 -> 3, 0 -> 1 (el original le suma una variacion aleatoria de hasta +20 %)
        const float sp = num(m, "speed", 1);
        d.speed = (sp == -1 || sp == 0) ? 1.0f : (sp == -2 ? 2.0f : (sp == -3 ? 3.0f : sp));
        d.chaseSpeed = num(m, "chaseSpeed", 1.0f);
        d.aggro = num(m, "aggroRange", 200); if (d.aggro == 0) d.aggro = 200;       // NPC::setupNPC: 0 -> 200
        d.health = num(m, "health", 1); d.damage = num(m, "damage", 1);
        d.swingWidth = num(m, "swingWidth"); d.swingHeight = num(m, "swingHeight"); d.swingDelay = num(m, "swingDelay", 0.4f);
        d.attackCooldown = num(m, "attackCooldown"); d.dmgPerPhase = num(m, "dmgPerPhase", 10);
        d.attackDelay = num(m, "attackDelay", 0.8f); d.attackDistance = num(m, "attackDistance", 300); d.bSpeed = num(m, "bSpeed", 4); d.bDur = num(m, "bDur", 2);
        d.bScale = num(m, "bScale", 1); if (d.bScale == 0) d.bScale = 1; d.bType = str(m, "bType");
        { float px = 0, py = 0; if (sscanf(str(m, "projectileOffset").c_str(), "{%f, %f}", &px, &py) == 2) d.projectileOffset = Vec2(px, py); }
        d.usePA = yes(m, "usePA"); d.useFBF = yes(m, "useFBF"); d.reactToDamage = yes(m, "reactToDamage");
        {
            const std::string im = str(m, "immunity");
            d.immunity = im == "Fire" ? 0 : (im == "Frost" ? 1 : (im == "Magic" ? 4 : 5));     // PlayLayer::getDamageTypeFromString:
            d.immuneToRanged = yes(m, "immuneToRanged"); d.immuneToMelee = yes(m, "immuneToMelee");
        }
        d.ignorePlayer = yes(m, "ignorePlayer");
        d.blastRadius = num(m, "blastRadius", 100); if (d.blastRadius == 0) d.blastRadius = 100;     // NPCBomber::setupNPC: 0 -> 100
        auto kb = m.find("kickBack");
        if (kb != m.end()) {
            float x = 0, y = 0;
            if (sscanf(kb->second.asString().c_str(), "{%f, %f}", &x, &y) == 2 || sscanf(kb->second.asString().c_str(), "{%f,%f}", &x, &y) == 2) d.kickBack = Vec2(x, y);
        }
        if (d.kickBack.x == -1 && d.kickBack.y == -1) d.kickBack = Vec2(4, 2);      // NPC::setupNPC: (-1,-1) -> (4, ?)
        auto an = m.find("animations");
        if (an != m.end() && an->second.getType() == Value::Type::MAP) {
            for (auto& ak : an->second.asValueMap()) {
                if (ak.second.getType() != Value::Type::MAP) continue;
                const ValueMap& am = ak.second.asValueMap();
                EnemyAnim a;
                a.delay = num(am, "delay", 0.08f);
                a.loop = yes(am, "looped");
                a.parts = yes(am, "usesParts");
                a.frameName = str(am, "animFrameName");
                const std::string fr = str(am, "frames", "1");
                if (fr.find(' ') != std::string::npos) {
                    const char* p = fr.c_str();
                    while (*p) { char* e = nullptr; long v = strtol(p, &e, 10); if (e == p) break; a.seq.push_back(static_cast<int>(v)); p = e; }
                    a.frames = static_cast<int>(a.seq.size());
                } else {
                    a.frames = std::max(1, atoi(fr.c_str()));
                }
                d.anims[ak.first] = a;
            }
        }
        g_defs[d.name] = d;
    }
    LOGI("ENEMIGOS definiciones cargadas: %zu", g_defs.size());
}

const std::map<std::string, PartFrame>* loadRig(const std::string& animDesc) {
    if (animDesc.empty()) return nullptr;
    auto it = g_rigs.find(animDesc);
    if (it != g_rigs.end()) return &it->second;
    std::map<std::string, PartFrame>& out = g_rigs[animDesc];
    const std::string path = "data/" + animDesc;
    auto fu = FileUtils::getInstance();
    if (!fu->isFileExist(path)) { LOGI("ENEMIGOS aviso: falta %s", path.c_str()); return &out; }
    ValueMap root = fu->getValueMapFromFile(path);
    auto cont = root.find("animationContainer");
    if (cont == root.end() || cont->second.getType() != Value::Type::MAP) return &out;
    for (auto& fk : cont->second.asValueMap()) {
        if (fk.second.getType() != Value::Type::MAP) continue;
        PartFrame pf;
        for (auto& pk : fk.second.asValueMap()) {
            if (pk.second.getType() != Value::Type::MAP) continue;
            const ValueMap& pm = pk.second.asValueMap();
            PartDef p;
            p.tex = str(pm, "texture");
            p.tag = static_cast<int>(num(pm, "tag"));
            p.z = static_cast<int>(num(pm, "zValue"));
            p.rot = num(pm, "rotation");
            float a = 0, b = 0;
            if (sscanf(str(pm, "position").c_str(), "{%f, %f}", &a, &b) == 2) p.pos = Vec2(a, b);
            if (sscanf(str(pm, "scale").c_str(), "{%f, %f}", &a, &b) == 2) p.scale = Vec2(a, b);
            if (sscanf(str(pm, "flipped").c_str(), "{%f, %f}", &a, &b) == 2) { p.flipX = a != 0; p.flipY = b != 0; }
            pf.parts.push_back(p);
        }
        out[fk.first] = pf;
    }
    LOGI("ENEMIGOS rig %s: %zu fotogramas", animDesc.c_str(), out.size());
    return &out;
}

float rnd01() { return static_cast<float>(std::rand()) / (static_cast<float>(RAND_MAX) + 1.0f); }
Box boxOf(const Vec2& c, float w, float h) { return {c.x - w / 2, c.y - h / 2, c.x + w / 2, c.y + h / 2}; }
bool hits(const Box& a, const Box& b) { return a.l < b.r && a.r > b.l && a.b < b.t && a.t > b.b; }

}  // namespace

// ------------------------------------------------------------------------------------------------------------------
struct EnemyManager::Enemy {
    const NpcDef* npc = nullptr;
    EnemyDef def;
    enum State { Dormant, Spawning, Patrol, Chase, Attack, Cooldown, Hurt, Dying, Dead } st = Dormant;
    bool flying = false, melee = false, boss = false;
    int attackN = 1, addStage = 0, maxHealth = 1;
    // ---- jefe BB (NPCBunnyBoss): vientre (tummy) y cabeza son zonas de golpe; la luz roja/azul decide el elemento que daña la cabeza
    enum BossState { BIdle, BMelee, BSpit, BDazed, BP2Start, BP2Spit, BP2End } bs = BIdle;
    bool tummyActive = false, headActive = false, phaseTwo = false, firstActivate = false, readyToAttack = false, waitForSpit = false;
    int tummyHealth = 15, headHits = 0, bbLight = 1, activeAttack = 0, projSwitch = 0;
    float cdT = -1, headT = -1, iceResetT = -1, adsT = -1, endP2T = -1, spitT = -1, spitOffT = -1, hitT = -1, playerPosT = 0, indT = -1;
    std::string spitGroup;
    Vec2 lastPlayerPos, indicatorPos;
    Sprite* indicator = nullptr;
    // ---- jefe BK (NPCKnightChampion)
    // ---- hito 11: Hopper (SBT), Bouncer, Charger, Bomber, Flamer, Jumper (StoneFish)
    enum Kind { KNormal, KHopper, KBouncer, KCharger, KBomber, KFlamer, KJumper } kind = KNormal;
    int ch = 0;                          // Charger/Bomber: 0 patrulla, 1 carga, 2 bloqueado (idle 2 s)
    float chT = 0, chanceMod = 0, checkVal = 0, bncT = 0;
    int fl = 0;                          // Flamer: 0 nada, 1 toFire, 2 llama, 3 fromFire, 4 enfriamiento
    float flT = 0, flDur = 0, flCounter = 0;
    Sprite* flame = nullptr;
    ParticleSystemQuad* flameFx = nullptr;
    bool bombDone = false, hidden = false, jumping = false, dropDone = false;
    // ---- hito 12: cerebro (AIBrain): comandos encolados por TriggerAICommand
    std::deque<AiCmd> brain;
    bool brainOn = false, spawnCalled = false;
    int cmdMode = 0;                     // 0 comandante (ejecuta el siguiente), 1 idle (temporizador), 2 ir a un punto
    float cmdT = 0;
    Vec2 cmdTarget;
    float rotDeg = 0, jWait = 0, jGrav = 1;
    bool bk = false, caster = false, countDamage = true, chainOn = false, chainHit = false;
    float slowT = 0, slowScale = 1.0f;                  // BaseGameEntity::applyTimeWarp:forDuration: del enemigo golpeado
    cocos2d::ParticleSystem* hammerPs = nullptr;      // NPCKnightChampion hammerEffect: fireBurnEffect.plist sobre el arma desde la primera activacion
    float attackDist = 300;
    enum BkState { KWalk, KSwing, KChainWind, KChain, KChainBack, KAngry, KAngryRun, KCharge, KRunTired, KTired, KTiredNormal } ks = KWalk;
    int hammers = 0, chains = 0, damageTaken = 0;
    float angryT = -1, tiredT = -1, chainT = 0, chainDur = 1, bkLogT = 0;
    Vec2 chainFrom, chainTo, chainPos;
    Sprite *chainTip = nullptr, *chainLink = nullptr;
    Vec2 pos, home;
    float vx = 0, vy = 0;
    bool onGround = false, facingRight = false, aware = false, hitDone = false;
    int health = 1;
    float stateT = 0;            // segundos en el estado actual
    float checkT = 0;            // fotogramas desde la ultima comprobacion de jugador (cada 20) / de golpe (cada 10)
    float swingT = 0;
    float spawnWait = 0;
    float contactCd = 0;
    float t = 0;                 // fase del vuelo
    Node* node = nullptr;
    Node* rig = nullptr;
    Sprite* sprite = nullptr;
    std::map<int, Sprite*> parts;
    const std::map<std::string, PartFrame>* rigFrames = nullptr;
    std::string anim;
    float animT = 0;
    std::string frameBase;       // para animacion cuadro a cuadro

    const EnemyAnim* animDef(const std::string& n) const {
        auto it = def.anims.find(n);
        return it == def.anims.end() ? nullptr : &it->second;
    }
    void play(const std::string& n) { if (anim != n) { anim = n; animT = 0; } }
    float animLength(const std::string& n) const { auto a = animDef(n); return a ? a->frames * a->delay : 0.0f; }
};

EnemyManager::EnemyManager() {}
EnemyManager::~EnemyManager() {}

void EnemyManager::reset(const LevelDef& level) {
    for (auto& e : enemies_) {
        for (Node* n : {static_cast<Node*>(e->node), static_cast<Node*>(e->indicator), static_cast<Node*>(e->flame), static_cast<Node*>(e->flameFx),
                        static_cast<Node*>(e->chainTip), static_cast<Node*>(e->chainLink)})
            if (n && n->getParent()) n->removeFromParent();
    }
    enemies_.clear();
    skipped_ = 0;
    const Hooks h = hooks_;
    Node* p = parent_;
    const CollisionWorld* w = world_;
    build(level, p, w, h);
    if (hooks_.bossBar) hooks_.bossBar(false, 0.0f);
}

void EnemyManager::build(const LevelDef& level, Node* parent, const CollisionWorld* world, const Hooks& hooks) {
    parent_ = parent; world_ = world; hooks_ = hooks;
    loadDefs();
    auto cache = SpriteFrameCache::getInstance();
    auto fu = FileUtils::getInstance();
    std::map<std::string, bool> sheets;
    for (const auto& n : level.npcs) {
        auto it = g_defs.find(n.type);
        const std::string t = it == g_defs.end() ? "" : it->second.aiType;
        // tipos implementados: Melee (Skeleton...) y Bat. El resto aun no (casters, cargadores, jefes...)
        const bool ok = it != g_defs.end() && (t == "Melee" || t == "Bat" || t == "BunnyBoss" || t == "KnightChampion" || t == "Caster" ||
                                               t == "Hopper" || t == "Bouncer" || t == "Charger" || t == "Bomber" || t == "Flamer" || t == "Jumper" || t == "Cinematic");
        if (!ok) { ++skipped_; continue; }
        std::unique_ptr<Enemy> e(new Enemy());
        e->npc = &n;
        e->def = it->second;
        e->kind = t == "Hopper" ? Enemy::KHopper : (t == "Bouncer" ? Enemy::KBouncer : (t == "Charger" ? Enemy::KCharger : (t == "Bomber" ? Enemy::KBomber : (t == "Flamer" ? Enemy::KFlamer : (t == "Jumper" ? Enemy::KJumper : Enemy::KNormal)))));
        e->melee = t == "Melee" || t == "Caster" || t == "Hopper" || t == "Charger" || t == "Bomber" || t == "Flamer" || t == "Bouncer"; e->caster = t == "Caster";
        if (n.aggroRange > 0) e->def.aggro = n.aggroRange;                    // NPC::setupNPC: aggroRange de la instancia (0 -> el de la definicion / 200)
        if (e->kind == Enemy::KFlamer) e->readyToAttack = true;               // NPCFlamer::setupNPC: setReadyToAttack:YES
        if (e->kind == Enemy::KJumper) { e->facingRight = true; }
        if (e->caster) e->attackDist = it->second.attackDistance * (1.0f + 0.1f * (static_cast<float>(std::rand()) / (static_cast<float>(RAND_MAX) + 1.0f)));      // NPCCaster::commonCasterSetup
        e->flying = t == "Bat"; e->boss = t == "BunnyBoss"; e->bk = t == "KnightChampion";
        if (e->bk) { e->def.immuneToRanged = true; e->readyToAttack = true; e->countDamage = true; }      // NPCKnightChampion::setupNPC:
        e->pos = e->home = n.pos;
        e->health = std::max(1, static_cast<int>(e->def.health));
        if (e->boss) e->health = 180;         // NPCBunnyBoss::specificReset: setHealth:0xb4 (la barra divide entre 180)
        e->maxHealth = e->health;
        e->facingRight = n.startDirRight || e->kind == Enemy::KJumper;
        e->spawnWait = n.spawnDelay;
        const std::string sh = e->def.sheet;
        if (!sheets.count(sh)) {
            bool loaded = false;
            for (const std::string& f : {sh + "-hd.plist", sh + ".plist"}) if (fu->isFileExist(f)) { cache->addSpriteFramesWithFile(f); loaded = true; break; }
            sheets[sh] = loaded;
            if (!loaded) LOGI("ENEMIGOS aviso: falta la hoja %s", sh.c_str());
        }
        if (!sheets[sh]) { ++skipped_; continue; }
        e->node = Node::create();
        e->node->setPosition(e->pos);
        {   // PlayLayer::createNPC: customZLayer (B2 en las brujas) -> objectZ = z de esa capa + 1: delante del fondo de la tienda y DETRAS de su frente (capa B1).
            // Aqui el z de la capa es su ultimo lote y el NPC se anade despues, asi que en el empate queda encima de todos los lotes de esa capa.
            const std::string& cz = n.customZLayer;
            if (!cz.empty() && cz != "0" && zWorld_ && layerZ_ && layerZ_->count(cz)) zWorld_->addChild(e->node, layerZ_->at(cz));
            else parent->addChild(e->node);
#ifdef FL_DEBUG_HOOKS
            if (n.type == "Witch" && hooks_.log) hooks_.log("BRUJA_DIAG cz=" + cz + " z=" + std::to_string(e->node->getLocalZOrder()) + " pos=(" + std::to_string((int)e->pos.x) + "," + std::to_string((int)e->pos.y) + ") hoja=" + e->def.sheet + " textura=" + e->def.texture + " usePA=" + std::to_string(e->def.usePA ? 1 : 0) + " anim=" + e->def.animDesc);
#endif
        }
        const bool pa = e->def.usePA && !e->def.animDesc.empty();
        if (pa) {
            e->rigFrames = loadRig(e->def.animDesc);
            e->rig = Node::create();
            e->node->addChild(e->rig);
        }
        if (!pa || !e->rigFrames || e->rigFrames->empty()) {
            e->sprite = Sprite::createWithSpriteFrameName(e->def.texture);
            if (!e->sprite) e->sprite = Sprite::create();
            e->node->addChild(e->sprite);
        } else if (e->def.useFBF) {                      // mezcla: animaciones por piezas (rig) y cuadro a cuadro (FireImp, FrostImp...)
            e->sprite = Sprite::createWithSpriteFrameName(e->def.texture);
            if (e->sprite) { e->node->addChild(e->sprite); e->sprite->setVisible(false); }
        }
        if (e->boss) {                                   // indicador del golpe en columna (150 de ancho); el sprite original se sustituye por un rectangulo
            // NPCBunnyBoss::setupNPC: attackIndicator = sprite character_shadow.png, scaleX = 150 / ancho, scaleY = 2, opacidad 255, z 0x65 en la capa de accion [V]
            for (const char* ind : {"character_shadow-hd.png", "character_shadow.png"}) {
                if (!fu->isFileExist(ind)) continue;
                e->indicator = Sprite::create(ind);
                if (e->indicator) break;
            }
            if (!e->indicator) e->indicator = Sprite::create();
            if (e->indicator->getContentSize().width > 0) { e->indicator->setScaleX(150.0f / e->indicator->getContentSize().width); e->indicator->setScaleY(2.0f); }
            e->indicator->setVisible(false);
            parent->addChild(e->indicator, 5);
        }
        if (e->kind == Enemy::KFlamer) {                 // NPCFlamer::setupFlame: bloque de llama (FireTrap_r / FireTrap_b segun el elemento), girado 90 grados, escala (0.8, 1.2)
            for (const std::string& f : {std::string("FireSheet_01-hd.plist"), std::string("FireSheet_01.plist")})
                if (fu->isFileExist(f)) { cache->addSpriteFramesWithFile(f); break; }
            e->flame = Sprite::createWithSpriteFrameName(e->def.immunity == 0 ? "FireTrap_r_looped_001.png" : "FireTrap_b_looped_001.png");
            if (e->flame) {
                e->flame->setScale(0.8f, 1.2f);
                e->flame->setVisible(false);
                parent->addChild(e->flame, 6);
            }
            e->flameFx = createParticle(e->def.immunity == 0 ? "flamethrowerFire.plist" : "flamethrowerFrost.plist");
            if (e->flameFx) { e->flameFx->setPositionType(ParticleSystem::PositionType::RELATIVE); e->flameFx->stopSystem(); parent->addChild(e->flameFx, 7); }
        }
        if (e->kind == Enemy::KJumper) {                 // NPCJumper::activateObject -> startJumpDelay: invisible y espera antes de saltar
            e->hidden = true; e->node->setVisible(false); e->jumping = false;
            e->jWait = n.jumpDelay + rnd01() * n.jumpDelayVar;
        }
        const bool dormant = n.spawnedByTrigger;
        e->st = dormant ? Enemy::Dormant : (e->melee && n.playSpawn ? Enemy::Spawning : Enemy::Patrol);
        e->node->setVisible(!dormant && !e->hidden);
        e->vx = (e->facingRight ? 1.0f : -1.0f) * e->def.speed;
        enemies_.push_back(std::move(e));
    }
    LOGI("ENEMIGOS creados=%zu omitidos=%d (tipos sin implementar)", enemies_.size(), skipped_);
}

int EnemyManager::aliveCount() const {
    int n = 0;
    for (const auto& e : enemies_) n += (e->st != Enemy::Dead && e->st != Enemy::Dying) ? 1 : 0;
    return n;
}
int EnemyManager::activeCount() const {
    int n = 0;
    for (const auto& e : enemies_) n += (e->st != Enemy::Dormant && e->st != Enemy::Dead) ? 1 : 0;
    return n;
}

void EnemyManager::groupCall(const std::string& group, int mode) {
    if (group.empty() || group == "0") return;
    int woke = 0;
    for (auto& e : enemies_) {
        if (!e->npc->inGroup(group)) continue;
        if ((mode == 0 || mode == 2) && e->st == Enemy::Dormant) {
            ++woke;
            if (hooks_.log) hooks_.log("NPC " + e->def.name + " del grupo '" + group + "' aparece en (" + std::to_string(static_cast<int>(e->pos.x)) + "," + std::to_string(static_cast<int>(e->pos.y)) + ")");
            e->st = (e->melee && e->npc->playSpawn) ? Enemy::Spawning : Enemy::Patrol;
            e->stateT = 0;
            e->node->setVisible(!e->hidden);
        } else if (mode == 1 && e->st != Enemy::Dead && e->st != Enemy::Dying) {
            e->st = Enemy::Dormant;
            e->node->setVisible(false);
        }
    }
}

bool EnemyManager::willHit(const Box& rect) const {
    // PlayLayer::willHitEnemy: cualquier objeto activo de tipo NPC (incluida la caja entera del jefe, aunque no sea danable)
    for (const auto& up : enemies_) {
        const Enemy& e = *up;
        if (e.st == Enemy::Dormant || e.st == Enemy::Dead || e.st == Enemy::Dying || e.st == Enemy::Spawning) continue;
        if (e.npc->ignoreDamage || e.hidden || e.npc->cinematic || e.def.aiType == "Cinematic") continue;      // NPCCinematic: setIgnoreDamage:YES
        if (hits(rect, boxOf(e.pos, e.def.width, e.def.height))) return true;
    }
    return false;
}

// NPC::takeDamage:::::: (tipos: 0 proyectil Fuego, 1 proyectil Hielo, 2 melee Fuego, 3 melee Hielo, 4 magia, 5 fisico).
// Devuelve 1 si el golpe cuenta, 2 si el enemigo lo rechaza, 3 si lo rechaza y es inmune a distancia.
int EnemyManager::applyDamage(Enemy& e, int damage, int type, bool melee, int dirX) {
    (void)melee;
    if (e.kind == Enemy::KBomber && type == 5) { detonateBomb(e, playerPos_); return 2; }     // NPCBomber::takeDamage: el danio fisico lo detona
    if (e.bk && type == 5) return 2;                                      // NPCKnightChampion::takeDamage: el danio fisico no cuenta
    if (e.def.immunity == 0 && (type | 2) == 2) return 2;                 // inmune al Fuego (tipos 0 y 2)
    if (e.def.immunity == 1 && (type | 2) == 3) return 2;                 // inmune al Hielo (tipos 1 y 3)
    if (e.def.immuneToRanged && type < 2) return 3;
    if (e.def.immuneToMelee && type >= 2 && type < 4) return 2;
    e.health -= std::max(1, damage);
    if (e.health <= 0) {
        e.st = Enemy::Dying; e.stateT = 0; e.vx = 0; e.vy = 0;
        if (!e.dropDone && e.npc->drop.valid && hooks_.drop) { e.dropDone = true; hooks_.drop(e.npc->drop, e.pos); }      // suelta su dropItem
        if (e.kind == Enemy::KFlamer) flameOff(e);                            // NPCFlamer::NPCDeath: apaga la llama
        if (e.kind == Enemy::KBomber) detonateBomb(e, playerPos_);            // NPCBomber::tookDamage: al morir detona
        if (!e.def.deathEffect.empty()) {
            if (auto ps = createParticle(e.def.deathEffect)) {
                ps->setPositionType(ParticleSystem::PositionType::RELATIVE);
                ps->setPosition(e.pos);
                ps->setAutoRemoveOnFinish(true);
                parent_->addChild(ps, 5);
            }
        }
        if (hooks_.log) hooks_.log("enemigo derrotado: " + e.def.name);
        if (e.bk) { bkFinishChain(e); if (hooks_.bossBar) hooks_.bossBar(true, 0.0f); }
    } else if (e.bk) {                                                        // el BK no retrocede ni reacciona (actorWeight 3, reactToDamage NO)
        e.aware = true;
        bkTookDamage(e, damage);
        if (hooks_.bossBar) hooks_.bossBar(true, static_cast<float>(e.health) / std::max(1, e.maxHealth));
        e.node->runAction(Sequence::create(TintTo::create(0.05f, 255, 120, 120), TintTo::create(0.15f, 255, 255, 255), nullptr));
        if (hooks_.log) hooks_.log("BK: golpe recibido, vida " + std::to_string(e.health) + ", fase " + std::to_string(e.damageTaken) + "/" + std::to_string(static_cast<int>(e.def.dmgPerPhase)));
    } else {
        e.aware = true;
        if (e.def.reactToDamage) { e.st = Enemy::Hurt; e.stateT = 0; }
        e.vx = static_cast<float>(dirX) * (melee ? swingKnock_.x : 2.0f);      // retroceso: el del golpe en melee (propellActor de swingAttack), 2 si no
        if (!e.flying) { e.vy = melee ? swingKnock_.y : 2.0f; e.onGround = false; }
        e.node->runAction(Sequence::create(TintTo::create(0.05f, 255, 90, 90), TintTo::create(0.15f, 255, 255, 255), nullptr));
    }
    return 1;
}

int EnemyManager::hit(const Box& rect, int damage, int dirX, int type, const Vec2& knock, float slow) {
    swingKnock_ = knock;
    int n = 0;
    for (auto& up : enemies_) {
        Enemy& e = *up;
        if (e.st == Enemy::Dormant || e.st == Enemy::Dead || e.st == Enemy::Dying || e.st == Enemy::Spawning) continue;
        if (e.npc->ignoreDamage || e.npc->cinematic || e.hidden) continue;
        if (e.boss) { if (bossHit(e, rect, damage, type, true) != 0) { ++n; if (slow < 1.0f) { e.slowT = 0.1f; e.slowScale = slow; } } continue; }
        if (!hits(rect, boxOf(e.pos, e.def.width, e.def.height))) continue;
        ++n;
        if (applyDamage(e, damage, type, true, dirX) != 2 && slow < 1.0f) { e.slowT = 0.1f; e.slowScale = slow; }      // 2 = inmune: no cuenta
    }
    return n;
}

int EnemyManager::hitRanged(const Box& rect, int damage, int type, const Vec2& from) {
    for (auto& up : enemies_) {
        Enemy& e = *up;
        if (e.st == Enemy::Dormant || e.st == Enemy::Dead || e.st == Enemy::Dying || e.st == Enemy::Spawning) continue;
        if (e.npc->ignoreDamage || e.npc->cinematic || e.hidden) continue;
        int r = 0;
        if (e.boss) r = bossHit(e, rect, damage, type, false);
        else if (hits(rect, boxOf(e.pos, e.def.width, e.def.height))) r = applyDamage(e, damage, type, false, from.x < e.pos.x ? 1 : -1);
        if (r != 0) return r;
    }
    return 0;
}

void EnemyManager::resetGroup(const std::string& group) {
    // PlayLayer::resetGroup: deja a los objetos del grupo como al empezar (vida completa, en su sitio, sin aparecer) para volver a llamarlos
    if (group.empty() || group == "0") return;
    for (auto& up : enemies_) {
        Enemy& e = *up;
        if (!e.npc->inGroup(group) || e.boss) continue;
        e.health = std::max(1, static_cast<int>(e.def.health));
        e.pos = e.home; e.vx = e.vy = 0; e.aware = false; e.hitDone = false; e.anim.clear(); e.stateT = 0; e.contactCd = 0;
        e.spawnWait = e.npc->spawnDelay;
        e.st = Enemy::Dormant;
        e.node->setVisible(false); e.node->setPosition(e.pos);
    }
}

void EnemyManager::update(float dt, const Vec2& pp, const Box& pb, const Box& view) {
    const float m = 400.0f;
    playerPos_ = pp;
    for (auto& up : enemies_) {
        Enemy& e = *up;
        if (e.st == Enemy::Dormant || e.st == Enemy::Dead) continue;
        // solo se simulan cerca de la camara (el original activa por secciones; margen = suposicion)
        if (e.pos.x < view.l - m || e.pos.x > view.r + m || e.pos.y < view.b - m || e.pos.y > view.t + m) continue;
        float edt = dt;                                                              // parada de tiempo del golpe (swingAttack -> applyTimeWarp:forDuration:)
        if (e.slowT > 0) { e.slowT -= dt / 60.0f; edt = dt * e.slowScale; }
        step(e, edt, pp, pb);
        // ---- animacion
        const EnemyAnim* a = e.animDef(e.anim);
        if (a) {
            e.animT += edt / 60.0f;
            int idx = static_cast<int>(e.animT / std::max(0.001f, a->delay));
            if (a->loop) idx %= std::max(1, a->frames); else idx = std::min(idx, a->frames - 1);
            const int num = a->seq.empty() ? idx + 1 : a->seq[std::min<size_t>(idx, a->seq.size() - 1)];
            const std::string base = !a->frameName.empty() ? a->frameName : (e.def.name + "_" + e.anim);
            char name[96];
            snprintf(name, sizeof name, "%s_%03d.png", base.c_str(), num);
            bool usedRig = false;
            if (e.rig && e.rigFrames && (a->parts || !e.sprite)) {
                auto fit = e.rigFrames->find(name);
                if (e.boss && fit == e.rigFrames->end() && e.animT < 0.05f) LOGI("JEFE fotograma %s NO esta en el rig", name);
                if (fit != e.rigFrames->end()) {
                    usedRig = true;
                    for (auto& kv : e.parts) kv.second->setVisible(false);
                    if (e.boss && e.animT < 0.05f) { int okp = 0; for (const PartDef& q : fit->second.parts) okp += SpriteFrameCache::getInstance()->getSpriteFrameByName(q.tex) ? 1 : 0; LOGI("JEFE fotograma %s: piezas=%zu resueltas=%d primera=(%.0f,%.0f) tex=%s", name, fit->second.parts.size(), okp, fit->second.parts.empty() ? 0.f : fit->second.parts[0].pos.x, fit->second.parts.empty() ? 0.f : fit->second.parts[0].pos.y, fit->second.parts.empty() ? "" : fit->second.parts[0].tex.c_str()); }
                    for (const PartDef& p : fit->second.parts) {
                        Sprite*& sp = e.parts[p.tag];
                        if (!sp) { sp = Sprite::create(); e.rig->addChild(sp); }
                        std::string texName = p.tex;
                        if (e.boss && p.tag == 27) texName = e.bbLight ? "BB_Light_B_1.png" : "BB_Light_R_1.png";      // BBLight (sleepBB)
                        if (e.boss && p.tag == 28) texName = e.projSwitch == 0 ? "BB_Spit_B_1.png" : "BB_Spit_R_1.png";  // BBSpit (initiateSpitAttack)
                        auto fr = SpriteFrameCache::getInstance()->getSpriteFrameByName(texName);
                        if (!fr) { sp->setVisible(false); continue; }
                        sp->setSpriteFrame(fr);
                        if (e.bk && p.tag == 0 && !e.hammerPs) {            // NPCKnightChampion::setupNPC: hammerEffect (fireBurnEffect) pegado al arma, offset (0, 40), posicion relativa [V]
                            if (auto ps = createParticle("fireBurnEffect.plist")) {
                                ps->setPositionType(ParticleSystem::PositionType::RELATIVE);
                                ps->setPosition(Vec2(sp->getContentSize().width * 0.5f, sp->getContentSize().height * 0.5f + 40.0f));
                                sp->addChild(ps, 1);
                                e.hammerPs = ps;
                            }
                        }
                        sp->setVisible(true);
                        sp->setPosition(p.pos);
                        sp->setRotation(p.rot);
                        sp->setScale(p.scale.x, p.scale.y);
                        sp->setFlippedX(p.flipX); sp->setFlippedY(p.flipY);
                        sp->setLocalZOrder(p.z);
                    }
                }
            } else if (e.sprite) {
                if (auto fr = SpriteFrameCache::getInstance()->getSpriteFrameByName(name)) e.sprite->setSpriteFrame(fr);
            }
            if (e.rig && e.sprite) { e.rig->setVisible(usedRig); e.sprite->setVisible(!usedRig); }
        }
        // el arte mira a la IZQUIERDA por defecto (NPCMelee::checkForHit: sin voltear, el golpe va hacia -x)
        const float sx = e.facingRight ? -1.0f : 1.0f;
        if (e.rig) e.rig->setScaleX(sx);
        if (e.sprite) e.sprite->setFlippedX(e.facingRight);
        e.node->setPosition(e.pos);
        if (e.kind == Enemy::KJumper) { e.node->setRotation(e.rotDeg); e.node->setScaleY(e.vx < 0 ? -1.0f : 1.0f); }
        if (e.st == Enemy::Dying && e.stateT > std::max(0.4f, e.animLength("death")) ) {
            e.st = Enemy::Dead; e.node->setVisible(false);
            if (e.bk && hooks_.bossBar) hooks_.bossBar(false, 0.0f);
            if (e.boss) {                                                // NPCBunnyBoss::animationFinished: 'death' -> deactivateObject + grupo spawnSBT
                if (e.indicator) e.indicator->setVisible(false);
                if (hooks_.bossBar) hooks_.bossBar(false, 0.0f);
                if (hooks_.groupMode) hooks_.groupMode("spawnSBT", 0);
            }
            if (!e.npc->callTriggerID.empty() && e.npc->callTriggerID != "0" && hooks_.callGroup) {      // NPC::callTriggerID: grupo al morir
                if (hooks_.log) hooks_.log("llama al grupo de muerte '" + e.npc->callTriggerID + "'");
                hooks_.callGroup(e.npc->callTriggerID);
            }
        }
    }
}

void EnemyManager::step(Enemy& e, float dt, const Vec2& pp, const Box& pb) {
    e.stateT += dt / 60.0f;
    e.t += dt;
    if (e.contactCd > 0) e.contactCd -= dt;
    if (e.st == Enemy::Dying) { e.play("death"); if (!e.flying) { e.vx = 0; } else { e.vy -= 0.3f * dt; e.pos.y += e.vy * dt; } return; }
    if (e.st == Enemy::Spawning) {
        if (e.spawnWait > 0) { e.spawnWait -= dt / 60.0f; e.node->setVisible(false); return; }
        e.node->setVisible(true);
        e.play("spawn");
        if (e.stateT > e.animLength("spawn")) { e.st = Enemy::Patrol; e.stateT = 0; }
        return;
    }
    if (!e.spawnCalled) {                                                       // NPC::runFirstSpawn: llama a su spawnCallTriggerID la primera vez que aparece
        e.spawnCalled = true;
        const std::string& g = e.npc->spawnCallTriggerID;
        if (!g.empty() && g != "0" && hooks_.callGroup) { if (hooks_.log) hooks_.log("NPC " + e.def.name + ": llama al grupo de aparicion '" + g + "'"); hooks_.callGroup(g); }
    }
    if (e.brainOn) { stepBrain(e, dt); return; }
    if (e.npc->cinematic || e.def.aiType == "Cinematic") { e.play(e.animDef("idle") ? "idle" : (e.animDef("walk") ? "walk" : e.anim)); e.vx = 0; return; }   // cinematico sin ordenes: queda quieto
    if (e.bk) stepBK(e, dt, pp, pb); else if (e.boss) stepBoss(e, dt, pp, pb); else if (e.flying) stepBat(e, dt, pp, pb);
    else if (e.kind == Enemy::KBouncer) stepBouncer(e, dt, pp, pb);
    else if (e.kind == Enemy::KCharger || e.kind == Enemy::KBomber) stepCharger(e, dt, pp, pb);
    else if (e.kind == Enemy::KFlamer) stepFlamer(e, dt, pp, pb);
    else if (e.kind == Enemy::KJumper) stepJumper(e, dt, pp, pb);
    else stepMelee(e, dt, pp, pb);
}

// NPCMelee (Skeleton...): patrulla; cada 20 fotogramas mira si el jugador esta a < aggroRange en X y < 50 en Y; persigue y
// cada 10 fotogramas, si esta a < swingWidth, ataca (anim 'attack', golpe tras swingDelay en la caja adyacente delante).
void EnemyManager::stepMelee(Enemy& e, float dt, const Vec2& pp, const Box& pb) {
    const float w = e.def.width, h = e.def.height;
    auto groundAhead = [&](float dir) {
        const Vec2 probe(e.pos.x + dir * (w * 0.5f + 4.0f), e.pos.y);
        return world_->groundedProbe(probe, 4.0f, h, 14.0f, nullptr);
    };
    const float dir = e.facingRight ? 1.0f : -1.0f;
    bool moving = false;
    if (e.kind == Enemy::KHopper) contactHurt(e, pb);                          // NPCHopper (SBT): sin ataque propio, danya al contacto (suposicion: danio de la definicion)
    switch (e.st) {
        case Enemy::Hurt:
            if (e.stateT > 0.3f) { e.st = e.aware ? Enemy::Chase : Enemy::Patrol; e.stateT = 0; }
            break;
        case Enemy::Attack: {
            e.vx = 0;
            e.play("attack");
            if (e.caster) {                                                      // NPCCaster::executeAttack: tras attackDelay lanza el proyectil
                if (!e.hitDone && e.stateT >= e.def.attackDelay) {
                    e.hitDone = true;
                    const float d = e.facingRight ? 1.0f : -1.0f;
                    if (hooks_.fireProjectile && !e.def.bType.empty())
                        hooks_.fireProjectile(e.def.bType, e.pos + Vec2(e.def.projectileOffset.x * d, e.def.projectileOffset.y), Vec2(d * e.def.bSpeed, 0), e.def.bDur, e.def.bScale, static_cast<int>(e.def.damage));
                }
            } else if (!e.hitDone && e.stateT >= e.def.swingDelay) {
                e.hitDone = true;
                const Box self = boxOf(e.pos, w, h);
                const float x0 = e.facingRight ? self.r : self.l - e.def.swingWidth;
                const Box hitBox = {x0, self.b, x0 + e.def.swingWidth, self.b + std::max(e.def.swingHeight, h)};
                if (hits(hitBox, pb) && hooks_.damagePlayer) hooks_.damagePlayer(e.pos, e.def.kickBack, static_cast<int>(e.def.damage));
            }
            if (e.stateT >= e.animLength("attack")) {
                e.st = e.def.attackCooldown > 0 ? Enemy::Cooldown : Enemy::Chase; e.stateT = 0; e.hitDone = false;
            }
            break;
        }
        case Enemy::Cooldown:
            e.vx = 0; e.play("walk");
            if (e.stateT >= e.def.attackCooldown) { e.st = Enemy::Chase; e.stateT = 0; }
            break;
        case Enemy::Patrol:
        case Enemy::Chase: {
            e.checkT += dt;
            if (e.st == Enemy::Patrol) {
                if (e.checkT >= 20.0f) {                                           // NPCGlobalState: playerCheckInterval 20
                    e.checkT = 0;
                    if (!e.def.ignorePlayer && std::fabs(pp.x - e.pos.x) < e.def.aggro && std::fabs(pp.y - e.pos.y) < 50.0f) { e.aware = true; e.st = Enemy::Chase; e.stateT = 0; }
                }
                if (!groundAhead(dir)) e.facingRight = !e.facingRight;             // NPCPatrolState: sin suelo delante -> dar la vuelta
                else if (e.npc->patrolDistance != 0 && std::fabs(e.pos.x - e.home.x) > e.npc->patrolDistance)
                    e.facingRight = e.home.x > e.pos.x;                            // demasiado lejos del origen: volver
            } else {
                if (e.checkT >= 10.0f) {                                           // NPCMelee::runCustomChaseBehaviour (cada 10)
                    e.checkT = 0;
                    e.facingRight = pp.x > e.pos.x;                                // facePlayer
                    if (std::fabs(pp.x - e.pos.x) < (e.caster ? e.attackDist : e.def.swingWidth)) { e.st = Enemy::Attack; e.stateT = 0; e.hitDone = false; break; }
                    if (std::fabs(pp.x - e.pos.x) > e.def.aggro * 2.5f) { e.aware = false; e.st = Enemy::Patrol; e.stateT = 0; break; }   // (suposicion)
                }
                if (!groundAhead(e.facingRight ? 1.0f : -1.0f)) { e.vx = 0; e.play("walk"); break; }     // NPCChaseState: sin suelo -> abortChase
            }
            e.vx = (e.facingRight ? 1.0f : -1.0f) * e.def.speed;
            moving = true;
            e.play("walk");
            break;
        }
        default: break;
    }
    (void)moving;
    // ---- fisica (igual que el jugador: caida vy -= 0.3/fotograma, terminal -7)
    if (e.st != Enemy::Attack && e.st != Enemy::Cooldown) {
        if (e.st == Enemy::Hurt) e.vx *= 0.9f;
        const MoveResult rx = world_->moveX(e.pos, w, h, e.vx * dt);
        if (rx.hitLeft || rx.hitRight) { if (e.st == Enemy::Patrol) e.facingRight = !e.facingRight; e.vx = 0; }
    }
    e.vy = std::max(-7.0f, e.vy - 0.3f * dt);
    const MoveResult ry = world_->moveY(e.pos, w, h, e.vy * dt, e.onGround && e.vy <= 0);
    if (ry.landed && e.vy <= 0) { e.vy = 0; e.onGround = true; }
    else if (!ry.landed && e.onGround && !world_->groundedProbe(e.pos, w, h, 2.5f, nullptr)) e.onGround = false;
}

// ---------------------------------------------------------------------------------------------------------------------
// NPCBunnyBoss (BB, Level003). Reconstruido de NPCBunnyBoss::* / NPCBBGlobalState / NPCBBAttackState (ver docs/DEV_NOTES.md, Milestone 8, análisis del binario).
//   - vida 180; dos zonas de golpe: VIENTRE (100x150 en pos+(-20,-60), 15 de vida propia, solo melee) y CABEZA (50x120 en pos+(0,60),
//     solo proyectiles, x10 de danio, la luz roja/azul decide el elemento que la daña). El vientre se desactiva al llegar a 0.
//   - ciclo: ataca (75 % golpe en columna con aviso, 25 % escupitajo; cada ataque espera 4 s +-50 %) -> vientre a 0 -> aturdido con la
//     cabeza expuesta 10 s y plataformas de hielo -> 3 impactos en la cabeza = fase 2 (6 s escupiendo + esbirros) -> vuelve a atacar.
//   - golpe: columna de 150 de ancho x 400 de alto sobre la ultima posicion conocida del jugador (se muestreaba cada 0.5 s), 1.2 s tras avisar.
//   - al morir: grupo BBlock desactivado (paredes de la arena), temblor, animacion 'death', grupos spawnSBT y callTriggerID.
// NO reproducido: el escupitajo hace dano a traves de los bloques 'trap' BBA1/BBA2/BBA3 (aun no existen), asi que ahora solo se
// activan/desactivan sus grupos. Retardos no recuperados del binario (marcados "supuesto"): reset del hielo 2 s, duracion del grupo de escupitajo 2 s.
// ---------------------------------------------------------------------------------------------------------------------
Box EnemyManager::bossTummyBox(const Enemy& e) const { return boxOf(e.pos + Vec2(-20, -60), 100, 150); }
Box EnemyManager::bossHeadBox(const Enemy& e) const { return boxOf(e.pos + Vec2(0, 60), 50, 120); }

static float rand01() { return static_cast<float>(std::rand()) / (static_cast<float>(RAND_MAX) + 1.0f); }

void EnemyManager::bossActivateTummy(Enemy& e) { e.tummyHealth = 15; e.tummyActive = true; }
void EnemyManager::bossDeactivateTummy(Enemy& e) { e.tummyActive = false; }

void EnemyManager::bossActivateHead(Enemy& e) {
    e.headActive = true; e.headHits = 0; e.headT = 10.0f;               // CCDelayTime 10 s -> deactivateHead, activateTummy, wakeBB
    if (hooks_.groupMode) { hooks_.groupMode("icePlat", 0); hooks_.groupMode("hintArrow", 0); }
    if (hooks_.log) hooks_.log("jefe: cabeza expuesta (10 s)");
}

void EnemyManager::bossDeactivateHead(Enemy& e) {
    e.headT = -1; e.headActive = false;
    if (hooks_.groupMode) { hooks_.groupMode("icePlat", 1); hooks_.groupMode("arrowIce", 1); }
    e.iceResetT = 2.0f;                                                  // retardo no recuperado: suposicion
}

void EnemyManager::bossHideIndicator(Enemy& e) {
    e.indT = -1;
    if (e.indicator) e.indicator->setVisible(false);
}

// NPCBunnyBoss::sleepBB: aturdido (dazystart -> dazylooped), luz al azar
void EnemyManager::bossSleep(Enemy& e) {
    e.hitT = e.spitT = e.cdT = -1; e.readyToAttack = false;
    e.bs = Enemy::BDazed; e.stateT = 0; e.anim = "dazystart"; e.animT = 0;
    bossHideIndicator(e);
    e.bbLight = rand01() < 0.5f ? 0 : 1;
    if (hooks_.log) hooks_.log(std::string("jefe: luz ") + (e.bbLight ? "AZUL (inmune al Hielo: dana el Fuego)" : "ROJA (inmune al Fuego: dana el Hielo)"));
}

void EnemyManager::bossRunCooldown(Enemy& e) {
    if (e.readyToAttack) return;
    const float base = e.activeAttack == 0 ? 0.0f : 2.0f * e.def.attackCooldown;                   // el escupitajo no espera
    e.cdT = base + base * ((rand01() * 2.0f - 1.0f) * 0.5f);
    if (e.cdT <= 0.0f) { e.readyToAttack = true; e.cdT = -1; }
}

void EnemyManager::bossAttackFinished(Enemy& e) {
    e.bs = Enemy::BIdle; e.stateT = 0;
    bossRunCooldown(e);
}

void EnemyManager::bossWake(Enemy& e) {
    e.activeAttack = 1;
    e.bs = Enemy::BIdle; e.stateT = 0; e.anim = "idle"; e.animT = 0;
    bossRunCooldown(e);
}

void EnemyManager::bossPhaseTwo(Enemy& e) {
    e.phaseTwo = true; e.waitForSpit = false;
    e.bs = Enemy::BP2Start; e.stateT = 0; e.anim = "dazytospit"; e.animT = 0;
    e.adsT = 1.0f + rand01();                                            // spawnAdds tras 1..2 s
    e.endP2T = 6.0f;                                                     // endPhaseTwo tras 6 s
    if (hooks_.log) hooks_.log("jefe: fase 2 (escupe y llama esbirros)");
}

void EnemyManager::bossSpawnAdds(Enemy& e) {
    if (e.health >= 0x83) return;                                        // solo con la vida por debajo de 131
    const float u = rand01();
    const char* g = u < 0.33f ? "BBSpawn01" : (u < 0.66f ? "BBSpawn02" : "BBSpawn03");
    resetGroup(g);
    if (hooks_.groupMode) hooks_.groupMode(g, 0);
    if (hooks_.log) hooks_.log(std::string("jefe: esbirros ") + g);
}

void EnemyManager::bossStartMelee(Enemy& e) {
    e.readyToAttack = false;
    const float dx = e.lastPlayerPos.x - e.pos.x;                        // initiateMeleeAttack: umbrales -280 / -140
    e.attackN = dx < -280.0f ? 1 : (dx < -140.0f ? 2 : 3);
    e.activeAttack = e.attackN;
    e.bs = Enemy::BMelee; e.stateT = 0; e.hitDone = false;
    e.anim = "attack" + std::to_string(e.attackN); e.animT = 0;
    // showIndicatorAtPos: en el suelo del jefe (base de su caja + 3), sobre la ultima posicion conocida del jugador
    e.indicatorPos = Vec2(e.lastPlayerPos.x, e.pos.y - e.def.height * 0.5f + 3.0f);
    if (e.indicator) { e.indicator->setPosition(Vec2(e.indicatorPos.x, e.indicatorPos.y + 4.0f)); e.indicator->setOpacity(0); e.indicator->setVisible(true); }
    e.indT = 0; e.hitT = 1.2f;                                           // checkForHit 1.2 s despues
    if (hooks_.log) hooks_.log("jefe: ataque " + std::to_string(e.attackN) + " (dx=" + std::to_string(static_cast<int>(dx)) + ")");
}

void EnemyManager::bossStartSpit(Enemy& e) {
    e.readyToAttack = false; e.activeAttack = 0;
    e.bs = e.phaseTwo ? Enemy::BP2Spit : Enemy::BSpit; e.stateT = 0;
    e.anim = e.phaseTwo ? "dazyspit" : "attackspit"; e.animT = 0;
    e.spitT = 0.6f;                                                      // activateSpitball tras 0.6 s
    if (hooks_.log) hooks_.log(std::string("jefe: escupitajo") + (e.phaseTwo ? " (fase 2)" : ""));
}

// DummyHitRect::takeDamage:... -> NPCBunnyBoss::takeDamageFromPart:::::::. part 0 = vientre, 1 = cabeza. Devuelve 1 si cuenta.
int EnemyManager::bossPartDamage(Enemy& e, int part, int damage, int type) {
    const bool head = part != 0;
    const int imm = head ? e.bbLight : e.def.immunity;                  // la cabeza usa la luz: 1 azul (inmune a Hielo), 0 roja (inmune a Fuego)
    if (imm == 1 && (type | 2) == 3) return 0;
    if (imm == 0 && (type | 2) == 2) return 0;
    if (head && type >= 2 && type < 4) return 0;                         // la cabeza no recibe melee
    if (!head && type < 2) return 0;                                     // el vientre no recibe proyectiles
    if (head) damage *= 10;
    e.health -= damage;
    if (e.health < 1) {
        e.health = 0;
        e.tummyActive = e.headActive = false; e.headT = -1; e.hitT = e.spitT = e.cdT = e.adsT = e.endP2T = -1; e.readyToAttack = false;
        bossHideIndicator(e);
        e.st = Enemy::Dying; e.stateT = 0;
        if (hooks_.groupMode) { hooks_.groupMode("icePlat", 1); hooks_.groupMode("arrowIce", 1); hooks_.groupMode("BBlock", 1); }
        if (hooks_.shake) hooks_.shake(0.8f, 4.0f);
        if (hooks_.bossBar) hooks_.bossBar(true, 0.0f);
        if (hooks_.log) hooks_.log("jefe BB derrotado");
        return 1;
    }
    if (!head) {
        e.tummyHealth -= damage;
        if (e.tummyHealth <= 0 && e.tummyActive) { bossDeactivateTummy(e); bossActivateHead(e); bossSleep(e); }
    } else {
        e.headHits += 1;
        if (e.headHits >= 3) { bossDeactivateHead(e); bossPhaseTwo(e); }
    }
    if (hooks_.bossBar) hooks_.bossBar(true, static_cast<float>(e.health) / 180.0f);
    e.node->runAction(Sequence::create(TintTo::create(0.05f, 255, 120, 120), TintTo::create(0.15f, 255, 255, 255), nullptr));
    if (hooks_.log) hooks_.log(std::string("jefe: golpe en ") + (head ? "la cabeza" : "el vientre") + ", vida " + std::to_string(e.health) +
                               ", vientre " + std::to_string(e.tummyHealth) + ", cabeza " + std::to_string(e.headHits) + "/3");
    return 1;
}

// Devuelve 0 = no hay zona en 'rect', 1 = recibio el danio, 2 = rechazado (la cabeza absorbe), 3 = rechazado por el vientre (rebota)
int EnemyManager::bossHit(Enemy& e, const Box& rect, int damage, int type, bool melee) {
    int result = 0;
    if (e.tummyActive && hits(rect, bossTummyBox(e))) {
        result = bossPartDamage(e, 0, damage, type) ? 1 : (melee ? 2 : 3);
        if (!melee) return result;
    }
    if (e.st != Enemy::Dying && e.headActive && hits(rect, bossHeadBox(e))) {
        const int r = bossPartDamage(e, 1, damage, type) ? 1 : 2;
        if (result == 0 || r == 1) result = r;
    }
    return result;
}

void EnemyManager::stepBoss(Enemy& e, float dt, const Vec2& pp, const Box& pb) {
    const float ds = dt / 60.0f;
    e.facingRight = false;                                               // el arte mira a la izquierda; el jefe no se voltea
    if (!e.firstActivate) {
        e.play("idle");
        if (std::fabs(pp.x - e.pos.x) < 700.0f && std::fabs(pp.y - e.pos.y) < 400.0f) {      // activacion al acercarse (el original: por seccion)
            e.firstActivate = true; e.tummyActive = true; e.activeAttack = 99; e.lastPlayerPos = pp;
            bossRunCooldown(e);
            if (hooks_.bossBar) hooks_.bossBar(true, 1.0f);
            if (hooks_.log) hooks_.log("jefe BB activado (vida 180)");
            // debug.fl.boss: fuerza una fase para probarla sin repetir toda la pelea (head = cabeza expuesta, phase2 = fase 2, low = poca vida)
            char dp[PROP_VALUE_MAX] = {0};
            if (fl::dbgProp("debug.fl.boss", dp) > 0) {
                if (!std::strncmp(dp, "head", 4)) {
                    bossDeactivateTummy(e); bossActivateHead(e); bossSleep(e);
                    if (dp[4] == 'R' || dp[4] == 'B') { e.bbLight = dp[4] == 'B' ? 1 : 0; if (hooks_.log) hooks_.log(std::string("jefe: luz forzada ") + (e.bbLight ? "AZUL" : "ROJA")); }
                }
                else if (!std::strcmp(dp, "phase2")) { e.health = 120; bossPhaseTwo(e); }
                else if (!std::strcmp(dp, "low")) { e.health = 8; if (hooks_.bossBar) hooks_.bossBar(true, 8.0f / 180.0f); }
            }
        }
        return;
    }
    e.playerPosT += ds;
    if (e.playerPosT > 0.5f) { e.lastPlayerPos = pp; e.playerPosT = 0; }          // NPCBunnyBoss::update: lastLoggedPlayerPosition cada 0.5 s
    auto tick = [&](float& t) -> bool { if (t < 0) return false; t -= ds; if (t <= 0) { t = -1; return true; } return false; };
    auto done = [&](const char* n) { return e.anim == n && e.animT >= e.animLength(n) - 1e-3f; };
    if (tick(e.cdT)) e.readyToAttack = true;
    if (e.headActive && tick(e.headT)) { bossDeactivateHead(e); bossActivateTummy(e); bossWake(e); }
    if (tick(e.iceResetT) && hooks_.resetGroup) { hooks_.resetGroup("icePlat"); hooks_.resetGroup("arrowIce"); hooks_.resetGroup("hintArrow"); }
    if (tick(e.adsT)) bossSpawnAdds(e);
    if (tick(e.endP2T)) {                                                // endPhaseTwo
        e.readyToAttack = false; e.phaseTwo = false;
        if (e.bs == Enemy::BP2Spit) e.waitForSpit = true;
        else if (e.bs == Enemy::BP2Start) { e.bs = Enemy::BP2End; e.anim = "dazyspittoidle"; e.animT = 0; }
    }
    if (tick(e.spitT)) {                                                 // activateSpitball: alterna BBA1/BBA2; 20 % BBA3
        const int sw = e.projSwitch;
        e.projSwitch = sw == 0 ? 1 : 0;
        e.spitGroup = rand01() < 0.2f ? "BBA3" : (sw == 0 ? "BBA1" : "BBA2");
        if (hooks_.groupMode) hooks_.groupMode(e.spitGroup, 0);
        e.spitOffT = 2.0f;                                               // duracion no recuperada: suposicion (bDur de los traps = 2)
    }
    if (tick(e.spitOffT) && hooks_.groupMode) hooks_.groupMode(e.spitGroup, 1);
    if (e.indT >= 0 && e.indicator) {                                    // el indicador aparece en 0.5 s
        e.indT += ds;
        e.indicator->setOpacity(static_cast<GLubyte>(std::min(255.0f, e.indT / 0.5f * 255.0f)));
    }
    if (tick(e.hitT)) {                                                  // NPCBunnyBoss::checkForHit: columna 150 x 400 sobre el indicador
        const Box col = {e.indicatorPos.x - 75.0f, e.indicatorPos.y, e.indicatorPos.x + 75.0f, e.indicatorPos.y + 400.0f};
        const bool got = hits(col, pb);
        if (got && hooks_.damagePlayer) hooks_.damagePlayer(e.pos, Vec2(e.attackN == 3 ? 20.0f : 5.0f, 10.0f), static_cast<int>(e.def.damage));
        if ((got || e.attackN <= 2) && hooks_.shake) hooks_.shake(0.3f, 6.0f);
        if (hooks_.groupMode) hooks_.groupMode(rand01() < 0.5f ? "BBHit02" : "BBHit01", 0);
        if (e.indicator) e.indicator->setVisible(false);
        if (hooks_.log) hooks_.log(std::string("jefe: golpe en columna ") + (got ? "ACIERTA" : "falla"));
    }
    switch (e.bs) {
        case Enemy::BIdle:
            e.play("idle");
            if (e.readyToAttack) {                                       // NPCBBAttackState::enter: round(2u) == 0 -> escupitajo (25 %), si no golpe
                if (static_cast<int>(std::floor(2.0f * rand01() + 0.5f)) == 0 || e.phaseTwo) bossStartSpit(e); else bossStartMelee(e);
            }
            break;
        case Enemy::BMelee:
            if (e.animT >= e.animLength(e.anim)) bossAttackFinished(e);
            break;
        case Enemy::BSpit:
            if (e.animT >= e.animLength("attackspit")) bossAttackFinished(e);
            break;
        case Enemy::BDazed:
            if (e.anim == "dazystart" && done("dazystart")) { e.anim = "dazylooped"; e.animT = 0; }
            break;
        case Enemy::BP2Start:
            if (done("dazytospit")) { e.anim = "dazyspit"; e.animT = 0; }
            else if (done("dazyspit")) { e.readyToAttack = true; bossStartSpit(e); }
            break;
        case Enemy::BP2Spit:
            if (done("dazyspit")) {
                if (e.waitForSpit) { e.waitForSpit = false; e.bs = Enemy::BP2End; e.anim = "dazyspittoidle"; e.animT = 0; }
                else { e.readyToAttack = true; bossStartSpit(e); }
            }
            break;
        case Enemy::BP2End:
            if (done("dazyspittoidle")) { e.activeAttack = 1; bossAttackFinished(e); bossActivateTummy(e); bossWake(e); }
            break;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// NPCKnightChampion (BK, Level004 y Level005). Reconstruido de NPCKnightChampion::* / NPCChargeState (ver docs/DEV_NOTES.md, Milestone 8, análisis del binario).
//   - vida 50 (barra de jefe); siempre inmune a distancia salvo cansado; el fisico (tipo 5) no le hace nada.
//   - persigue despacio (speed 0.8). Cada 10 fotogramas, si esta listo: lejos (>= swingWidth 160) y a < 500 -> 20 % cadena; cerca ->
//     martillazo ('attackBig', golpe a 1.36 s, 160x200 delante, danio 2); tras 2 martillazos seguidos hace cadena; tras 2 cadenas, martillazo;
//     si no, 30 % cadena. Cadena: 'attackChain' y lanza una bola de pinchos hasta min(400, distancia) + [100,200] que vuelve (danio 1, empuje 4,4).
//   - cada 10 puntos de danio recibido (dmgPerPhase): se enfurece ('angry' 1 s, invulnerable, temblor) -> 'angryToRun' -> CARGA a velocidad
//     chaseSpeed 4 hacia delante hasta chocar con una pared o quedarse sin suelo -> 'runToTired' -> CANSADO 4 s (vulnerable a melee Y a
//     proyectiles; el danio de este tramo no cuenta para la fase) -> 'tiredToNormal' -> vuelve a perseguir con la cuenta a 0.
// Suposiciones mias: danio por contacto al cargar (2, cada 1.5 s), reaccion del jugador al estar lejos; el sprite de la cadena es un estiramiento
// de 'chain001.png' (el original usa FLChain, no decompilado).
// ---------------------------------------------------------------------------------------------------------------------
void EnemyManager::bkFinishChain(Enemy& e) {
    e.chainOn = false;
    if (e.chainTip) { e.chainTip->removeFromParent(); e.chainTip = nullptr; }
    if (e.chainLink) { e.chainLink->removeFromParent(); e.chainLink = nullptr; }
}

void EnemyManager::bkAttackFinished(Enemy& e) {                         // NPCMelee: attackFinished -> resetAttack (attackCooldown 0)
    e.ks = Enemy::KWalk; e.stateT = 0; e.readyToAttack = true; e.hitDone = false;
}

void EnemyManager::bkTookDamage(Enemy& e, int dmg) {                    // NPCKnightChampion::tookDamage:
    if (e.health <= 0 || !e.countDamage) return;
    e.damageTaken += dmg;
    if (e.damageTaken < static_cast<int>(e.def.dmgPerPhase)) return;
    bkFinishChain(e);
    e.vx = 0;
    e.ks = Enemy::KAngry; e.stateT = 0; e.anim = "angry"; e.animT = 0;
    e.def.immuneToRanged = true; e.def.immuneToMelee = true; e.countDamage = false;
    e.angryT = 1.0f;                                                     // CCDelayTime 1 s -> beginChargeAttack
    if (hooks_.shake) hooks_.shake(1.0f, 5.0f);
    if (hooks_.log) hooks_.log("BK: enfurecido (fase completada), invulnerable");
}

void EnemyManager::bkFireChain(Enemy& e, const Vec2& pp) {              // NPCKnightChampion::fireChain
    const float dir = e.facingRight ? 1.0f : -1.0f;
    const float dx = std::fabs(pp.x - e.pos.x);
    const float r = 100.0f + rand01() * 100.0f;
    const float dist = std::min(400.0f, dx) + r;
    e.chainFrom = e.pos + Vec2(dir * 40.0f, -14.0f);
    e.chainTo = e.chainFrom + Vec2(dir * dist, 0);
    e.chainDur = std::max(0.3f, 2.0f * dist / (r + 400.0f));
    e.chainT = 0; e.chainOn = true; e.chainHit = false; e.chainPos = e.chainFrom;
    e.chainTip = Sprite::createWithSpriteFrameName("spikeBall_001.png");
    e.chainLink = Sprite::createWithSpriteFrameName("chain001.png");
    if (e.chainTip) parent_->addChild(e.chainTip, 6);
    if (e.chainLink) { e.chainLink->setAnchorPoint(Vec2(0, 0.5f)); parent_->addChild(e.chainLink, 5); }
    e.ks = Enemy::KChain; e.stateT = 0;
    if (hooks_.log) hooks_.log("BK: cadena lanzada (alcance " + std::to_string(static_cast<int>(dist)) + ")");
}

void EnemyManager::stepBK(Enemy& e, float dt, const Vec2& pp, const Box& pb) {
    const float ds = dt / 60.0f;
    const float w = e.def.width, h = e.def.height;
    const float dirF = e.facingRight ? 1.0f : -1.0f;
    auto done = [&](const char* n) { return e.anim == n && e.animT >= e.animLength(n) - 1e-3f; };
    if (!e.firstActivate) {
        e.play("idle");
        if (std::fabs(pp.x - e.pos.x) < 700.0f && std::fabs(pp.y - e.pos.y) < 400.0f) {          // NPCKnightChampion::activateObject: barra de jefe
            e.firstActivate = true; e.aware = true;
            if (hooks_.bossBar) hooks_.bossBar(true, static_cast<float>(e.health) / std::max(1, e.maxHealth));
            if (hooks_.log) hooks_.log("jefe BK activado (vida " + std::to_string(e.health) + ")");
            char dp[PROP_VALUE_MAX] = {0};                                                            // debug.fl.boss low: poca vida para probar la muerte
            if (fl::dbgProp("debug.fl.boss", dp) > 0 && !std::strcmp(dp, "low")) { e.health = 6; if (hooks_.bossBar) hooks_.bossBar(true, 6.0f / std::max(1, e.maxHealth)); }
        }
        return;
    }
    e.bkLogT += dt;
    if (e.bkLogT >= 90.0f) { e.bkLogT = 0; if (hooks_.log) hooks_.log("BK estado=" + std::to_string(static_cast<int>(e.ks)) + " pos=(" + std::to_string(static_cast<int>(e.pos.x)) + "," + std::to_string(static_cast<int>(e.pos.y)) + ") vida=" + std::to_string(e.health) + " anim=" + e.anim); }
    e.vx = 0;
    switch (e.ks) {
        case Enemy::KWalk: {
            const float dx = pp.x - e.pos.x;
            e.checkT += dt;
            if (e.checkT >= 10.0f) {                                                              // NPCKnightChampion::runCustomChaseBehaviour (cada 10)
                e.checkT = 0;
                if (e.readyToAttack) {
                    const float ad = std::fabs(dx);
                    if (ad >= e.def.swingWidth) {
                        if (ad < 500.0f && rand01() > 0.8f) { e.facingRight = dx > 0; e.hammers = 0; ++e.chains; e.readyToAttack = false; e.ks = Enemy::KChainWind; e.stateT = 0; e.anim = "attackChain"; e.animT = 0; break; }
                    } else {
                        e.facingRight = dx > 0;
                        bool chain;
                        if (e.hammers >= 2) chain = true;
                        else if (e.chains < 2) chain = rand01() <= 0.3f;
                        else chain = false;
                        e.readyToAttack = false; e.hitDone = false;
                        if (chain) { e.hammers = 0; ++e.chains; e.ks = Enemy::KChainWind; e.stateT = 0; e.anim = "attackChain"; e.animT = 0; }
                        else { ++e.hammers; e.chains = 0; e.ks = Enemy::KSwing; e.stateT = 0; e.anim = "attackBig"; e.animT = 0; }
                        break;
                    }
                }
                if (std::fabs(dx) > 6.0f) e.facingRight = dx > 0;                                  // persigue mirando al jugador
            }
            if (e.aware && std::fabs(dx) > 40.0f) { e.vx = (e.facingRight ? 1.0f : -1.0f) * e.def.speed; e.play("walk"); }
            else e.play("idle");
            break;
        }
        case Enemy::KSwing:
            e.play("attackBig");
            if (!e.hitDone && e.stateT >= e.def.swingDelay) {                                      // NPCKnightChampion::checkForHit
                e.hitDone = true;
                const Box self = boxOf(e.pos, w, h);
                const float x0 = e.facingRight ? self.r : self.l - e.def.swingWidth;
                const Box hitBox = {x0, self.b, x0 + e.def.swingWidth, self.b + e.def.swingHeight};
                if (hits(hitBox, pb) && hooks_.damagePlayer) hooks_.damagePlayer(e.pos, e.def.kickBack, static_cast<int>(e.def.damage));
                if (hooks_.shake) hooks_.shake(0.2f, 4.0f);
                if (hooks_.log) hooks_.log(std::string("BK: martillazo ") + (hits(hitBox, pb) ? "ACIERTA" : "falla"));
            }
            if (e.animT >= e.animLength("attackBig")) bkAttackFinished(e);
            break;
        case Enemy::KChainWind:
            e.play("attackChain");
            if (done("attackChain")) bkFireChain(e, pp);                                           // animationFinished(attackChain) -> fireChain
            break;
        case Enemy::KChain: {
            e.play("attackChain");
            e.chainT += ds;
            const float half = e.chainDur * 0.5f;
            Vec2 p;
            if (e.chainT < half) { const float u = e.chainT / half; p = e.chainFrom + (e.chainTo - e.chainFrom) * (1.0f - (1.0f - u) * (1.0f - u)); }   // ida: ease-out
            else { const float u = std::min(1.0f, (e.chainT - half) / half); p = e.chainTo + (e.chainFrom - e.chainTo) * (u * u); }                 // vuelta: ease-in
            e.chainPos = p;
            const Vec2 start = e.pos + Vec2(dirF * 40.0f, -14.0f);
            if (e.chainTip) e.chainTip->setPosition(p);
            if (e.chainLink) {
                const Vec2 d = p - start;
                e.chainLink->setPosition(start);
                e.chainLink->setRotation(-CC_RADIANS_TO_DEGREES(std::atan2(d.y, d.x)));
                const float tw = std::max(1.0f, e.chainLink->getContentSize().width);
                e.chainLink->setScaleX(d.length() / tw);
            }
            if (!e.chainHit && hits({p.x - 11, p.y - 11, p.x + 11, p.y + 11}, pb)) {               // el proyectil 'ChainTip' (tipo 5) danya al jugador: empuje 4,4
                e.chainHit = true;
                if (hooks_.damagePlayer) hooks_.damagePlayer(p, Vec2(4.0f, 4.0f), 1);
                if (hooks_.log) hooks_.log("BK: la cadena ACIERTA");
                e.chainT = std::max(e.chainT, half);                                              // vuelve de inmediato
            }
            if (e.chainT >= e.chainDur) { bkFinishChain(e); e.ks = Enemy::KChainBack; e.stateT = 0; e.anim = "chainReturn"; e.animT = 0; }
            break;
        }
        case Enemy::KChainBack:
            e.play("chainReturn");
            if (done("chainReturn")) bkAttackFinished(e);
            break;
        case Enemy::KAngry:
            e.play("angry");
            if (e.angryT > 0) { e.angryT -= ds; if (e.angryT <= 0) { e.angryT = -1; e.facingRight = pp.x > e.pos.x; e.ks = Enemy::KAngryRun; e.stateT = 0; e.anim = "angryToRun"; e.animT = 0; } }
            break;
        case Enemy::KAngryRun:
            e.play("angryToRun");
            if (done("angryToRun")) { e.ks = Enemy::KCharge; e.stateT = 0; e.anim = "run"; e.animT = 0; }       // charge(): run a chaseSpeed
            break;
        case Enemy::KCharge: {
            e.play("run");
            e.vx = dirF * e.def.chaseSpeed;
            const bool ground = world_->groundedProbe(Vec2(e.pos.x + dirF * (w * 0.5f + 4.0f), e.pos.y), 4.0f, h, 14.0f, nullptr);
            if (e.contactCd > 0) e.contactCd -= dt;
            if (e.contactCd <= 0 && hits(boxOf(e.pos, w, h), pb) && hooks_.damagePlayer) { hooks_.damagePlayer(e.pos, e.def.kickBack, static_cast<int>(e.def.damage)); e.contactCd = 90.0f; }   // suposicion
            const MoveResult rx = world_->moveX(e.pos, w, h, e.vx * dt);
            e.vx = 0;
            if (rx.hitLeft || rx.hitRight || !ground) {                                            // NPCChargeState::execute: pared o sin suelo -> roadIsBlocked -> tired
                e.def.immuneToRanged = false; e.def.immuneToMelee = false;                         // cansado: vulnerable a todo
                e.ks = Enemy::KRunTired; e.stateT = 0; e.anim = "runToTired"; e.animT = 0;
                if (hooks_.log) hooks_.log("BK: choca / sin suelo, queda CANSADO (vulnerable a melee y proyectiles)");
            }
            break;
        }
        case Enemy::KRunTired:
            e.play("runToTired");
            if (done("runToTired")) { e.ks = Enemy::KTired; e.stateT = 0; e.anim = "tired"; e.animT = 0; e.tiredT = 4.0f; }
            break;
        case Enemy::KTired:
            e.play("tired");
            if (e.tiredT > 0) { e.tiredT -= ds; if (e.tiredT <= 0) { e.tiredT = -1; e.ks = Enemy::KTiredNormal; e.stateT = 0; e.anim = "tiredToNormal"; e.animT = 0; } }
            break;
        case Enemy::KTiredNormal:
            e.play("tiredToNormal");
            if (done("tiredToNormal")) {                                                           // wakeUp
                e.ks = Enemy::KWalk; e.stateT = 0; e.def.immuneToRanged = true; e.damageTaken = 0; e.countDamage = true; e.readyToAttack = true; e.checkT = 0;
                if (hooks_.log) hooks_.log("BK: se recupera, vuelve a perseguir");
            }
            break;
    }
    // fisica (misma que el resto de NPC): movimiento lateral y gravedad
    if (e.ks == Enemy::KWalk && e.vx != 0.0f) {
        const bool ground = world_->groundedProbe(Vec2(e.pos.x + dirF * (w * 0.5f + 4.0f), e.pos.y), 4.0f, h, 14.0f, nullptr);
        if (ground) world_->moveX(e.pos, w, h, e.vx * dt);
    }
    e.vy = std::max(-7.0f, e.vy - 0.3f * dt);
    const MoveResult ry = world_->moveY(e.pos, w, h, e.vy * dt, e.onGround && e.vy <= 0);
    if (ry.landed && e.vy <= 0) { e.vy = 0; e.onGround = true; }
    else if (!ry.landed && e.onGround && !world_->groundedProbe(e.pos, w, h, 2.5f, nullptr)) e.onGround = false;
}

// ---------------------------------------------------------------------------------------------------------------------
// Hito 11 (ver docs/DEV_NOTES.md, Milestone 11, análisis del binario): NPCHopper (SBT), NPCBouncer, NPCCharger, NPCBomber, NPCFlamer y NPCJumper (StoneFish).
// Todo el movimiento usa las mismas unidades que el resto (puntos y fotogramas de 60 FPS).
// ---------------------------------------------------------------------------------------------------------------------
bool EnemyManager::contactHurt(Enemy& e, const Box& pb) {
    if (e.contactCd > 0 || !hits(boxOf(e.pos, e.def.width, e.def.height), pb) || !hooks_.damagePlayer) return false;
    hooks_.damagePlayer(e.pos, e.def.kickBack, static_cast<int>(e.def.damage));
    e.contactCd = 90.0f;                                                     // suposicion (el original no deja ver el tiempo de gracia)
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Comandos de IA (hito 12). TriggerAICommand::activateTrigger: para cada NPC del grupo objetivo: purgeBrain, queueCommand de cada comando
// del grupo y activateBrain (brainOverride + NPCCommanderState). NPCCommanderState::execute: cada fotograma ejecuta AIBrain::runNextCommand
// si hay comandos; Idle y Goto cambian de estado y al terminar vuelven al comandante; Dialog/RunAnimation/SpawnGroup no esperan.
// Sin comandos: brainOverride NO y vuelve al estado anterior (un cinematico queda en idle).
// ---------------------------------------------------------------------------------------------------------------------
int EnemyManager::runCommands(const std::string& targetGroup, const std::vector<AiCmd>& cmds) {
    int n = 0;
    if (targetGroup.empty() || targetGroup == "0") return 0;
    for (auto& up : enemies_) {
        Enemy& e = *up;
        if (!e.npc->inGroup(targetGroup) || e.st == Enemy::Dead || e.st == Enemy::Dying) continue;
        e.brain.assign(cmds.begin(), cmds.end());                              // purgeBrain + queueCommand
        e.brainOn = true; e.cmdMode = 0; e.cmdT = 0;                          // activateBrain
        ++n;
    }
    return n;
}

void EnemyManager::stepBrain(Enemy& e, float dt) {
    const float ds = dt / 60.0f;
    e.vx = 0;
    if (e.cmdMode == 1) {                                                      // NPCIdleState con idleTimer = duracion
        e.play(e.animDef("idle") ? "idle" : e.anim);
        e.cmdT -= ds;
        if (e.cmdT <= 0) e.cmdMode = 0;
        return;
    }
    if (e.cmdMode == 2) {                                                      // NPCGotoState::execute: se gira hacia el punto y avanza speed por fotograma (solo en X)
        const float dx = e.cmdTarget.x - e.pos.x;
        e.facingRight = dx > 0;
        e.play("walk");
        float step = e.def.speed * dt * (dx > 0 ? 1.0f : -1.0f);
        if (std::fabs(dx) < std::fabs(step)) step = dx;
        e.pos.x += step;
        if (std::fabs(e.cmdTarget.x - e.pos.x) < 1.0f) e.cmdMode = 0;         // revertToPreviousState
        return;
    }
    if (e.brain.empty()) {                                                     // sin comandos: brainOverride NO, vuelve a su estado
        e.brainOn = false;
        if (hooks_.log) hooks_.log("NPC " + e.def.name + ": cerebro sin comandos, vuelve a su estado");
        return;
    }
    const AiCmd c = e.brain.front(); e.brain.pop_front();
    switch (c.type) {
        case AiCmd::Idle:
            e.cmdMode = 1; e.cmdT = c.duration;
            if (hooks_.log) hooks_.log("NPC " + e.def.name + ": comando Idle " + std::to_string(c.duration) + " s");
            break;
        case AiCmd::Goto:
            e.cmdMode = 2; e.cmdTarget = c.target;
            if (hooks_.log) hooks_.log("NPC " + e.def.name + ": comando Goto (" + std::to_string(static_cast<int>(c.target.x)) + ")");
            break;
        case AiCmd::RunAnimation:
            e.anim.clear(); e.play(c.name);                                    // resetAnimState + runAnimation:
            if (hooks_.log) hooks_.log("NPC " + e.def.name + ": comando animacion '" + c.name + "'");
            break;
        case AiCmd::ResetAnim: e.anim.clear(); break;
        case AiCmd::Deactivate:                                                // setSleeping:YES + deactivateObject
            if (hooks_.log) hooks_.log("NPC " + e.def.name + ": comando Deactivate (desaparece)");
            e.brain.clear(); e.brainOn = false; e.st = Enemy::Dormant; e.node->setVisible(false); e.hidden = true;
            break;
        case AiCmd::Dialog:
            if (hooks_.showDialog) hooks_.showDialog(c.name, c.duration);
            break;
        case AiCmd::SpawnGroup:                                                // activateGroupID:Activate:Wake:...
            if (hooks_.callGroup) hooks_.callGroup(c.name);
            break;
        case AiCmd::PowerOffBrain:                                             // ejecuta el siguiente y apaga el cerebro
            e.brain.clear(); e.brainOn = false;
            break;
        case AiCmd::PlaySound:
            if (hooks_.playSound) hooks_.playSound(c.name, c.volume);
            if (hooks_.log) hooks_.log("NPC " + e.def.name + ": comando PlaySound '" + c.name + "'");
            break;
        default: break;
    }
}

// NPCBouncer: rebota sin parar. 'bounce' (aterriza) -> liftOff: yVelocity aleatoria 4..6, anim 'up' -> al caer 'down'.
// Al aterrizar frena en X; al despegar avanza hacia donde mira (persiguiendo, hacia el jugador). No mira el suelo (groundExists: siempre YES).
void EnemyManager::stepBouncer(Enemy& e, float dt, const Vec2& pp, const Box& pb) {
    const float w = e.def.width, h = e.def.height;
    if (e.st == Enemy::Hurt) e.st = Enemy::Patrol;
    e.checkT += dt;
    if (e.checkT >= 20.0f) {                                                 // NPCGlobalState: cada 20 fotogramas
        e.checkT = 0;
        if (!e.aware && !e.def.ignorePlayer && std::fabs(pp.x - e.pos.x) < e.def.aggro && std::fabs(pp.y - e.pos.y) < 50.0f) e.aware = true;
        else if (e.aware && std::fabs(pp.x - e.pos.x) > e.def.aggro * 2.5f) e.aware = false;      // (suposicion, como los Melee)
    }
    e.bncT += dt / 60.0f;
    if (e.onGround) {
        if (e.anim != "bounce") { e.play("bounce"); e.bncT = 0; e.vx = 0; }
        if (e.bncT >= std::max(0.05f, e.animLength("bounce"))) {             // animationFinished(bounce) -> liftOff
            e.play("up"); e.bncT = 0;
            e.vy = 4.0f + 2.0f * rnd01(); e.onGround = false;
            if (e.aware) e.facingRight = pp.x > e.pos.x;
            e.vx = (e.facingRight ? 1.0f : -1.0f) * (e.aware ? e.def.chaseSpeed : e.def.speed);
        }
    } else if (e.vy < 0 && e.anim != "down") e.play("down");                 // beganFalling
    if (e.vx != 0.0f) {
        const MoveResult rx = world_->moveX(e.pos, w, h, e.vx * dt);
        if (rx.hitLeft || rx.hitRight) { e.facingRight = !e.facingRight; e.vx = 0; e.aware = false; }     // hitLeft/hitRight: abortChase y dar la vuelta
    }
    e.vy = std::max(-7.0f, e.vy - 0.3f * dt);
    const MoveResult ry = world_->moveY(e.pos, w, h, e.vy * dt, e.onGround && e.vy <= 0);
    if (ry.landed && e.vy <= 0) { e.vy = 0; if (!e.onGround) { e.onGround = true; e.vx = 0; } }
    else if (!ry.landed && e.onGround && !world_->groundedProbe(e.pos, w, h, 2.5f, nullptr)) e.onGround = false;
    if (e.pos.y < e.home.y - 1500.0f) { e.pos = e.home; e.vy = 0; e.onGround = false; }                // cayo al vacio: vuelve a su sitio (suposicion)
    contactHurt(e, pb);                                                      // es un peligro (setMyType 4): danya al tocarlo
}

// NPCCharger / NPCBomber: patrulla; al ver al jugador (aggro, |dy| < 50) se da la vuelta hacia el y CARGA (anim 'run', chaseSpeed).
// NPCChargeState: solo se detiene al topar con una pared (en carga groundExists siempre es YES) -> roadIsBlocked: idle 2 s y vuelve a patrullar.
// Cada 5 fotogramas, si ya ha pasado al jugador y esta a > 50, se detiene con probabilidad creciente (0.1 + 0.01 por comprobacion).
// Bomber: al tocar al jugador, al morir o al recibir danio fisico explota (detonateBomb).
void EnemyManager::stepCharger(Enemy& e, float dt, const Vec2& pp, const Box& pb) {
    const float w = e.def.width, h = e.def.height;
    const bool bomb = e.kind == Enemy::KBomber;
    if (e.st == Enemy::Hurt) e.st = Enemy::Patrol;
    const float dirF = e.facingRight ? 1.0f : -1.0f;
    auto groundAhead = [&](float d) { return world_->groundedProbe(Vec2(e.pos.x + d * (w * 0.5f + 4.0f), e.pos.y), 4.0f, h, 14.0f, nullptr); };
    switch (e.ch) {
        case 0:
            e.play("walk");
            e.checkT += dt;
            if (e.checkT >= 20.0f) {
                e.checkT = 0;
                if (!e.def.ignorePlayer && std::fabs(pp.x - e.pos.x) < e.def.aggro && std::fabs(pp.y - e.pos.y) < 50.0f) {       // reactToPlayer
                    e.facingRight = pp.x > e.pos.x; e.ch = 1; e.aware = true; e.chanceMod = 0; e.checkVal = 0; e.play("run");
                    e.vx = (e.facingRight ? 1.0f : -1.0f) * e.def.chaseSpeed;
                    if (hooks_.log) hooks_.log(std::string(bomb ? "Bomber" : "Charger") + " " + e.def.name + ": carga");
                    break;
                }
            }
            if (!groundAhead(dirF)) e.facingRight = !e.facingRight;
            else if (e.npc->patrolDistance != 0 && std::fabs(e.pos.x - e.home.x) > e.npc->patrolDistance) e.facingRight = e.home.x > e.pos.x;
            e.vx = (e.facingRight ? 1.0f : -1.0f) * e.def.speed;
            break;
        case 1:
            e.play("run");
            e.vx = dirF * e.def.chaseSpeed;
            e.checkVal += dt;
            if (e.checkVal >= 5.0f) {                                         // NPCCharger::runCustomChargeBehaviour:
                e.checkVal = 0;
                const bool passed = e.facingRight ? e.pos.x > pp.x : e.pos.x < pp.x;
                if (passed && e.pos.distance(pp) > 50.0f) {
                    if (0.9f - e.chanceMod < rnd01()) { e.chanceMod = 0; e.ch = 2; e.chT = 0; e.vx = 0; e.hitDone = false; e.play("idle"); }   // roadIsBlocked
                    else e.chanceMod += 0.01f;
                }
            }
            break;
        default:
            e.vx = 0; e.play("idle");
            e.chT += dt / 60.0f;
            if (e.chT >= 2.0f) { e.ch = 0; e.checkT = 0; if (e.hitDone) { e.facingRight = !e.facingRight; e.hitDone = false; } }    // restoreFromCharge -> patrulla
            break;
    }
    if (e.ch != 2) {
        const MoveResult rx = world_->moveX(e.pos, w, h, e.vx * dt);
        if (rx.hitLeft || rx.hitRight) {
            if (e.ch == 1) { e.ch = 2; e.chT = 0; e.vx = 0; e.hitDone = true; e.play("idle"); if (hooks_.log) hooks_.log(e.def.name + ": choca con una pared, se detiene 2 s"); }
            else e.facingRight = !e.facingRight;
        }
    }
    e.vy = std::max(-7.0f, e.vy - 0.3f * dt);
    const MoveResult ry = world_->moveY(e.pos, w, h, e.vy * dt, e.onGround && e.vy <= 0);
    if (ry.landed && e.vy <= 0) { e.vy = 0; e.onGround = true; }
    else if (!ry.landed && e.onGround && !world_->groundedProbe(e.pos, w, h, 2.5f, nullptr)) e.onGround = false;
    if (e.pos.y < e.home.y - 1500.0f) { e.pos = e.home; e.vy = 0; e.ch = 0; }
    if (bomb) { if (hits(boxOf(e.pos, w, h), pb)) detonateBomb(e, pp); }   // NPCBomber::handleActorCollision:
    else contactHurt(e, pb);
}

// NPCBomber::detonateBomb: si el jugador esta a <= blastRadius (100 por defecto) recibe 1 de danio (tipo 6: nada lo ignora) y sale despedido
// (12, 12); el Bomber muere. Efecto: anillo que se expande + fireExplosion.plist.
void EnemyManager::detonateBomb(Enemy& e, const Vec2& pp) {
    if (e.bombDone) return;
    e.bombDone = true;
    const float r = e.def.blastRadius;
    const float d = pp.distance(e.pos);
    if (hooks_.log) hooks_.log("Bomber " + e.def.name + " explota (distancia al jugador " + std::to_string(static_cast<int>(d)) + ", radio " + std::to_string(static_cast<int>(r)) + ")");
    if (d <= r && hooks_.damagePlayer) hooks_.damagePlayer(e.pos, Vec2(12.0f, 12.0f), 1);
    if (auto ps = createParticle("fireExplosion.plist")) {
        ps->setPositionType(ParticleSystem::PositionType::RELATIVE);
        ps->setPosition(e.pos);
        ps->setAutoRemoveOnFinish(true);
        parent_->addChild(ps, 6);
    }
    auto ring = DrawNode::create();                                           // CCCircleAlert::circleWaveWithStartR:EndR:Duration:
    ring->drawCircle(Vec2::ZERO, 20.0f, 0.0f, 32, false, Color4F(1.0f, 0.55f, 0.2f, 1.0f));
    ring->setPosition(e.pos);
    parent_->addChild(ring, 6);
    ring->runAction(Sequence::create(ScaleTo::create(0.3f, (r + 20.0f) / 20.0f), RemoveSelf::create(), nullptr));
    if (!e.dropDone && e.npc->drop.valid && hooks_.drop) { e.dropDone = true; hooks_.drop(e.npc->drop, e.pos); }
    e.st = Enemy::Dying; e.stateT = 10.0f; e.vx = 0; e.vy = 0;                // NPCDeath + deactivateObject: desaparece de inmediato
    e.node->setVisible(false);
    e.hidden = true;
}

// NPCFlamer: patrulla/persigue como un Melee; con readyToAttack y el jugador a < 150 en X (comprobado cada 10 fotogramas) se para y mira al
// jugador: 'toFire' -> llama (bloque tipo 6, danio 1, tipo = su elemento; 2..4 s) -> 'fromFire' -> (attackCooldown) -> listo otra vez.
// La llama es FireTrap_r/_b_looped girada 90 grados, escala (0.8, 1.2), en pos + (103 * direccion, -8).
void EnemyManager::flameOff(Enemy& e) {
    if (e.flame) e.flame->setVisible(false);
    if (e.flameFx) e.flameFx->stopSystem();
}

void EnemyManager::stepFlamer(Enemy& e, float dt, const Vec2& pp, const Box& pb) {
    const float w = e.def.width, h = e.def.height;
    if (e.fl == 0) {
        if (e.st == Enemy::Chase && e.readyToAttack && e.flCounter > 10.0f) {
            e.flCounter = 0;
            if (std::fabs(pp.x - e.pos.x) < 150.0f) {                          // runCustomChaseBehaviour: facePlayer + fireFlamer
                e.facingRight = pp.x > e.pos.x; e.fl = 1; e.flT = 0; e.readyToAttack = false; e.vx = 0; e.play("toFire");
            }
        } else e.flCounter += dt;
        if (e.fl == 0) { stepMelee(e, dt, pp, pb); return; }
    }
    const float dirF = e.facingRight ? 1.0f : -1.0f;
    e.flT += dt / 60.0f;
    e.vx = 0;
    switch (e.fl) {
        case 1:
            e.play("toFire");
            if (e.flT >= e.animLength("toFire")) {                             // animationFinished(toFire) -> executeFire
                e.fl = 2; e.flT = 0; e.flDur = 2.0f + 2.0f * rnd01(); e.play("fire");
                if (e.flame) e.flame->setVisible(true);
                if (e.flameFx) {
                    if (e.flameFx->getEmitterMode() == ParticleSystem::Mode::GRAVITY) e.flameFx->setAngle(e.facingRight ? 0.0f : 180.0f);
                    e.flameFx->resetSystem();
                }
                if (hooks_.log) hooks_.log("Flamer " + e.def.name + ": lanza llama " + std::to_string(e.flDur) + " s");
            }
            break;
        case 2: {
            e.play("fire");
            const Vec2 c = e.pos + Vec2(103.0f * dirF, -8.0f);
            if (e.flame) {
                char nm[64];
                snprintf(nm, sizeof nm, "%s_looped_%03d.png", e.def.immunity == 0 ? "FireTrap_r" : "FireTrap_b", 1 + static_cast<int>(e.flT / 0.05f) % 7);
                if (auto fr = SpriteFrameCache::getInstance()->getSpriteFrameByName(nm)) e.flame->setSpriteFrame(fr);
                e.flame->setPosition(c);
                e.flame->setRotation(e.facingRight ? 90.0f : -90.0f);
            }
            if (e.flameFx) e.flameFx->setPosition(e.pos + Vec2(40.0f * dirF, -8.0f));
            const Box fb = boxOf(c, 178.0f * 1.2f, 23.0f * 0.8f);              // largo x grueso del bloque girado
            if (hits(fb, pb)) {
                const int type = e.def.immunity == 0 ? 0 : 1;                  // el bloque usa dmgType = inmunidad del Flamer
                if (hooks_.damagePlayerTyped) hooks_.damagePlayerTyped(c, Vec2(4.0f, 4.0f), 1, type);
                else if (hooks_.damagePlayer) hooks_.damagePlayer(c, Vec2(4.0f, 4.0f), 1);
            }
            if (e.flT >= e.flDur) { flameOff(e); e.fl = 3; e.flT = 0; e.play("fromFire"); }       // fireFinished
            break;
        }
        case 3:
            e.play("fromFire");
            if (e.flT >= e.animLength("fromFire")) {                           // attackFinished
                if (e.def.attackCooldown > 0) { e.fl = 4; e.flT = 0; e.play("walk"); }
                else { e.fl = 0; e.readyToAttack = true; e.flCounter = 0; }
            }
            break;
        default:
            e.play("walk");
            if (e.flT >= e.def.attackCooldown) { e.fl = 0; e.readyToAttack = true; e.flCounter = 0; }
            break;
    }
    e.vy = std::max(-7.0f, e.vy - 0.3f * dt);
    const MoveResult ry = world_->moveY(e.pos, w, h, e.vy * dt, e.onGround && e.vy <= 0);
    if (ry.landed && e.vy <= 0) { e.vy = 0; e.onGround = true; }
    else if (!ry.landed && e.onGround && !world_->groundedProbe(e.pos, w, h, 2.5f, nullptr)) e.onGround = false;
}

// NPCJumper (StoneFish): invisible, espera jumpDelay + [0,1) * jumpDelayVar, reaparece en spawn + [-1,1] * patrolDistance y salta con
// la velocidad jumpForce (+ variacion), cae con gravedad * gravityMod hasta 50 puntos bajo su origen y vuelve a esperar. Rota segun su velocidad.
void EnemyManager::stepJumper(Enemy& e, float dt, const Vec2& pp, const Box& pb) {
    (void)pp;
    const NpcDef& n = *e.npc;
    if (!e.jumping) {
        e.jWait -= dt / 60.0f;
        e.hidden = true; e.node->setVisible(false);
        if (e.jWait > 0) return;
        e.hidden = false; e.node->setVisible(true);                           // performJump
        float vx = (rnd01() * 2.0f - 1.0f) * n.jumpForceVar.x + n.jumpForce.x;
        vx = vx <= 0 ? std::min(vx, -n.jumpForceXMin) : std::max(vx, n.jumpForceXMin);
        e.vx = vx; e.vy = rnd01() * n.jumpForceVar.y + n.jumpForce.y;
        e.jGrav = n.gravityMod + rnd01() * n.gravityModVar;
        e.jumping = true; e.contactCd = 0;
        if (hooks_.log) hooks_.log("Jumper " + e.def.name + ": salta (vy " + std::to_string(e.vy) + ", gravedad x" + std::to_string(e.jGrav) + ")");
    }
    e.play(e.animDef("idle") ? "idle" : e.anim);
    if (e.vy > -7.0f) e.vy -= 0.3f * e.jGrav * dt;                            // NPCJumperJumpState::execute
    if (std::fabs(e.vx) > 0.01f) e.vx *= std::pow(0.99f, dt);
    e.pos += Vec2(e.vx, e.vy) * dt;
    e.rotDeg = -CC_RADIANS_TO_DEGREES(std::atan2(e.vy, e.vx));
    if (e.pos.y < e.home.y - 50.0f) {                                         // startJumpDelay
        e.jumping = false; e.hidden = true; e.node->setVisible(false);
        e.pos = Vec2(e.home.x + (rnd01() * 2.0f - 1.0f) * n.patrolDistance, e.home.y);
        e.jWait = n.jumpDelay + rnd01() * n.jumpDelayVar;
        e.vx = e.vy = 0;
        return;
    }
    contactHurt(e, pb);
}

// NPCFlying/NPCBat: vuela de un lado a otro de su zona; si el jugador esta a < aggroRange lo persigue (hasta
// maxChaseDistance de su origen); al tocarlo le hace danio y se retira un momento.
void EnemyManager::stepBat(Enemy& e, float dt, const Vec2& pp, const Box& pb) {
    const float w = e.def.width, h = e.def.height;
    e.play("fly");
    Vec2 target;
    float speed = e.def.speed;
    const float dxp = pp.x - e.pos.x, dyp = pp.y - e.pos.y;
    const float dHome = e.pos.distance(e.home);
    if (e.st == Enemy::Hurt) {                                                      // tras golpear: se retira un instante
        target = e.home + Vec2(0, e.npc->patrolDistanceY);
        speed = e.def.chaseSpeed;
        if (e.stateT > 1.5f) { e.st = Enemy::Patrol; e.stateT = 0; e.aware = false; }
    } else if (e.aware) {
        target = pp;
        speed = e.def.chaseSpeed;
        if (dHome > e.npc->maxChaseDistance || (std::fabs(dxp) > e.def.aggro * 2.5f)) { e.aware = false; e.st = Enemy::Patrol; }
    } else {
        // patrulla: va y viene en X dentro de patrolDistance y se mece en Y
        const float ph = e.t * 0.02f;
        target = Vec2(e.home.x + std::sin(ph) * e.npc->patrolDistance, e.home.y + std::sin(ph * 1.7f) * e.npc->patrolDistanceY * 0.5f);
        e.checkT += dt;
        if (e.checkT >= 20.0f) {
            e.checkT = 0;
            if (std::fabs(dxp) < e.def.aggro && std::fabs(dyp) < e.def.aggro) { e.aware = true; e.st = Enemy::Chase; e.stateT = 0; }
        }
    }
    Vec2 d = target - e.pos;
    const float len = d.length();
    if (len > 0.5f) {
        d = d / len * std::min(speed * dt, len);
        e.pos += d;
        if (std::fabs(d.x) > 0.05f) e.facingRight = d.x > 0;
    }
    // contacto con el jugador
    if (e.st != Enemy::Hurt && e.contactCd <= 0 && hits(boxOf(e.pos, w, h), pb) && hooks_.damagePlayer) {
        hooks_.damagePlayer(e.pos, e.def.kickBack, static_cast<int>(e.def.damage));
        e.contactCd = 90.0f; e.st = Enemy::Hurt; e.stateT = 0;
    }
}

}  // namespace fl


