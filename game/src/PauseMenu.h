// Menu de pausa de la 1.9c (PauseLayer + ItemSelectLayer + OptionsLayer), reconstruido del binario y de las capturas
// de capturas de referencia del juego original (ver docs/DEV_NOTES.md, Milestone 20, sección A). Estructura VERIFICADA: capa negra alfa 200, botones Play/Replay/Menu,
// boton de sonido (abre OptionsLayer), conmutador "UI", pestanas Items/Character/Quests (solo Items tiene contenido), y en Items:
// 3 ranuras, tira de objetos usables en paginas de 5 con flechas, caja de descripcion, tocar = describir, tocar otra vez = equipar,
// arrastrar a una ranura = mover/intercambiar. Las POSICIONES se midieron sobre la captura 3 (supuestos de +-3 px).
#pragma once

#include "Items.h"
#include "cocos2d.h"

#include <functional>
#include <string>
#include <vector>

namespace fl {

class PauseMenu : public cocos2d::LayerColor {
public:
    struct Hooks {
        std::function<void()> resume;          // Play_Btn: PauseLayer::onResume:
        std::function<void()> restart;         // confirmado el aviso "Restart Level"
        std::function<void()> quit;            // confirmado el aviso "Quit Game"
        std::function<void()> toggleUI;        // "UI": PauseLayer::hideUI
        std::function<void()> slotsChanged;    // las ranuras rapidas cambiaron
    };
    static PauseMenu* create(Progress* p, std::function<std::string(const std::string&)> icon, const Hooks& h);
    bool init(Progress* p, std::function<std::string(const std::string&)> icon, const Hooks& h);
    bool alertOpen() const { return alert_ != nullptr; }

    // Etiquetas (tags) de los hijos, para el bot de pruebas
    enum Tag { kPlay = 1, kReplay = 2, kMenu = 3, kSound = 4, kUI = 5, kTab1 = 11, kTab2 = 12, kTab3 = 13, kArrowL = 14, kArrowR = 15,
               kOptExit = 16, kSlot = 31, kItem = 100 };

private:
    enum PressKind { kPNone, kPTab, kPButton, kPArrow, kPStrip, kPSlot };
    void buildButtons();
    void buildItemsTab();
    void showTab(int t);
    void refreshStrip();
    void refreshSlots();
    void selectItem(const std::string& id);
    void setDescription(const std::string& id);
    void setPage(int pg, bool animate);
    void commitSlots();
    void openOptions();
    void closeOptions();
    void updateSlider(int i);
    void openAlert(bool quit);
    bool onBegan(const cocos2d::Vec2& p);
    void onMoved(const cocos2d::Vec2& p);
    void onEnded(const cocos2d::Vec2& p);
    int hitTab(const cocos2d::Vec2& p) const;
    int hitButton(const cocos2d::Vec2& p) const;
    int hitSlot(const cocos2d::Vec2& p) const;
    int hitStrip(const cocos2d::Vec2& p) const;
    bool equipped(const std::string& id) const;
    std::string titleFor(const std::string& id) const;

    Progress* prog_ = nullptr;
    std::function<std::string(const std::string&)> icon_;
    Hooks hooks_;
    cocos2d::Sprite* tabs_[3] = {nullptr, nullptr, nullptr};
    cocos2d::Node* itemsRoot_ = nullptr;
    cocos2d::Node* pages_ = nullptr;
    cocos2d::Node* dots_ = nullptr;
    cocos2d::Node* alert_ = nullptr;
    cocos2d::Node* options_ = nullptr;
    cocos2d::Sprite* slotFrame_[3] = {nullptr, nullptr, nullptr};
    cocos2d::Node* slotContent_[3] = {nullptr, nullptr, nullptr};
    cocos2d::Sprite* arrowL_ = nullptr;
    cocos2d::Sprite* arrowR_ = nullptr;
    cocos2d::Sprite* hover_ = nullptr;
    cocos2d::Node* descRoot_ = nullptr;
    std::string slots_[3];
    std::vector<std::string> ids_;
    std::string selected_;
    int tab_ = 1, page_ = 0, pageCount_ = 1;
    int press_ = kPNone, pressIdx_ = -1, optDrag_ = -1;
    bool dragging_ = false, alertQuit_ = false;
    cocos2d::Vec2 start_;
};

}  // namespace fl
