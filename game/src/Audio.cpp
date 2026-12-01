#include "Audio.h"

#include "audio/include/AudioEngine.h"

#include <android/log.h>
#include <sys/system_properties.h>
#include "DebugProps.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

USING_NS_CC;

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FLGAME", __VA_ARGS__)

namespace fl {

namespace {
float rnd01() { return static_cast<float>(std::rand()) / (static_cast<float>(RAND_MAX) + 1.0f); }
constexpr float kFadeSec = 1.0f;          // duracion de los fundidos de musica y bucles (supuesta)
constexpr float kStepFirst = 0.22f, kStepPeriod = 0.32f;    // PlayerEffectsManager: stepTimer inicial y umbral [verificado]

std::string baseName(const std::string& n) {
    std::string b = n;
    const size_t slash = b.find_last_of('/');
    if (slash != std::string::npos) b = b.substr(slash + 1);
    const size_t dot = b.find_last_of('.');
    if (dot != std::string::npos) b = b.substr(0, dot);
    return b;
}
}  // namespace

Audio& Audio::get() {
    static Audio a;
    return a;
}

std::string Audio::sfxPath(const std::string& name) const { return "sfx/" + baseName(name) + ".ogg"; }

std::string Audio::songPath(const std::string& name) const {
    // los .mp3 se conservan; el bucle de ambiente 'loop_08.caf' esta convertido a .ogg
    const size_t dot = name.find_last_of('.');
    const std::string ext = dot == std::string::npos ? "" : name.substr(dot);
    if (ext == ".mp3" || ext == ".ogg") return "songs/" + name;
    return "songs/" + baseName(name) + ".ogg";
}

void Audio::applyMusicGain() {
    if (musicId_ != AudioEngine::INVALID_AUDIO_ID) AudioEngine::setVolume(musicId_, std::max(0.0f, std::min(1.0f, musicCur_ * musicVol_)));
}

void Audio::setMusicVolume(float v) { musicVol_ = std::max(0.0f, std::min(1.0f, v)); applyMusicGain(); }

void Audio::playMusic(const std::string& file, bool fadeIn) {
    if (file.empty() || file == "0" || muted_) return;
    if (musicId_ != AudioEngine::INVALID_AUDIO_ID && musicFile_ == file) return;        // ya suena
    stopMusic();
    const std::string path = songPath(file);
    if (!FileUtils::getInstance()->isFileExist(path)) { LOGI("AUDIO falta la cancion %s", path.c_str()); return; }
    musicCur_ = fadeIn ? 0.0f : 1.0f;
    musicTarget_ = 1.0f;
    musicId_ = AudioEngine::play2d(path, true, musicCur_ * musicVol_);
    musicFile_ = file;
    musicPaused_ = false;
    if (musicId_ == AudioEngine::INVALID_AUDIO_ID) { LOGI("AUDIO no se pudo reproducir %s", path.c_str()); return; }
    if (gamePaused_ || backgrounded_) { AudioEngine::pause(musicId_); musicPaused_ = true; }
    LOGI("AUDIO musica %s (id %d, volumen %.2f, fundido %d)", path.c_str(), musicId_, musicVol_, fadeIn ? 1 : 0);
}

void Audio::stopMusic() {
    if (musicId_ != AudioEngine::INVALID_AUDIO_ID) AudioEngine::stop(musicId_);
    musicId_ = AudioEngine::INVALID_AUDIO_ID; musicFile_.clear(); musicPaused_ = false;
}

void Audio::pauseMusic() {
    if (musicId_ == AudioEngine::INVALID_AUDIO_ID || musicPaused_) return;
    AudioEngine::pause(musicId_); musicPaused_ = true;
}

void Audio::resumeMusic() {
    if (musicId_ == AudioEngine::INVALID_AUDIO_ID || !musicPaused_ || backgrounded_) return;
    AudioEngine::resume(musicId_); musicPaused_ = false;
}

void Audio::effect(const std::string& name, float gain) {
    if (name.empty() || name == "0" || gain <= 0.0f || backgrounded_ || muted_) return;
    const std::string path = sfxPath(name);
    static std::map<std::string, bool> known;
    auto it = known.find(path);
    if (it == known.end()) {
        it = known.insert(std::make_pair(path, FileUtils::getInstance()->isFileExist(path))).first;
        if (!it->second) LOGI("AUDIO falta el efecto %s (se omite)", path.c_str());
    }
    if (!it->second) return;
    static int logOn = -1;                                      // debug.fl.audiolog 1: registra cada efecto (para probar sin oirlo)
    if (logOn < 0) { char v[PROP_VALUE_MAX] = {0}; logOn = (fl::dbgProp("debug.fl.audiolog", v) > 0 && v[0] == '1') ? 1 : 0; }
    const int id = AudioEngine::play2d(path, false, std::min(1.0f, gain) * sfxVol_);
    if (id != AudioEngine::INVALID_AUDIO_ID) ++effectsPlayed_;
    if (logOn) LOGI("AUDIO efecto %s gain=%.2f -> %s", path.c_str(), gain, id != AudioEngine::INVALID_AUDIO_ID ? "ok" : "RECHAZADO");
}

void Audio::loadSettings() {
    auto ud = UserDefault::getInstance();
    musicVol_ = std::max(0.0f, std::min(1.0f, ud->getFloatForKey("fl_musvol", 0.7f)));
    sfxVol_ = std::max(0.0f, std::min(1.0f, ud->getFloatForKey("fl_sfxvol", 1.0f)));
}

void Audio::saveSettings() const {
    auto ud = UserDefault::getInstance();
    ud->setFloatForKey("fl_musvol", musicVol_);
    ud->setFloatForKey("fl_sfxvol", sfxVol_);
    ud->flush();
}

float Audio::volumeForDistance(float dist, float zoom) {
    const float radius = 0.9f * zoom + 300.0f;                  // PlayLayer::getSoundVolumeForObject: [verificado]
    const float d = std::fabs(dist);
    if (d < radius) { const float v = 1.0f - d / radius; return v > 0.0f ? v : 0.0f; }
    return 0.0f;
}

void Audio::effectAt(const std::string& name, const Vec2& pos, const Vec2& viewCenter, float zoom) {
    effect(name, volumeForDistance(pos.distance(viewCenter), zoom));
}

void Audio::playLoop(const std::string& id, const std::string& name, float gain, bool fadeIn, bool isBG) {
    if (name.empty() || name == "0" || muted_) return;
    stopLoop(id, false);
    const std::string path = songPath(name);
    if (!FileUtils::getInstance()->isFileExist(path)) { LOGI("AUDIO falta el bucle %s", path.c_str()); return; }
    Loop l;
    l.gain = std::max(0.0f, std::min(1.0f, gain)); l.isBG = isBG;
    l.cur = fadeIn ? 0.0f : 1.0f; l.target = 1.0f;
    const float g = l.cur * l.gain * (isBG ? musicVol_ : sfxVol_);
    l.id = AudioEngine::play2d(path, true, g);
    if (l.id == AudioEngine::INVALID_AUDIO_ID) return;
    if (gamePaused_ || backgrounded_) AudioEngine::pause(l.id);
    loops_[id] = l;
    LOGI("AUDIO bucle '%s' = %s (id %d)", id.c_str(), path.c_str(), l.id);
}

void Audio::stopLoop(const std::string& id, bool fadeOut) {
    auto it = loops_.find(id);
    if (it == loops_.end()) return;
    if (fadeOut) { it->second.target = 0.0f; it->second.stopAfter = true; return; }
    AudioEngine::stop(it->second.id);
    loops_.erase(it);
}

void Audio::stopAllLoops() {
    for (auto& kv : loops_) AudioEngine::stop(kv.second.id);
    loops_.clear();
}

const char* Audio::materialName(int m) {
    switch (m) {                                                // PlayerEffectsManager::typeToSound: [verificado]
        case 1: return "footstep_dirt";
        case 2: return "footstep_wood";
        case 3: case 5: return "footstep_grass";
        case 4: return "footstep_snow";
        default: return "footstep_dirt";
    }
}

void Audio::footstepsStart() {
    if (stepsOn_) return;
    stepsOn_ = true; stepTimer_ = kStepFirst;                   // PlayerEffectsManager::playFootsteps
}

void Audio::footstepsStop() { stepsOn_ = false; stepTimer_ = 0; }

void Audio::pauseAll() {
    gamePaused_ = true;
    pauseMusic();
    for (auto& kv : loops_) AudioEngine::pause(kv.second.id);
}

void Audio::resumeAll() {
    gamePaused_ = false;
    resumeMusic();
    if (!backgrounded_) for (auto& kv : loops_) AudioEngine::resume(kv.second.id);
}

void Audio::onBackground() {
    if (backgrounded_) return;
    backgrounded_ = true;
    AudioEngine::pauseAll();
}

void Audio::onForeground() {
    if (!backgrounded_) return;
    backgrounded_ = false;
    AudioEngine::resumeAll();
    if (gamePaused_) {                                          // lo que el juego tenia en pausa sigue en pausa
        if (musicId_ != AudioEngine::INVALID_AUDIO_ID) { AudioEngine::pause(musicId_); musicPaused_ = true; }
        for (auto& kv : loops_) AudioEngine::pause(kv.second.id);
    }
}

void Audio::stopAll() {
    AudioEngine::stopAll();
    musicId_ = AudioEngine::INVALID_AUDIO_ID; musicFile_.clear(); musicPaused_ = false;
    loops_.clear();
    stepsOn_ = false; stepTimer_ = 0; gamePaused_ = false;
}

void Audio::update(float dt) {
    if (musicId_ != AudioEngine::INVALID_AUDIO_ID && musicCur_ != musicTarget_) {
        const float step = dt / kFadeSec;
        musicCur_ = musicCur_ < musicTarget_ ? std::min(musicTarget_, musicCur_ + step) : std::max(musicTarget_, musicCur_ - step);
        applyMusicGain();
    }
    for (auto it = loops_.begin(); it != loops_.end();) {
        Loop& l = it->second;
        if (l.cur != l.target) {
            const float step = dt / kFadeSec;
            l.cur = l.cur < l.target ? std::min(l.target, l.cur + step) : std::max(l.target, l.cur - step);
            AudioEngine::setVolume(l.id, l.cur * l.gain * (l.isBG ? musicVol_ : sfxVol_));
        }
        if (l.stopAfter && l.cur <= 0.0f) { AudioEngine::stop(l.id); it = loops_.erase(it); } else ++it;
    }
    if (stepsOn_ && !gamePaused_) {
        stepTimer_ += dt;
        if (stepTimer_ >= kStepPeriod) {
            stepTimer_ = 0;
            int n;
            do { n = static_cast<int>(std::round(rnd01() * 2.0f)) + 1; } while (n == lastStep_);     // nunca repite el anterior
            lastStep_ = n;
            char buf[48];
            snprintf(buf, sizeof buf, "%s_%02d", materialName(material_), n);
            effect(buf, 1.0f);
        }
    }
}

}  // namespace fl
