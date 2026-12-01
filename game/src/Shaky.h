// Plataformas que tiemblan y caen ('shaky', ShakyBlock). Reconstruido de ShakyBlock::createShakyAction::: / activateShaky: / stickyBlock: / disableBlock /
// sleepAndDeactivate / reactivateShaky (ver docs/DEV_NOTES.md, Milestone 40):
//  - [V] el jugador aterriza encima (stickyBlock: con myType 6) -> arranca la accion UNA vez (runningShaky). activateByTrigger = solo la arranca una llamada de grupo
//  - [V] secuencia: tiembla Repeat(3) de [MoveBy(0,05 s, +5, 0), MoveBy(0,05 s, -5, 0)] -> disableBlock (dormido: ya no es solido) -> cae EaseIn(2) 0,7 s
//    300 puntos -> espera 0,2 s -> sleepAndDeactivate (oculto) -> espera `delay` (0 -> 3 s) -> reactivateShaky (vuelve a su sitio, solido, aparece con fundido)
//    o, con dontReactivate, no reaparece
//  - [V] los bloques con lockedTo = su ID (decorado y solidos) viajan con el y se duermen/ocultan con el (connectedChildren)
//  - [?] duracion del fundido de reaparicion (0,5 s supuesto: valor de un registro VFP)
#pragma once

#include "Collision.h"
#include "LevelData.h"
#include "cocos2d.h"

#include <functional>
#include <string>
#include <vector>

namespace fl {

class ShakyBlocks {
public:
    struct Hooks {
        std::function<cocos2d::Sprite*(const BlockDef*)> spriteOf;
        std::function<void(const std::string&)> log;
    };
    void build(const LevelDef& level, CollisionWorld* world, const Hooks& hooks);
    // dtSec en segundos; groundBlock = indice (en LevelDef::blocks) del bloque que pisa el jugador, o -1
    void update(float dtSec, int groundBlock);
    void groupCall(const std::string& group, int mode);       // arranca los 'activateByTrigger' del grupo (modo 0)
    void reset();                                             // al reaparecer el jugador
    int count() const { return static_cast<int>(blocks_.size()); }
    int started() const { return started_; }

private:
    enum State { kIdle, kShake, kFall, kWait, kGone };
    struct Child { const BlockDef* def = nullptr; cocos2d::Sprite* sprite = nullptr; cocos2d::Vec2 start; int blockIndex = -1; };
    struct SB {
        const BlockDef* def = nullptr;
        int index = -1;
        cocos2d::Sprite* sprite = nullptr;
        cocos2d::Vec2 start;
        State st = kIdle;
        float t = 0;
        std::vector<Child> children;
    };
    void start(SB& b);
    void setOffset(SB& b, const cocos2d::Vec2& off);
    void setVisible(SB& b, bool v);
    void respawn(SB& b);

    std::vector<SB> blocks_;
    CollisionWorld* world_ = nullptr;
    Hooks hooks_;
    int started_ = 0;
};

}  // namespace fl
