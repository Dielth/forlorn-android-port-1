// Sonido: musica de nivel, efectos y sonidos en bucle, sobre AudioEngine de cocos2d-x.
// VERIFICADO en el binario (GameSoundManager, PlayLayer::playSound:/getSoundVolumeForObject:, PlayerEffectsManager):
//  - efectos de objetos del mundo: volumen = 1 - distancia(centro de la vista, objeto) / radio, 0 fuera del radio (radio = 0,9*zoom + 300);
//  - pasos: material del suelo (mType: 1 tierra, 2 madera, 3 y 5 hierba, 4 nieve, 0 tierra) -> footstep_<material>_0N con N aleatorio 1..3 sin repetir el anterior;
//    el primer paso suena a los 0,10 s de empezar a correr (contador inicial 0,22 con umbral 0,32) y luego cada 0,32 s;
//  - aterrizaje: Land1 / Land2 alternados; espada: frostblade06 (Hielo) / fireblade01 (Fuego); lanzar: Frostbolt_cast / Fireball_cast; postura: FL_Froststance / FL_Firestance;
//  - gema: gem01 con ganancia 0,7; pausa: el juego pausa la musica y los bucles (PlayLayer::pauseGame) y los reanuda al volver.
// NO verificado: volumen de musica por defecto (aqui 0,7), duraciones de los fundidos, y la ganancia de los efectos que no la fijan (1,0).
#pragma once

#include "cocos2d.h"

#include <map>
#include <string>

namespace fl {

class Audio {
public:
    static Audio& get();

    // Musica de nivel (songs/<archivo>): en bucle. El original la arranca en silencio y la sube con un fundido (resumeBGMusic).
    void playMusic(const std::string& file, bool fadeIn);
    void stopMusic();
    void pauseMusic();                  // pausa de juego (menu, tienda)
    void resumeMusic();
    float musicVolume() const { return musicVol_; }
    void setMusicVolume(float v);       // 0..1
    float sfxVolume() const { return sfxVol_; }
    void setSfxVolume(float v) { sfxVol_ = v < 0 ? 0 : (v > 1 ? 1 : v); }     // 0..1; escala efectos y bucles de efectos
    void loadSettings();                // volumenes guardados (UserDefault)
    void saveSettings() const;
    void setMuted(bool m) { muted_ = m; }
    void fadeMusic(bool in) { musicTarget_ = in ? 1.0f : 0.0f; }     // pauseBGMusic: / resumeBGMusic: de los triggers (la musica sigue sonando a volumen 0)

    // Efecto corto (sfx/<nombre>.ogg; acepta el nombre original con .caf). gain 0..1.
    void effect(const std::string& name, float gain = 1.0f);
    // Efecto de un objeto del mundo: el volumen depende de la distancia al centro de la vista
    void effectAt(const std::string& name, const cocos2d::Vec2& pos, const cocos2d::Vec2& viewCenter, float zoom);
    static float volumeForDistance(float dist, float zoom);

    // Sonidos en bucle con identificador (TriggerEventSound / GameSoundManager::playLoopedSound:ID:...)
    void playLoop(const std::string& id, const std::string& name, float gain, bool fadeIn, bool isBG);
    void stopLoop(const std::string& id, bool fadeOut);
    void stopAllLoops();                // PlayLayer::playerDied: -> stopAllLoopedSounds

    // Pasos (PlayerEffectsManager)
    void footstepsStart();
    void footstepsStop();
    void setFootstepMaterial(int mType) { material_ = mType; }
    static const char* materialName(int mType);

    // Pausa del juego / del sistema
    void pauseAll();                    // musica y bucles
    void resumeAll();
    void onBackground();                // la aplicacion pasa a segundo plano
    void onForeground();
    void stopAll();                     // cambio de nivel
    void update(float dt);              // fundidos y pasos

    // Registro para las pruebas
    int effectsPlayed() const { return effectsPlayed_; }
    int musicId() const { return musicId_; }

private:
    Audio() {}
    std::string sfxPath(const std::string& name) const;
    std::string songPath(const std::string& name) const;
    struct Loop { int id = -1; float gain = 1, cur = 1, target = 1; bool stopAfter = false; bool isBG = false; };
    void applyMusicGain();
    int musicId_ = -1;
    std::string musicFile_;
    float sfxVol_ = 1.0f;
    float musicVol_ = 0.7f, musicCur_ = 0, musicTarget_ = 0;
    bool musicPaused_ = false, gamePaused_ = false, backgrounded_ = false, muted_ = false;
    std::map<std::string, Loop> loops_;
    bool stepsOn_ = false;
    float stepTimer_ = 0;
    int material_ = 0, lastStep_ = 0;
    int effectsPlayed_ = 0;
};

}  // namespace fl
