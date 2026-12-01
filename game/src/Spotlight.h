// Sistema de sombras ('enableShadowMode'): reconstruido de PlayLayer::setupSpotlightSystem y FLSpotLight (ver docs/DEV_NOTES.md, Milestone 42):
//  - [V] una textura de render a pantalla completa se rellena cada fotograma de NEGRO opaco; despues se dibujan en ella las luces
//    (la hoja 'light' = lightSheet: godray/shine_circle de los bloques con spriteSheet 'light' + la luz del jugador 'shine_circleStrong',
//    escala (0,9; 1,2), en jugador + (0, -2)) con mezcla (GL_ZERO, GL_ONE_MINUS_SRC_ALPHA): cada luz BORRA oscuridad donde su alfa es mayor.
//  - [V] el resultado se pinta encima del mundo con mezcla (SRC_ALPHA, ONE_MINUS_SRC_ALPHA) y opacidad 'shadowAlpha' (por defecto 175 = 0xAF);
//    TriggerEventToggleShadow (toggleON, fade, opacity) lo enciende con esa opacidad o lo apaga (con fundido opcional).
//  - [?] duracion del fundido (CCActionTween): se usa 1 s; la textura va a la mitad de la densidad de pixeles del fondo logico x2.
#pragma once

#include "cocos2d.h"

namespace fl {

class Spotlight {
public:
    ~Spotlight();
    // host: nodo al que se anade la textura de sombra, con orden z; vs = tamano visible (puntos)
    void build(cocos2d::Node* host, int z, const cocos2d::Size& vs);
    // Anade una luz (sprite de lightSheet). Se dibuja solo en la textura de sombra, nunca en el mundo.
    void addLight(cocos2d::Sprite* s);
    cocos2d::Sprite* playerLight() const { return playerLight_; }
    void activate(int opacity, bool fade);
    void deactivate(bool fade);
    // Cada fotograma: dt (s), posicion/escala del mundo (transformacion de la camara) y posicion del jugador
    void update(float dt, const cocos2d::Vec2& worldPos, float worldScale, const cocos2d::Vec2& playerPos, bool playerVisible);
    bool enabled() const { return rt_ != nullptr; }
    float currentOpacity() const { return cur_; }
    bool active() const { return active_; }

private:
    cocos2d::Node* lightRoot_ = nullptr;           // fuera del arbol de escena: solo se visita dentro de la textura
    cocos2d::RenderTexture* rt_ = nullptr;
    cocos2d::Sprite* playerLight_ = nullptr;
    float cur_ = 0, target_ = 0, rate_ = 0;        // opacidad actual / destino / puntos por segundo
    int alpha_ = 175;                              // shadowAlpha
    bool active_ = false;
    float k_ = 2.0f;                               // densidad de la textura respecto a los puntos
};

}  // namespace fl
