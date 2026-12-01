#include "Triggers.h"

#include <android/log.h>

#include <algorithm>

USING_NS_CC;

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FLGAME", __VA_ARGS__)

namespace fl {

namespace {
constexpr float kTriggerBase = 57.0f;      // Trigger::init: setTextureRect(0, 0, 57, 57)
constexpr float kCooldown = 1.0f;          // Trigger::init: CCDelayTime(1.0) -> activationCooldown
}  // namespace

void TriggerSystem::build(const LevelDef& level, Weather* weather, ParticleBlocks* particles, TriggerHost* host, std::function<ViewInfo()> view) {
    weather_ = weather; particles_ = particles; host_ = host; view_ = std::move(view);
    rt_.clear(); groups_.clear(); unsupported_ = 0; executed_ = 0;
    rt_.reserve(level.triggers.size());
    for (const auto& t : level.triggers) {
        Rt r;
        r.d = &t;
        if (t.type == "spawnTrigger") r.kind = kSpawn;
        else if (t.type == "TriggerOnOff") r.kind = kOnOff;
        else if (t.type == "TriggerEventWeather") r.kind = kWeather;
        else if (t.type == "TriggerEventLightning") r.kind = kLightning;
        else if (t.type == "cameraTrigger") r.kind = kCamera;
        else if (t.type == "TriggerEventCameraLimit") r.kind = kCameraLimit;
        else if (t.type == "TriggerEventShake") r.kind = kShake;
        else if (t.type == "TriggerEventFallDeath") r.kind = kFallDeath;
        else if (t.type == "TriggerEventSafeSpot") r.kind = kSafeSpot;
        else if (t.type == "TriggerExitLevel") r.kind = kExit;
        else if (t.type == "teleportTrigger") r.kind = kTeleport;
        else if (t.type == "TriggerAICommand") r.kind = kAI;
        else if (t.type == "TriggerEventSound") r.kind = kSound;
        else if (t.type == "TriggerEventToggleShadow") r.kind = kShadow;
        else if (t.type == "TriggerDialog") r.kind = kDialog;
        else if (t.type == "TETutorialPopup") r.kind = kTutorial;
        else if (t.type == "TriggerCameraMove") r.kind = kCameraMove;
        else if (t.type == "TriggerEventStopCameraMove") r.kind = kStopCameraMove;
        else if (t.type == "TriggerShop") r.kind = kOther;            // ActionTrigger: lo maneja la escena (boton de accion + tienda), no se cuenta como sin soporte
        else { r.kind = kOther; ++unsupported_; }
        const float hw = kTriggerBase * std::max(0.0f, t.scale.x) * 0.5f, hh = kTriggerBase * std::max(0.0f, t.scale.y) * 0.5f;
        r.box = {t.pos.x - hw, t.pos.y - hh, t.pos.x + hw, t.pos.y + hh};
        r.calledByEvent = t.calledByEvent;
        r.defaultSleeping = t.sleep;                 // BaseGameEntity::defaultSleeping
        r.sleeping = r.defaultSleeping;
        // callOnlyOnce por tipo: spawnTrigger = Trigger::initWithID (true); TriggerOnOff lo lee; los eventos parten de true y
        // el clima lo pone a false; el rayo 'strike' a true
        switch (r.kind) {
            case kSpawn: r.callOnlyOnce = true; break;
            case kOnOff: r.callOnlyOnce = t.callOnlyOnce; break;
            case kWeather: case kShadow: r.callOnlyOnce = false; break;                     // initShadowToggle: setCallOnlyOnce:NO
            case kLightning: r.callOnlyOnce = (t.lightningType == "strike"); break;
            case kCamera: case kCameraLimit: r.callOnlyOnce = false; break;               // setCallOnlyOnce:NO
            case kShake: case kFallDeath: case kSafeSpot: r.callOnlyOnce = true; break;   // TriggerEvent por defecto (YES)
            case kExit: r.callOnlyOnce = true; break;
            case kAI: r.callOnlyOnce = true; break;                                       // TriggerAICommand::initWithTarget: setCallOnlyOnce:YES
            default: r.callOnlyOnce = t.hasCallOnlyOnce ? t.callOnlyOnce : true; break;
        }
        rt_.push_back(r);
        if (!t.groupID.empty() && t.groupID != "0") groups_[t.groupID].push_back(rt_.size() - 1);
    }
    LOGI("TRIGGERS cargados=%zu sin_soporte=%d grupos=%zu", rt_.size(), unsupported_, groups_.size());
}

void TriggerSystem::reset() {
    for (auto& r : rt_) { r.executed = false; r.sleeping = r.defaultSleeping; r.onCooldown = false; r.cooldown = 0; r.pending = -1; }
}

void TriggerSystem::update(float dt, const Box& pb) {
    for (size_t i = 0; i < rt_.size(); ++i) {
        Rt& r = rt_[i];
        if (r.onCooldown) { r.cooldown -= dt; if (r.cooldown <= 0) r.onCooldown = false; }      // activationCooldown
        if (r.pending >= 0) { r.pending -= dt; if (r.pending < 0) activate(i); }                // retraso de triggerDelay
        if (r.kind == kOther || r.calledByEvent) continue;
        if (r.kind == kDialog) continue;                       // los de dialogo en el mundo usan el boton de accion (pendiente)     // los calledByEvent no estan en el mundo
        // TeleportTrigger (tipo 0xd) en collisionCheckObject: con isInstant = 1 el JUGADOR que lo toca llama a PlayLayer::teleportPlayer: (con fundido si fadeMode);
        // con isInstant = 0 se registra como trigger de accion (boton de accion: pendiente) [V]
        if (r.kind == kTeleport && !r.d->isInstant) continue;
        if (pb.l < r.box.r && pb.r > r.box.l && pb.b < r.box.t && pb.t > r.box.b) execute(i);
    }
}

void TriggerSystem::execute(size_t i) {
    Rt& r = rt_[i];
    if (r.sleeping) return;
    if (r.executed && r.callOnlyOnce) return;
    r.executed = true;
    if (r.callOnlyOnce && !r.calledByEvent) r.sleeping = true;
    ++executed_;
    const float delay = r.d->triggerDelay;
    if (delay == 0.0f) activate(i);
    else if (r.pending < 0) r.pending = delay;                 // (el original encola una accion por ejecucion; el efecto es el mismo)
}

void TriggerSystem::activate(size_t i) {
    Rt& r = rt_[i];
    const TriggerDef& d = *r.d;
    switch (r.kind) {
        case kSpawn:
            // Trigger::activateTrigger: activateGroupID(callGroupID, Activate 0, Wake 1, Sleep 0, CallType 0)
            LOGI("TRIGGER spawn id=%s -> grupo '%s'", d.id.c_str(), d.spawnGroupID.c_str());
            groupCall(d.spawnGroupID, 0, true, false, 0);
            break;
        case kOnOff: {
            if (r.onCooldown) return;
            r.onCooldown = true; r.cooldown = kCooldown;
            int mode = 0;
            if (!d.activateTarget) {
                mode = 1;
                if (!d.deactivateTarget) {
                    mode = 2;
                    if (!d.resumeTarget) mode = d.pauseTarget ? 3 : 4;
                }
            }
            if (d.switchStateOnly) mode = 4;
            LOGI("TRIGGER onoff id=%s -> grupo '%s' modo=%d", d.id.c_str(), d.spawnGroupID.c_str(), mode);
            groupCall(d.spawnGroupID, mode, d.wakeTarget, d.sleepTarget, 0);
            break;
        }
        case kWeather: {          // TriggerEvent::activateTrigger -> runEvent
            if (r.onCooldown) return;
            r.onCooldown = true; r.cooldown = kCooldown;
            const int wt = weatherFromString(d.weatherType);
            LOGI("TRIGGER clima id=%s tipo=%s toggle=%d fade=%d", d.id.c_str(), d.weatherType.c_str(), d.toggleOn ? 1 : 0, d.fade ? 1 : 0);
            if (!weather_) break;
            if (d.toggleOn) weather_->activate(wt, d.fade, view_ ? view_() : ViewInfo());
            else weather_->deactivate(wt, d.fade);
            break;
        }
        case kLightning: {
            if (r.onCooldown) return;
            r.onCooldown = true; r.cooldown = kCooldown;
            const bool storm = d.lightningType == "storm";
            LOGI("TRIGGER rayo id=%s tipo=%s toggle=%d", d.id.c_str(), d.lightningType.c_str(), d.toggleOn ? 1 : 0);
            if (!weather_) break;
            if (!storm) weather_->flash();
            else if (d.toggleOn) weather_->startStorm(d.delay, d.delayVar);
            else weather_->stopStorm();
            break;
        }
        case kCamera: {           // cameraTrigger::activateTrigger
            if (r.onCooldown) return;
            r.onCooldown = true; r.cooldown = kCooldown;
            if (!host_) break;
            if (!d.lockCamera) {
                host_->cameraUnlock(d.instantMove);
            } else {
                const int type = d.cameraLockType == "x" ? 1 : (d.cameraLockType == "y" ? 2 : 0);
                host_->cameraLock(d.targetPosition, type, d.instantMove);
            }
            // setZoomTargetValue(targetZoom, instantZoom, duracion 0 -> 2 s); setOffCameraX/Y(offset.x/.y, no instantaneo)
            host_->cameraZoom(d.zoomTarget, d.instantZoom, 0.0f);
            host_->cameraOffset(d.cameraOffset, false, 0.0f);
            LOGI("TRIGGER camara id=%s zoom=%d off=(%.0f,%.0f) lock=%d", d.id.c_str(), d.zoomTarget, d.cameraOffset.x, d.cameraOffset.y, d.lockCamera ? 1 : 0);
            break;
        }
        case kCameraLimit: {      // TriggerEventCameraLimit: izq 3, der 4, arriba 1, abajo 2
            if (r.onCooldown) return;
            r.onCooldown = true; r.cooldown = kCooldown;
            int which = 0;
            if (d.limitType == "left") which = 3; else if (d.limitType == "right") which = 4;
            else if (d.limitType == "top") which = 1; else if (d.limitType == "bottom") which = 2;
            const float v = d.resetLimit ? 0.0f : ((which == 3 || which == 4) ? d.pos.x : d.pos.y);
            LOGI("TRIGGER limite camara id=%s %s=%.0f", d.id.c_str(), d.limitType.c_str(), v);
            if (host_ && which) host_->cameraLimit(which, v);
            break;
        }
        case kShake:
            if (r.onCooldown) return;
            r.onCooldown = true; r.cooldown = kCooldown;
            LOGI("TRIGGER temblor id=%s dur=%.1f", d.id.c_str(), d.shakeDuration);
            if (host_) host_->cameraShake(d.shakeDuration, d.shakeStrength);
            break;
        case kFallDeath:
            if (r.onCooldown) return;
            r.onCooldown = true; r.cooldown = kCooldown;
            LOGI("TRIGGER caida id=%s", d.id.c_str());
            if (host_) host_->playerFell();
            break;
        case kSafeSpot:
            if (r.onCooldown) return;
            r.onCooldown = true; r.cooldown = kCooldown;
            if (host_) host_->setSafeSpot(d.pos);
            break;
        case kExit:
            LOGI("TRIGGER salida id=%s", d.id.c_str());
            if (host_) host_->exitLevel(d.dontMove);
            break;
        case kTeleport:
            LOGI("TRIGGER teletransporte id=%s -> (%.0f,%.0f)", d.id.c_str(), d.targetPosition.x, d.targetPosition.y);
            if (host_) host_->teleport(d.targetPosition, d.fadeMode);
            break;
        case kCameraMove:
            LOGI("TRIGGER camara guiada id=%s puntos=%zu cinematica=%d saltable=%d", d.id.c_str(), d.camPoints.size(), d.cinematic ? 1 : 0, d.unskippable ? 0 : 1);
            if (host_) host_->cameraMove(d);
            break;
        case kStopCameraMove:
            LOGI("TRIGGER parar camara guiada id=%s stop=%d pausa=%d reanudar=%d", d.id.c_str(), d.stopCM ? 1 : 0, d.pauseCM ? 1 : 0, d.resumeCM ? 1 : 0);
            if (host_) host_->stopCameraMove(d);
            break;
        case kTutorial:
            LOGI("TRIGGER tutorial id=%s imagen='%s' al cerrar='%s'", d.id.c_str(), d.tutorialImage.c_str(), d.spawnGroupID.c_str());
            if (host_) host_->tutorialPopup(d);
            break;
        case kDialog:
            LOGI("TRIGGER dialogo id=%s textos='%s' al empezar='%s' al acabar='%s'", d.id.c_str(), d.passGroup.c_str(), d.startCall.c_str(), d.endCall.c_str());
            if (host_) host_->startDialog(d);
            break;
        case kShadow:
            if (r.onCooldown) return;
            r.onCooldown = true; r.cooldown = kCooldown;                  // como el resto de eventos con callOnlyOnce = NO: activationCooldown de 1 s
            LOGI("TRIGGER sombra id=%s toggle=%d fade=%d opacidad=%d", d.id.c_str(), d.toggleOn ? 1 : 0, d.fade ? 1 : 0, d.shadowOpacity);
            if (host_) host_->shadowToggle(d.toggleOn, d.shadowOpacity, d.fade);
            break;
        case kSound:
            LOGI("TRIGGER sonido id=%s nombre='%s' id_sonido='%s' toggle=%d", d.id.c_str(), d.soundName.c_str(), d.soundID.c_str(), d.toggleOn ? 1 : 0);
            if (host_) host_->soundEvent(d);
            break;
        case kAI:
            LOGI("TRIGGER IA id=%s objetivo='%s' comandos='%s'", d.id.c_str(), d.aiTarget.c_str(), d.aiCommands.c_str());
            if (host_) host_->aiCommand(d.aiTarget, d.aiCommands);
            break;
        default: break;
    }
}

void TriggerSystem::groupCall(const std::string& group, int mode, bool wake, bool sleep, int callType) {
    if (group.empty() || group == "0") return;
    // objetos que no son triggers (bloques de particulas controlados por grupo)
    if (particles_) particles_->groupCall(group, mode);
    if (onGroup_) onGroup_(group, mode);
    auto it = groups_.find(group);
    if (it == groups_.end()) return;
    const std::vector<size_t> members = it->second;      // copia: execute() puede reentrar
    for (size_t idx : members) {
        Rt& m = rt_[idx];
        if (wake) m.sleeping = false;
        else if (sleep) m.sleeping = true;
        // activar (0) y reanudar (2: si no estaba activo; aqui equivale a activar) ejecutan el trigger con callType 0
        if ((mode == 0 || mode == 2) && callType == 0) execute(idx);
    }
}

}  // namespace fl
