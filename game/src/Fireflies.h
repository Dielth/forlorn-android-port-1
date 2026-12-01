// Luciernagas (fireflyContainer: Firefly, PlayLayer::createFirefly::/pickupFirefly; ver docs/DEV_NOTES.md, Milestone 25).
//  [V] sprite smallFairy.png (11x11, FireflySheet) + 'flashSprite' superpuesto; invisible hasta que su seccion se activa; ociosa: sube y baja (CCBezierBy 2 s x2,
//      en bucle) y late (escala y destello con CCActionTween en bucle)
//  [V] update: si el jugador entra en su radio -> chasingPlayer (se paran las acciones idle); persigue al jugador acelerando (speedBoost); al llegar cerca
//      (escala*0,5*20) hace una sola vez: dormir, fadeAction (encoge/desvanece 0,1 s...) -> pickup -> chaseFinished (skipReset = YES: no reaparece al morir)
//  [V] PlayLayer::pickupFirefly: suena fireflyPickup.caf, GameManager.collectedFireflies += 1, ControlLayer::updateFireflies: (cuerpo vacio en la 1.9c: SIN contador ni premio)
//  [?] radio de activacion (70 supuesto), velocidad/aceleracion de la persecucion, tiempos del destello y del desvanecido, z de dibujado
#pragma once

#include "LevelData.h"
#include "cocos2d.h"

#include <functional>
#include <vector>

namespace fl {

class FireflySystem {
public:
    struct Hooks {
        std::function<void(const std::string&)> sfx;
        std::function<void(const std::string&)> log;
    };
    void build(const LevelDef& level, cocos2d::Node* parent, int z, const Hooks& hooks);
    // dt en fotogramas de 60 FPS; view = rectangulo visible de la camara
    void update(float dt, const cocos2d::Vec2& player, const cocos2d::Rect& view);
    void reset();                                  // Firefly::resetObject: vuelven al inicio salvo las ya recogidas (skipReset)
    int collected() const { return collected_; }   // GameManager.collectedFireflies
    int total() const { return static_cast<int>(f_.size()); }   // GameManager.firefliesOnLevel

private:
    struct F {
        cocos2d::Vec2 start, pos;
        float scale = 1.0f, t = 0, speed = 0, fade = -1.0f;
        bool visible = false, chasing = false, done = false;
        cocos2d::Sprite *body = nullptr, *flash = nullptr;
    };
    std::vector<F> f_;
    int collected_ = 0;
    Hooks hooks_;
};

}  // namespace fl
