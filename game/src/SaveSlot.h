// Ranuras de partida (GameManager: GameSave%03d.dat, savesContainer, currentSaveGame). Cada ranura 1..3 tiene su progreso, sus puntos de control y
// sus metadatos (nombre, nivel mas alto/ultimo completado). La ranura 0 es la partida de depuracion (claves antiguas sin prefijo: debug.fl.scene).
#pragma once

#include <string>

namespace fl {

inline int& currentSlot() { static int s = 0; return s; }
// prefijo de las claves de UserDefault de la ranura actual ("" para la ranura 0: compatible con las claves antiguas)
inline std::string slotPrefix() { const int s = currentSlot(); return s > 0 ? "s" + std::to_string(s) + "_" : std::string(); }

struct SlotInfo {
    bool exists = false;
    std::string name;
    int highest = 0, last = 0;                 // GameManager.highestLevelCompleted / lastLevelCompleted
};
SlotInfo slotInfo(int slot);
void slotCreate(int slot, const std::string& name);          // GameManager::createNewSaveInSlot:WithName:
void slotDelete(int slot);                                   // GameManager::deleteSave:
void slotRecordLevel(int level);                             // al completar un nivel en la ranura actual

}  // namespace fl
