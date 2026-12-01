// Explorador de alcanzabilidad ("bot testing" automatico): busca en anchura, con la fisica REAL del jugador y la colision REAL
// del nivel, todos los puntos de suelo a los que se puede llegar caminando, saltando (con distintas alturas de salto y
// direcciones en el aire) y rebotando en setas. Informa si se alcanza la salida y escribe los puntos alcanzados a un archivo
// para dibujarlos. No modela elementos dinamicos (plataformas moviles, muros que se abren, muelles...): precisamente por
// eso detecta los tramos donde el nivel depende de ellos.
#pragma once

#include "Collision.h"
#include "LevelData.h"
#include "Player.h"

#include <string>
#include <vector>

namespace fl {

struct ExploreResult {
    size_t nodes = 0;
    float maxX = 0, minY = 0;
    bool exitReached = false, timedOut = false;
    int fallsInto = 0;                  // simulaciones que acabaron en una caja FallDeath o fuera del nivel
    double seconds = 0;
    std::vector<cocos2d::Vec2> points;   // puntos de suelo alcanzados (para dibujarlos)
};

// proto: jugador ya colocado en el punto de inicio (se copia sin sprite). boxes: FallDeath y salidas del nivel.
ExploreResult exploreLevel(const LevelDef& level, const CollisionWorld& world, const Player& proto, const cocos2d::Vec2& spawn,
                           const std::vector<Box>& fallBoxes, const std::vector<Box>& exitBoxes, const std::string& outPath);

}  // namespace fl
