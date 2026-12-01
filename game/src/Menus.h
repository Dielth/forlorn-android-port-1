// Menus del juego, reconstruidos del binario y de capturas de referencia del juego original (ver docs/DEV_NOTES.md, Milestone 20 sección D y Milestone 23):
// MenuScene (titulo sobre el fondo de LevelCave) -> SaveSelectScene (3 ranuras) -> CreateSaveScene (nombre) -> LevelScene del original = MAPA
// del mundo -> LoadingScene ("Touch to continue") -> nivel. Aqui el mapa se llama mapScene para no chocar con mi LevelScene (el nivel jugable).
#pragma once

#include "cocos2d.h"

#include <string>

namespace fl {
namespace menus {

cocos2d::Scene* bootScene();                                          // BootScene: Default.png + rueda de carga -> titulo (sin transicion)
cocos2d::Scene* titleScene();
cocos2d::Scene* saveSelectScene();
cocos2d::Scene* createSaveScene(int slot);
cocos2d::Scene* mapScene();
cocos2d::Scene* loadingScene(const std::string& levelName);    // carga el nivel y espera un toque
void goTo(cocos2d::Scene* s);                                  // CCTransitionFade 0,5 s
void startBot();
void attachBot(cocos2d::Scene* sc);                           // anade el ejecutor de toques sinteticos a una escena (tambien al fin de nivel)                                               // debug.fl.mbot: toques sinteticos sobre los menus (pruebas)

}  // namespace menus
}  // namespace fl
