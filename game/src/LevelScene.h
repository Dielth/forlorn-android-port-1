// Hito 1: render estatico de un nivel desde sus datos (capas en el orden del indice de lote), camara
// arrastrable con zoom por pellizco y superposicion de depuracion (colision / NPC / triggers).
// Aun sin jugador, fisica ni IA: esas partes dependen del analisis del binario original.
#pragma once

#include "Audio.h"
#include "Checkpoints.h"
#include "Collision.h"
#include "Controls.h"
#include "Enemies.h"
#include "Items.h"
#include "Moving.h"
#include "Movable.h"
#include "Locks.h"
#include "Shaky.h"
#include "Rolling.h"
#include "Spotlight.h"
#include "Fireflies.h"
#include "LevelData.h"
#include "Particles.h"
#include "Player.h"
#include "Projectiles.h"
#include "Shop.h"
#include "Traps.h"
#include "Triggers.h"
#include "cocos2d.h"

class LevelScene : public cocos2d::Scene, public fl::TriggerHost {
public:
    static cocos2d::Scene* createScene(const std::string& levelName);
    static cocos2d::Scene* createBackdrop(const std::string& levelName);     // MenuSceneBackground: el nivel dibujado sin jugador ni HUD (fondo del titulo)
    bool init(const std::string& levelName);
    void update(float dt) override;

    // fl::TriggerHost (acciones que piden los triggers)
    void cameraZoom(int level, bool instant, float duration) override;
    void cameraOffset(const cocos2d::Vec2& off, bool instant, float duration) override;
    void cameraLock(const cocos2d::Vec2& pos, int type, bool instantMove) override;
    void cameraUnlock(bool instantMove) override;
    void cameraLimit(int which, float value) override;
    void cameraShake(float duration, const cocos2d::Vec2& strength) override;
    void setSafeSpot(const cocos2d::Vec2& p) override;
    void playerFell() override;
    void exitLevel(bool dontMove) override;
    void teleport(const cocos2d::Vec2& p, bool fade) override;
    void aiCommand(const std::string& targetGroup, const std::string& commandGroup) override;
    void soundEvent(const fl::TriggerDef& d) override;
    void shadowToggle(bool on, int opacity, bool fade) override;             // TriggerEventToggleShadow
    void startDialog(const fl::TriggerDef& d) override;
    void cameraMove(const fl::TriggerDef& d) override;                       // TriggerCameraMove
    void stopCameraMove(const fl::TriggerDef& d) override;                   // TriggerEventStopCameraMove
    void tutorialPopup(const fl::TriggerDef& d) override;                    // TETutorialPopup                      // TriggerDialog -> DialogLayer                      // TriggerEventSound
    void showDialog(const std::string& textGroup, float duration);          // AICommandDialog: globo de texto con fundido

private:
    // ---- camara (PlayLayer::updateCamera:). zoomLevel -> escala = 1 - 0.00313 * zoomLevel; seguimiento con suavizado
    // 1/5 (x) y 1/20 (y) por fotograma; limites izq/abajo siempre (0 por defecto), der/arriba solo si != 0.
    struct Tween { float from = 0, to = 0, t = 0, dur = 0; bool active = false; };
    void updateCamera(float dtFrames, bool snap);
    void updatePlayerShadow();                                    // Player::updateShadow: sombra del jugador sobre el suelo
    cocos2d::Sprite* playerShadow_ = nullptr;                     // shadowTest (character_shadow.png)
    static float tweenStep(Tween& tw, float cur, float dtSec);
    Tween zoomTw_, offXTw_, offYTw_;
    float zoomLevel_ = 0, zoomTarget_ = 0, offX_ = 0, offY_ = 0;
    float limL_ = 0, limR_ = 0, limT_ = 0, limB_ = 0;
    bool camLocked_ = false;
    int camLockType_ = 0;
    cocos2d::Vec2 camLockPos_, camBL_;          // camBL_: esquina inferior izquierda de la vista (con zoom)
    bool camInit_ = false;
    // ---- camara guiada (PlayLayer::startCameraMove:FromTrigger:Skippable: / finishCameraMove / skipCameraMove; ver docs/DEV_NOTES.md, Milestone 24)
    struct CamStep { float delay = 0, dur = 0; std::string group, ease; bool move = false, ret = false; cocos2d::Vec2 to; };
    struct CamMove {
        bool active = false, paused = false, skipping = false, fading = false;
        const fl::TriggerDef* d = nullptr;
        std::vector<CamStep> steps; size_t idx = 0; int phase = 0; float t = 0;
        cocos2d::Vec2 pos, from;
    } camMove_;
    unsigned camGen_ = 0;                                         // cambia cada vez que arranca una camara guiada (una llamada de grupo puede encadenar la siguiente)
    cocos2d::LayerColor *barTop_ = nullptr, *barBottom_ = nullptr;
    cocos2d::Label* skipBtn_ = nullptr;
    bool barsOn_ = false;
    void stanceSwitchEffect(fl::Stance now);                      // Player::switchStance: rafaga de particulas + resplandor del elemento
    void updateCamMove(float dtSec);
    void endCamMove(bool viaFade);
    void showBars(bool on);
    void skipCamMove();
    bool camFrozen() const { return camMove_.active && camMove_.d && camMove_.d->cinematic; }
    float shakeT_ = 0;
    cocos2d::Vec2 shakeStr_;
    // ---- estado de jugador / nivel
    cocos2d::Vec2 safeSpot_;
    bool playerLocked_ = false, levelDone_ = false;
    cocos2d::LayerColor* fade_ = nullptr;
    void fadeAndRun(float outSec, float inSec, const std::function<void()>& mid);

    // ---- pausa / ventanas modales (PlayLayer::pauseGame / resumeGame) y boton de accion (ActionButton)
    std::string levelName_;
    bool paused_ = false;
    fl::CheckpointSystem checkpoints_;
    bool savedCp_ = false, savedCpFire_ = false;       // punto de control guardado de una partida anterior
    cocos2d::Vec2 savedCpPos_;
    int respawnStance_ = -1;                           // -1 no cambiar; 0 Hielo; 1 Fuego (Player::setLastStance: del ultimo punto de control)
    int airFrames_ = 0, landIdx_ = 0;                  // sonido de aterrizaje (Land1/Land2 alternados)
    void sfx(const std::string& name, const cocos2d::Vec2& at);
    void resetWorld();
    // ---- ventana de tutorial (TutorialPopup) y objetos usables (hueco rapido)
    cocos2d::Node* tut_ = nullptr;
    cocos2d::Sprite* slotIcon_ = nullptr;
    cocos2d::Label* slotCount_ = nullptr;
    std::string slotShown_;
    int slotCountShown_ = -1;
    float warpScale_ = 1.0f, warpT_ = 0;                 // GameManager::updateGlobalTimeWarp: (0,5 durante 8 s)
    void showTutorial(const std::string& image, const std::string& callGroup);
    void closeTutorial(const std::string& callGroup);
    void updateQuickSlotHud();
    void useQuickItem();
    std::string iconForItem(const std::string& id);
    std::map<std::string, std::string> itemIcons_;
    // DialogLayer: paginas de texto con fundido; un toque muestra todo el texto y despues pasa a la siguiente
    struct Dialog { cocos2d::Node* root = nullptr; cocos2d::Label* text = nullptr; cocos2d::Sprite *arrow = nullptr, *square = nullptr; std::vector<std::string> pages; size_t idx = 0; bool fadeDone = false; std::string endCall, callGroup; };
    Dialog dlg_;
    void dialogShowPage();
    void dialogTap();
    void dialogClose();                                 // PlayLayer::resetLevel: al morir, todo lo que no tiene skipReset vuelve a su estado inicial   // efecto del mundo con volumen por distancia a la vista
    fl::Stance lastStance_ = fl::Stance::Frost;
    cocos2d::Node* modal_ = nullptr;
    cocos2d::Sprite* actionBtn_ = nullptr;
    std::vector<const fl::TriggerDef*> shops_;          // TriggerShop del nivel (ActionTrigger)
    const fl::TriggerDef* activeShop_ = nullptr;        // PlayLayer::activeActionTrigger_
    void openShop(const fl::TriggerDef& t);
    void openPause();
    void closePause();
    void updateActionButton();
    bool actionTap();
    void syntheticTap(const cocos2d::Vec2& gl);
    void syntheticTouch(const cocos2d::Vec2& gl, bool down);                   // pulsar / soltar (id 98) para el bot de pruebas
    // Abanico de objetos del HUD (ControlLayer::showItemSelectMenu / hideItemSelectMenu / releasedItemTouch:)
    cocos2d::Node* fanRoot_ = nullptr;
    cocos2d::Node* fan_[3] = {nullptr, nullptr, nullptr};
    bool fanOpen_ = false;
    int fanSel_ = 0;
    float fanScale_ = 1.0f;                                                    // CCScheduler::setTimeScale mientras esta abierto
    cocos2d::Vec2 fanTarget(int n) const;
    int fanPick(const cocos2d::Vec2& p) const;
    void openFan();
    void closeFan(bool activate);
    void updateFan();
    void botModal(float dtFrames);
    // fondo del titulo y fin de nivel (EndLevelLayer)
    static bool backdropNext_;
    bool backdrop_ = false;
    void applyBackdrop();
    void showEndLevel();
    int levelNumber() const;

    struct BotSeg { bool l = false, r = false, j = false, a = false, s = false, m = false, f = false, b = false, i = false, h = false, ah = false; int dash = 0, tapTag = -1, k = 0; float frames = 0; };
    void parseBot(const std::string& s);
    fl::CollisionWorld collision_;
    fl::ParticleBlocks pblocks_;
    fl::Weather weather_;
    fl::ViewInfo currentView() const;
    fl::TriggerSystem triggers_;
    fl::EnemyManager enemies_;
    fl::ItemSystem items_;
    fl::Progress progress_;
    cocos2d::Label* coinLabel_ = nullptr;
    cocos2d::Sprite* coinIcon_ = nullptr;
    int shownCoins_ = -1;
    float itemTextT_ = -1;
    cocos2d::Label* itemText_ = nullptr;
    void updateCoins();
    void showItemText(const std::string& title);
    fl::ProjectileSystem projectiles_;
    fl::TrapSystem traps_;
    cocos2d::Sprite* bossBar_ = nullptr;                       // ControlLayer::bossHealthBar
    float bossBarScale_ = 1.0f;
    static constexpr float kBossBarW = 140.0f;
    fl::MovingBlocks moving_;
    fl::MovableBlocks movables_;
    fl::CombinationLocks locks_;
    fl::ShakyBlocks shaky_;
    fl::RollingBlocks rolling_;
    fl::FireflySystem fireflies_;
    fl::Spotlight spot_;                                                    // sombras (enableShadowMode): FLSpotLight
    std::map<std::string, std::vector<int>> spawnGroups_;     // grupo -> indices de bloques que aparecen al llamarlo
    void spawnGroupCall(const std::string& g, int mode);
    std::map<const fl::BlockDef*, cocos2d::Sprite*> spriteOf_;
    std::vector<cocos2d::Sprite*> hearts_;
    int shownHealth_ = -1;
    void updateHearts();
    cocos2d::Vec2 respawnPos_;
    float bounceCd_ = 0;
    std::vector<cocos2d::Vec2> explorePts_;
    struct SwitchRt { const fl::BlockDef* def; fl::Box box; bool on; };
    std::vector<SwitchRt> switches_;      // bloques 'switch': se activan al golpearlos con el ataque cuerpo a cuerpo
    // true si activo algun interruptor. ranged: golpe de proyectil (Switch::activateSwitch: se ignora si el interruptor es immuneToRanged); type 0/1 bolas, 2/3 espada
    bool hitSwitches(const fl::Box& rect, bool ranged = false);
    bool fxLog_ = false;
    fl::Player player_;
    fl::Controls* controls_ = nullptr;
    bool freeCam_ = false, playerReady_ = false;
    std::vector<BotSeg> bot_;
    size_t botIdx_ = 0;
    float botT_ = 0;
    bool botStarted_ = false;
    unsigned frame_ = 0;
    struct Sheet { bool ok = false; float comp = 1.0f; std::string plist; };
    Sheet loadSheet(const std::string& name);
    cocos2d::Node* batchNode(const std::string& layer, const std::string& sheet);
    cocos2d::Node* mgBatch(const std::string& sheet);
    void updateParallax();
    cocos2d::Sprite* makeSprite(const fl::BlockDef& b, const Sheet& sh);
    void buildDebugOverlay();
    void setCamera(const cocos2d::Vec2& center, float zoom);
    void updateHud();

    fl::LevelDef level_;
    cocos2d::Node* world_ = nullptr;
    cocos2d::Node* mgLayer_ = nullptr;       // middleParallax: elementos 'mg' con paralaje (PlayLayer::createParallax / getParallaxPositionFrom:Type:)
    std::map<std::string, cocos2d::Node*> mgBatches_;
    cocos2d::Node* debug_ = nullptr;
    cocos2d::Label* hud_ = nullptr;
    std::map<std::string, Sheet> sheets_;
    std::map<std::pair<std::string, std::string>, cocos2d::Node*> batches_;
    std::map<std::string, int> lastIndexOfLayer_;
    cocos2d::Vec2 cam_;
    float zoom_ = 1.0f;
    bool showDebug_ = false;
    int sprites_ = 0, missingFrames_ = 0, missingSheets_ = 0, skippedParticles_ = 0, unmappedBatches_ = 0, skippedNoSheet_ = 0;
    double loadMs_ = 0;
};
