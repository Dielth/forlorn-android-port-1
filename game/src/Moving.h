// Plataformas moviles ('moving', MovingBlock/BlockWithAction) y 'BlockSpring'. Reconstruido de PlayLayer::generateBlockAction: y
// PlayLayer::createAction::::::: cada checkpoint es [retardo] + MoveBy(duracion, posicion relativa) con suavizado, y puede llamar a un
// grupo al empezar; actionType "repeat" repite la secuencia, "once" la ejecuta una vez y cualquier otro valor va y vuelve (secuencia +
// secuencia invertida). Sin checkpoints: un unico MoveBy(duration, target). 'delay' del bloque = retardo antes de empezar.
// Un bloque 'spawnedByTrigger' no empieza hasta que lo activa una llamada de grupo (callType 0).
#pragma once

#include "Collision.h"
#include "LevelData.h"
#include "cocos2d.h"

#include <functional>
#include <string>
#include <vector>

namespace fl {

class Player;

class MovingBlocks {
public:
    // spriteOf: sprite que se dibuja para ese bloque (puede ser nulo); frameSize: tamano de colision (como CollisionWorld::build)
    void build(const LevelDef& level, CollisionWorld* world,
               const std::function<cocos2d::Sprite*(const BlockDef*)>& spriteOf,
               const std::function<cocos2d::Size(const BlockDef&)>& frameSize,
               const std::function<void(const std::string&)>& callGroup);
    // Bloques enganchados a una plataforma ('lockedTo' = 'ID' del padre; BaseGameEntity::addToConnectedChildren:/updateChildren): su posicion = la original +
    // el desplazamiento del padre. Decorados (dibujo), solidos (caja de colision) y cerraduras (extra) siguen al padre; los de dano/trampas/interruptores no.
    void attachChildren(const LevelDef& level, const std::function<cocos2d::Sprite*(const BlockDef*)>& spriteOf,
                        const std::function<void(const BlockDef*, const cocos2d::Vec2&)>& extra);
    // Avanza las plataformas dtSec segundos; si el jugador esta encima, se mueve con ellas.
    void update(float dtSec, Player& player, const Box& view);
    void groupCall(const std::string& group, int mode);
    void resetAll();                                // al reaparecer: todas vuelven a su posicion y estado iniciales (MovingBlock::resetObject -> fullReset)
    void resetGroup(const std::string& group);      // PlayLayer::resetGroup: vuelve a su posicion inicial y a esperar la llamada de su grupo
    int count() const { return static_cast<int>(blocks_.size()); }
    int movingCount() const;
    // Cajas de todas las posiciones extremas (inicio y fin de cada tramo): para el explorador de alcanzabilidad
    std::vector<std::pair<Box, bool>> endpointBoxes() const;

private:
    struct Child { const BlockDef* def = nullptr; cocos2d::Sprite* sprite = nullptr; cocos2d::Vec2 start; int blockIndex = -1; };
    struct Step { float delay = 0, dur = 0; cocos2d::Vec2 delta; std::string ease, group; };
    struct MB {
        const BlockDef* def = nullptr;
        cocos2d::Sprite* sprite = nullptr;
        int solidIdx = -1;
        float w = 0, h = 0;
        bool oneWay = false;
        cocos2d::Vec2 start, pos, lastPos;
        std::vector<Step> steps;
        bool loop = false;
        bool active = false, dormant = false;
        float startWait = 0, t = 0;      // t: tiempo dentro de la secuencia
        float total = 0;
        bool finished = false;
        bool isSpring = false;
        std::vector<char> groupFired;
        std::vector<Child> children;
    };
    void setPos(MB& m, const cocos2d::Vec2& p, CollisionWorld* w);
    void moveChildren(MB& m, const cocos2d::Vec2& offset);
    std::vector<MB> blocks_;
    CollisionWorld* world_ = nullptr;
    std::function<void(const std::string&)> callGroup_;
    std::function<void(const BlockDef*, const cocos2d::Vec2&)> childExtra_;
};

}  // namespace fl
