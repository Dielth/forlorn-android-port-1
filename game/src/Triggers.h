// Triggers y grupos, reconstruidos del desensamblado (PlayLayer::createTrigger::, Trigger, TriggerEvent, TriggerOnOff,
// PlayLayer::activateGroupID:Activate:Wake:Sleep:CallType:). Ver docs/DEV_NOTES.md, «Triggers and groups (milestone 4)».
//
//  - Un trigger es una caja invisible de 57*escala (x e y) centrada en su posicion. Se EJECUTA cuando la caja del jugador
//    la toca (PlayLayer::collisionCheckObject:: tipo 8 -> executeTrigger).
//  - Los triggers con calledByEvent no estan en el mundo: solo los ejecuta una llamada de grupo.
//  - activateTrigger (tras triggerDelay) llama a su grupo: a cada objeto del grupo le despierta/duerme y le activa
//    (activateObject:0). Un trigger activado por grupo se ejecuta si no esta dormido.
//  - Tipos implementados: spawnTrigger, TriggerOnOff, Weather, Lightning, cameraTrigger, CameraLimit, Shake, FallDeath,
//    SafeSpot, ExitLevel y teleportTrigger (solo los llamados por grupo). El resto (sonidos, dialogos, tienda, tutorial,
//    camara guiada, sombras, fondo, IA...) se ignoran y se cuentan en `unsupported()`.
#pragma once

#include "LevelData.h"
#include "Particles.h"
#include "cocos2d.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace fl {

// Acciones del mundo que los triggers piden (las implementa la escena). Todos los metodos deben ser defensivos.
class TriggerHost {
public:
    virtual ~TriggerHost() {}
    virtual void cameraZoom(int level, bool instant, float duration) = 0;                 // PlayLayer::setZoomTargetValue:...
    virtual void cameraOffset(const cocos2d::Vec2& off, bool instant, float duration) = 0; // setOffCameraX/YTarget:...
    virtual void cameraLock(const cocos2d::Vec2& pos, int type, bool instantMove) = 0;    // lockCamera:Type: (0 total, 1 x, 2 y)
    virtual void cameraUnlock(bool instantMove) = 0;                                      // unlockCamera
    virtual void cameraLimit(int which, float value) = 0;                                 // setCameraLimit:Value: (1 arriba, 2 abajo, 3 izq, 4 der)
    virtual void cameraShake(float duration, const cocos2d::Vec2& strength) = 0;          // shakeCamera::
    virtual void setSafeSpot(const cocos2d::Vec2& p) = 0;                                 // GameManager::setLastSafeSpot:
    virtual void playerFell() = 0;                                                        // Player::playerFell:
    virtual void exitLevel(bool dontMove) = 0;                                            // PlayLayer::exitPlayer:
    virtual void teleport(const cocos2d::Vec2& p, bool fade) = 0;                         // PlayLayer::teleportPlayer:
    virtual void aiCommand(const std::string& targetGroup, const std::string& commandGroup) = 0;
    virtual void startDialog(const TriggerDef& d) { (void)d; }                          // TriggerDialog: PlayLayer::startDialog:::: (DialogLayer)
    virtual void tutorialPopup(const TriggerDef& d) { (void)d; }                       // TETutorialPopup: ventana con una imagen
    virtual void cameraMove(const TriggerDef& d) { (void)d; }                          // TriggerCameraMove: camara guiada (cinematica)
    virtual void stopCameraMove(const TriggerDef& d) { (void)d; }                      // TriggerEventStopCameraMove: parar / pausar / reanudar
    virtual void shadowToggle(bool on, int opacity, bool fade) { (void)on; (void)opacity; (void)fade; }   // TriggerEventToggleShadow
    virtual void soundEvent(const TriggerDef& d) { (void)d; }                            // TriggerEventSound: musica / sonido en bucle   // TriggerAICommand::activateTrigger
};

class TriggerSystem {
public:
    // weather, particles y host pueden ser nulos (defensivo). view() da la vista actual de la camara.
    void build(const LevelDef& level, Weather* weather, ParticleBlocks* particles, TriggerHost* host, std::function<ViewInfo()> view);
    // dt en segundos; box = caja del jugador (centro +- mitad)
    void update(float dt, const Box& playerBox);

    // Para objetos que no son triggers (enemigos...): se llama en cada llamada de grupo (modo 0 activar, 1 desactivar...)
    void setGroupHandler(std::function<void(const std::string&, int)> f) { onGroup_ = std::move(f); }
    // Llamada de grupo desde otro objeto (p. ej. un checkpoint de una plataforma movil con spawnGroupID)
    void callGroup(const std::string& g) { groupCall(g, 0, true, false, 0); }
    // Igual con modo explicito (0 activar, 1 desactivar, 2 reanudar, 3 pausar): lo usa el jefe (activateGroupID:Activate:...)
    void callGroupMode(const std::string& g, int mode) { groupCall(g, mode, mode == 0 || mode == 2, mode == 3, 0); }
    void reset();                                          // Trigger::resetObject: vuelven a poder ejecutarse (hasBeenExecuted = 0, sueno por defecto)
    size_t count() const { return rt_.size(); }
    int unsupported() const { return unsupported_; }
    int executedCount() const { return executed_; }

private:
    enum Kind { kSpawn, kOnOff, kWeather, kLightning, kCamera, kCameraLimit, kShake, kFallDeath, kSafeSpot, kExit, kTeleport, kAI, kSound, kDialog, kTutorial, kCameraMove, kStopCameraMove, kShadow, kOther };
    struct Rt {
        const TriggerDef* d = nullptr;
        Kind kind = kOther;
        Box box{0, 0, 0, 0};
        bool sleeping = false, defaultSleeping = false;
        bool callOnlyOnce = false, calledByEvent = false;
        bool executed = false, onCooldown = false;
        float cooldown = 0;        // segundos restantes (Trigger::runCooldown = 1 s)
        float pending = -1;        // segundos hasta activateTrigger (triggerDelay), -1 = nada pendiente
    };

    void execute(size_t i);                                    // Trigger::executeTrigger
    void activate(size_t i);                                   // activateTrigger del tipo concreto
    // PlayLayer::activateGroupID:Activate:Wake:Sleep:CallType: (mode 0 activar, 1 desactivar, 2 reanudar, 3 pausar, 4 nada)
    void groupCall(const std::string& group, int mode, bool wake, bool sleep, int callType);

    std::vector<Rt> rt_;
    std::map<std::string, std::vector<size_t>> groups_;        // groupID -> triggers
    Weather* weather_ = nullptr;
    ParticleBlocks* particles_ = nullptr;
    TriggerHost* host_ = nullptr;
    std::function<ViewInfo()> view_;
    std::function<void(const std::string&, int)> onGroup_;
    int unsupported_ = 0, executed_ = 0;
};

}  // namespace fl
