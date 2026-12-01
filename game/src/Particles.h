// Particulas, clima y rayos.
//  - createParticle: emisor de cocos2d-x desde particles/<nombre>.plist con la textura tomada de particleImgSheet
//    (en el original los nombres de textura de los plist son nombres de frame de esa hoja, no archivos).
//  - ParticleBlocks: los bloques 'particle' de los niveles (ParticleBlock del original). Solo emiten mientras estan
//    cerca de la camara (el original los activa/desactiva por secciones; el margen exacto es una suposicion).
//  - Weather: WeatherManager / WeatherEffect* del original (nieve, nieve suave, nieve con viento, lluvia, lluvia de brasas)
//    y los rayos (Lightning), reconstruidos del desensamblado. Ver docs/DEV_NOTES.md, «Particles, weather and lightning (milestone 3)».
#pragma once

#include "Collision.h"
#include "LevelData.h"
#include "cocos2d.h"

#include <memory>
#include <string>
#include <vector>

namespace fl {

// Crea un emisor. Devuelve nulo si el plist no existe o esta vacio (nunca falla de otro modo). Si el frame de textura
// no se encuentra se usa 'sun.png' y se cuenta como aviso.
cocos2d::ParticleSystemQuad* createParticle(const std::string& plistName);
int particleTextureWarnings();

// Vista de la camara en coordenadas de mundo (esquina inferior izquierda y tamano visible).
struct ViewInfo {
    cocos2d::Vec2 bottomLeft;
    cocos2d::Size size;
};

// ---------------------------------------------------------------- bloques 'particle'
class ParticleBlocks {
public:
    // Crea los emisores de los bloques con spriteSheet == "particle" y los cuelga de 'layer'.
    void build(const LevelDef& level, cocos2d::Node* layer);
    void update(const ViewInfo& view);
    int count() const { return static_cast<int>(entries_.size()); }
    int activeCount() const;
    int missing() const { return missing_; }
    // Llamada de grupo (PlayLayer::activateGroupID:...): modo 0 activar, 1 desactivar, 2 reanudar, 3 pausar. Solo afecta a los
    // bloques controlados por trampa/grupo (trapControlled); los demas se rigen por cercania a la camara.
    void groupCall(const std::string& group, int mode);

private:
    struct Entry { cocos2d::ParticleSystemQuad* ps = nullptr; cocos2d::Vec2 pos; bool active = false; bool trap = false; std::string group; };
    std::vector<Entry> entries_;
    int missing_ = 0;
    unsigned frame_ = 0;
};

// ---------------------------------------------------------------- clima
enum WeatherType { kWeatherNone = 0, kSnow = 1, kGentleSnow = 2, kWindySnow = 3, kRain = 4, kEmberRain = 5 };
int weatherFromString(const std::string& s);       // WeatherManager::stringToWeather: (desconocido -> 0)

class Weather {
public:
    // layer: nodo (dentro del mundo) donde viven los emisores; sceneRoot: escena (rayos y destellos en pantalla)
    void init(cocos2d::Node* layer, cocos2d::Node* sceneRoot, const CollisionWorld* collision);
    void load(int type);                                       // loadWeather: crea el efecto, sin activarlo
    void activate(int type, bool fade, const ViewInfo& v);     // activateWeather:Fade:
    void deactivate(int type, bool fade);                      // deactivateWeather:Fade:
    void update(const ViewInfo& v, float dt);                  // updateWeather (cada fotograma)
    void startStorm(float delay, float delayVar);              // activateLightningStormWithDelay:DelayVar:
    void stopStorm();                                          // stopLightningStorm
    void flash();                                              // lightningFlash
    bool isActive(int type) const;
    int activeCount() const;
    int particleCount() const;

private:
    struct Effect {
        int type = 0;
        bool active = false, visible = false;
        std::vector<cocos2d::ParticleSystemQuad*> p;        // [0] principal; Falling: [1..4] rellenos (izq, der, arriba, abajo)
        std::vector<cocos2d::ParticleSystemQuad*> splash;   // lluvia: salpicones contra el suelo
    };
    Effect* find(int type);
    const Effect* find(int type) const;
    void setVisible(Effect& e, bool v);
    bool isAlive(const Effect& e) const;
    void updateEffect(Effect& e, const ViewInfo& v);
    void quickUpdate(Effect& e, const ViewInfo& v);
    void updateRain(Effect& e, const ViewInfo& v);
    void layoutFalling(Effect& e, const ViewInfo& v);

    cocos2d::Node* layer_ = nullptr;
    cocos2d::Node* sceneRoot_ = nullptr;
    const CollisionWorld* collision_ = nullptr;
    std::vector<std::unique_ptr<Effect>> effects_;
    ViewInfo last_;
    bool haveLast_ = false;
    bool stormActive_ = false;
    float stormDelay_ = 0, stormVar_ = 0, stormTimer_ = 0;
    int flashes_ = 0;
};

}  // namespace fl
