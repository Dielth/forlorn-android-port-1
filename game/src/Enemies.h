// Enemigos: definiciones (data/enemyDefinitions.plist), animacion por piezas ("PA") y cuadro a cuadro ("FBF"), y la IA
// reconstruida del binario para los tipos 'Melee' (Skeleton) y 'Bat' (NPCFlying). Ver docs/DEV_NOTES.md, «Enemies and combat (milestone 6)» y «Milestone 6 - Enemies and combat, first slice», que detalla lo aproximado (p. ej. el vuelo del Bat).
// Unidades: puntos y "fotogramas de 60 FPS" (dtFrames = min(5, dt*60)), igual que el jugador.
#pragma once

#include "Collision.h"
#include "LevelData.h"
#include "cocos2d.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace fl {

struct EnemyAnim { float delay = 0.08f; bool loop = false, parts = false; int frames = 1; std::vector<int> seq; std::string frameName; };

struct EnemyDef {
    std::string name, aiType, sheet, animDesc, texture, deathEffect, spawnEffect;
    float width = 40, height = 40, speed = 1, chaseSpeed = 1, aggro = 200, health = 1, damage = 1;
    float swingWidth = 0, swingHeight = 0, swingDelay = 0.4f, attackCooldown = 0;
    float patrolDistance = 80, maxChaseDistance = 500;
    cocos2d::Vec2 kickBack;
    bool usePA = false, useFBF = false, reactToDamage = false;
    // PlayLayer::getDamageTypeFromString: Fire 0, Frost 1, Magic 4, cualquier otro 5 (= sin inmunidad)
    int immunity = 5;
    // NPCCaster (FireImp, FrostImp, BOS): lanza un proyectil 'bType' (kProjFire_Dot...) con velocidad bSpeed, vida bDur, escala bScale
    float attackDelay = 0.8f, attackDistance = 300, bSpeed = 4, bDur = 2, bScale = 1;
    std::string bType;
    cocos2d::Vec2 projectileOffset;
    float dmgPerPhase = 10;                // NPCKnightChampion: danio que debe recibir por fase
    bool immuneToRanged = false, immuneToMelee = false;
    bool ignorePlayer = false;             // NPC::setIgnorePlayer: nunca reacciona al jugador (SBT2)
    float blastRadius = 100;               // NPCBomber: radio de la explosion (0 -> 100)
    std::map<std::string, EnemyAnim> anims;
};

// Piezas de un fotograma de animacion por piezas (AnimDesc.animationContainer)
struct PartDef { int tag = 0; std::string tex; cocos2d::Vec2 pos, scale{1, 1}; float rot = 0; bool flipX = false, flipY = false; int z = 0; };
struct PartFrame { std::vector<PartDef> parts; };

class EnemyManager {
public:
    EnemyManager();
    ~EnemyManager();      // fuera de linea: Enemy es un tipo incompleto aqui
    struct Hooks {
        std::function<void(const cocos2d::Vec2& from, const cocos2d::Vec2& kick, int damage)> damagePlayer;   // el enemigo golpea al jugador
        std::function<void(const std::string&)> log;
        std::function<void(const cocos2d::Vec2& from, const cocos2d::Vec2& kick, int damage, int type)> damagePlayerTyped;   // danio con tipo (llama del Flamer: Fuego/Hielo)
        std::function<void(const std::string&)> callGroup;     // llamar a un grupo (muerte del jefe, esbirros...)
        std::function<void(const std::string& textGroup, float duration)> showDialog;   // AICommandDialog
        std::function<void(const DropDef&, const cocos2d::Vec2& pos)> drop;             // NPC::NPCDeath -> ItemDropper::spawnItemsAtPosition:
        std::function<void(const std::string& name, float volume)> playSound;           // AICommandPlaySound (AIBrain::runPlaySoundCommand:)
        std::function<void(const std::string&, int)> groupMode;  // PlayLayer::activateGroupID:Activate:...: modo 0 activar, 1 desactivar
        std::function<void(const std::string&)> resetGroup;    // PlayLayer::resetGroup: (plataformas de hielo del jefe)
        std::function<void(float, float)> shake;               // PlayLayer::shakeCamera::: (duracion, intensidad)
        std::function<void(bool, float)> bossBar;
        std::function<void(const std::string& name, const cocos2d::Vec2& pos, const cocos2d::Vec2& vel, float life, float scale, int damage)> fireProjectile;   // proyectil hostil (NPCCaster::executeAttack)              // ControlLayer::showBossHealthBar / updateBossHealthBar: / hideBossHealthBar
    };
    // customZLayer (PlayLayer::createNPC): mundo y mapa capa -> ultimo indice de lote para colocar ciertos NPC (la bruja, en B2) detras del frente de su tienda
    void setLayerZ(cocos2d::Node* world, const std::map<std::string, int>* z) { zWorld_ = world; layerZ_ = z; }
    void build(const LevelDef& level, cocos2d::Node* parent, const CollisionWorld* world, const Hooks& hooks);
    void update(float dtFrames, const cocos2d::Vec2& playerPos, const Box& playerBox, const Box& view);
    // Golpe cuerpo a cuerpo del jugador (tipo 2 Fuego / 3 Hielo): danio a los enemigos cuya caja corta 'rect'. Devuelve cuantos lo recibieron.
    int hit(const Box& rect, int damage, int dirX, int type = 3, const cocos2d::Vec2& knock = cocos2d::Vec2(2.0f, 2.0f), float slow = 1.0f);    // knock: retroceso (x, y) del golpe (PlayLayer::swingAttack: propellActor)
    // Proyectil (tipo 0 Fuego / 1 Hielo) que ocupa 'rect'. 0 = nadie, 1 = danio recibido, 2 = rechazado, 3 = rechazado e inmune a distancia.
    int hitRanged(const Box& rect, int damage, int type, const cocos2d::Vec2& from);
    void resetGroup(const std::string& group);                // PlayLayer::resetGroup: (esbirros del jefe)
    void reset(const LevelDef& level);                        // NPC::resetObject de todos: vuelven a su sitio, con toda la salud y sin orden alguna
    // TriggerAICommand: a cada NPC vivo del grupo le vacia el cerebro, le encola los comandos y lo activa. Devuelve cuantos NPC.
    int runCommands(const std::string& targetGroup, const std::vector<AiCmd>& cmds);
    // Player::lookForEnemy / PlayLayer::willHitEnemy: hay algun enemigo vivo cuya caja corta 'rect'
    bool willHit(const Box& rect) const;
    void groupCall(const std::string& group, int mode);       // activar (0) / desactivar (1) enemigos de un grupo
    int count() const { return static_cast<int>(enemies_.size()); }
    int aliveCount() const;
    int activeCount() const;
    int skippedTypes() const { return skipped_; }

private:
    cocos2d::Node* zWorld_ = nullptr;
    const std::map<std::string, int>* layerZ_ = nullptr;
    cocos2d::Vec2 swingKnock_{2.0f, 2.0f};
    struct Enemy;
    void step(Enemy& e, float dt, const cocos2d::Vec2& pp, const Box& pb);
    void stepMelee(Enemy& e, float dt, const cocos2d::Vec2& pp, const Box& pb);
    void stepBat(Enemy& e, float dt, const cocos2d::Vec2& pp, const Box& pb);
    // ---- hito 11: Hopper (SBT), Bouncer, Charger, Bomber, Flamer, Jumper (StoneFish)
    void stepBouncer(Enemy& e, float dt, const cocos2d::Vec2& pp, const Box& pb);
    void stepCharger(Enemy& e, float dt, const cocos2d::Vec2& pp, const Box& pb);
    void stepFlamer(Enemy& e, float dt, const cocos2d::Vec2& pp, const Box& pb);
    void stepJumper(Enemy& e, float dt, const cocos2d::Vec2& pp, const Box& pb);
    void detonateBomb(Enemy& e, const cocos2d::Vec2& pp);
    void flameOff(Enemy& e);
    void stepBrain(Enemy& e, float dt);                                // NPCCommanderState / NPCGotoState / AIBrain::runNextCommand
    bool contactHurt(Enemy& e, const Box& pb);
    void stepBoss(Enemy& e, float dt, const cocos2d::Vec2& pp, const Box& pb);
    // ---- jefe BK (NPCKnightChampion)
    void stepBK(Enemy& e, float dt, const cocos2d::Vec2& pp, const Box& pb);
    void bkTookDamage(Enemy& e, int dmg);
    void bkFireChain(Enemy& e, const cocos2d::Vec2& pp);
    void bkFinishChain(Enemy& e);
    void bkAttackFinished(Enemy& e);
    // ---- jefe BB (NPCBunnyBoss)
    int applyDamage(Enemy& e, int damage, int type, bool melee, int dirX);           // NPC::takeDamage:...
    int bossHit(Enemy& e, const Box& rect, int damage, int type, bool melee);        // DummyHitRect::takeDamage -> NPCBunnyBoss::takeDamageFromPart:
    int bossPartDamage(Enemy& e, int part, int damage, int type);
    void bossActivateTummy(Enemy& e);
    void bossDeactivateTummy(Enemy& e);
    void bossActivateHead(Enemy& e);
    void bossDeactivateHead(Enemy& e);
    void bossSleep(Enemy& e);
    void bossWake(Enemy& e);
    void bossPhaseTwo(Enemy& e);
    void bossSpawnAdds(Enemy& e);
    void bossRunCooldown(Enemy& e);
    void bossAttackFinished(Enemy& e);
    void bossStartMelee(Enemy& e);
    void bossStartSpit(Enemy& e);
    void bossHideIndicator(Enemy& e);
    Box bossTummyBox(const Enemy& e) const;
    Box bossHeadBox(const Enemy& e) const;
    cocos2d::Node* parent_ = nullptr;
    cocos2d::Vec2 playerPos_;
    const CollisionWorld* world_ = nullptr;
    Hooks hooks_;
    std::vector<std::unique_ptr<Enemy>> enemies_;
    int skipped_ = 0;
};

}  // namespace fl
