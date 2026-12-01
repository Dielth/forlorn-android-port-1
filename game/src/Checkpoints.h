// Puntos de control (BlockCheckpoint / GameManager::passedCheckpoint:), reconstruidos del binario (ver docs/DEV_NOTES.md, «Milestone 16: checkpoints»).
// VERIFICADO: al tocar el bloque por primera vez el jugador pasa a reaparecer en (x, y - alto/2 + altoJugador/2 + 5) del bloque con la postura que tenia
// (Player::setSpawnPosition: / setLastStance:), el bloque llama a su grupo (callGroupID) una sola vez, anima 5 piedras, muestra el texto "Checkpoint" (goldFont),
// un rayo de luz y dos particulas (shineMedium, checkpointSparkle), y el punto se guarda (kLastCheckpoint = p_uID) para reanudar el nivel en el ultimo.
// INFERIDO / APROXIMADO: posicion y recorrido de las piedras (leidos de las constantes de BlockCheckpoint::setupStones; el significado de cada una se supone), tamano y
// capa del rayo, duracion de los fundidos del texto, y que "Reiniciar" de la pausa borra el punto guardado.
// NO incluido: el reinicio de enemigos y objetos al morir (resetObject / skipReset): el mundo no se reinicia al reaparecer.
#pragma once

#include "Collision.h"
#include "LevelData.h"
#include "cocos2d.h"

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace fl {

class CheckpointSystem {
public:
    struct Hooks {
        std::function<cocos2d::Sprite*(const BlockDef*)> spriteOf;
        std::function<cocos2d::Size(const BlockDef&)> frameSize;                 // tamano del bloque en el mundo (textura x escala)
        std::function<void(const cocos2d::Vec2& spawn, const std::string& uid)> activated;
        std::function<void(const std::string& group)> callGroup;
        std::function<void(const std::string&)> log;
    };
    // actionLayer: capa del mundo donde se dibujan el texto y el rayo
    void build(const LevelDef& level, cocos2d::Node* actionLayer, const std::string& levelName, const Hooks& hooks, float playerHeight);
    void update(float dtSec, const Box& playerBox, bool fireStance);
    int count() const { return static_cast<int>(cps_.size()); }
    int activatedCount() const;

    // Punto guardado de un nivel (UserDefault "fl_cp_<nivel>" = "uid;fuego;uid1,uid2,..."): posicion de reaparicion y postura, o false si no hay
    static bool savedStart(const LevelDef& level, const std::string& levelName, const std::function<cocos2d::Size(const BlockDef&)>& frameSize, float playerHeight,
                           cocos2d::Vec2* pos, bool* fire);
    static void clearSaved(const std::string& levelName);
    static cocos2d::Vec2 spawnFor(const BlockDef& b, const cocos2d::Size& sz, float playerHeight);

private:
    struct Stone { cocos2d::Sprite *off = nullptr, *lit = nullptr; float rise = 0, dur = 1, rate = 1, hover = 5; };
    struct Cp {
        const BlockDef* def = nullptr;
        cocos2d::Sprite* sprite = nullptr;
        Box box{0, 0, 0, 0};
        bool active = false, firstCall = false;
        Stone stones[5];
        cocos2d::Sprite* godray = nullptr;
        cocos2d::ParticleSystemQuad *shine = nullptr, *sparkle = nullptr;
    };
    void activate(Cp& c, bool fire, bool restored);
    void save(const std::string& lastUid, bool fire) const;
    std::vector<Cp> cps_;
    std::set<std::string> done_;
    Hooks hooks_;
    cocos2d::Node* layer_ = nullptr;
    std::string level_;
    float playerH_ = 80.0f;
};

}  // namespace fl
