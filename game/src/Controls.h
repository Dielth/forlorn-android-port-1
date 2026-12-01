// Controles tactiles: D-pad (izquierda/derecha), salto y ataque, con los sprites originales de UISheet
// (Dpad_Btn, Jump_Btn, Attack_Btn y sus versiones _Dwn). La DISPOSICION de la cruceta y los botones es un supuesto
// (el codigo original la calcula en ControlLayer::initWithColor:). Esquema tactil VERIFICADO en el binario
// (ControlLayer::ccTouchBegan:): menuIcon (pausa) -> cruceta -> salto -> ataque -> hueco de objeto -> boton de accion
// del mundo -> CUALQUIER otro toque cambia de postura (pushButton:7). No existe un boton de postura.
#pragma once

#include "Player.h"
#include "cocos2d.h"

#include <map>

namespace fl {

class Controls : public cocos2d::Node {
public:
    static Controls* create(const cocos2d::Size& design);
    bool init(const cocos2d::Size& design);
    // Estado actual; los flancos (pulsacion) se consumen en cada llamada.
    PlayerInput poll();
    void setStanceAvailable(bool on) { stanceOn_ = on; }   // sin el Corazon de Fuego no hay postura que cambiar
    bool stanceAvailable() const { return stanceOn_; }
    // Pausa / tienda: con la interfaz desactivada se ignoran los toques y se sueltan los botones (ControlLayer::uiEnabled)
    void setEnabled(bool on);
    bool enabled() const { return enabled_; }
    cocos2d::Vec2 menuCenter() const { return menu_ ? menu_->getBoundingBox().origin + menu_->getBoundingBox().size * 0.5f : cocos2d::Vec2::ZERO; }
    bool consumeMenuTap() { const bool v = menuEdge_; menuEdge_ = false; return v; }   // toque en menuIcon (retrato): abre la pausa
    cocos2d::Vec2 itemCenter() const { return item_ ? item_->getPosition() : cocos2d::Vec2::ZERO; }
    bool consumeItemTap() { const bool v = itemEdge_; itemEdge_ = false; return v; }   // toque corto sobre el hueco de objeto (soltar dentro): usa el objeto activo
    // Abanico de objetos: mantener pulsado el hueco 0,2 s (ControlLayer::startItemTimer) lo abre; mover el dedo elige una ranura; soltar la activa
    bool consumeFanOpen() { const bool v = fanOpenEdge_; fanOpenEdge_ = false; return v; }
    bool fanOpen() const { return fanOpen_; }
    cocos2d::Vec2 fanPos() const { return fanPos_; }
    bool consumeFanRelease(cocos2d::Vec2& p) { const bool v = fanReleaseEdge_; fanReleaseEdge_ = false; p = fanReleasePos_; return v; }
    void update(float dt) override;
    // Boton de accion del mundo (ActionButton): el LevelScene lo coloca y Controls solo informa del toque
    void setActionRect(const cocos2d::Rect& r, bool active) { actionRect_ = r; actionOn_ = active; }
    bool consumeActionTap() { const bool v = actionEdge_; actionEdge_ = false; return v; }
    // Zona de pantalla reservada (p. ej. el interruptor de depuracion): sus toques no cambian de postura
    void setIgnoreRect(const cocos2d::Rect& r) { ignoreRect_ = r; }

private:
    enum Role { kNone = 0, kDpad = 1, kJump = 2, kAttack = 3, kMenu = 4, kItem = 5, kAction = 6, kIgnored = 7 };
    int roleAt(const cocos2d::Vec2& p) const;
    void refresh();
    void releaseAll();

    cocos2d::Sprite *dpad_ = nullptr, *jump_ = nullptr, *attack_ = nullptr, *menu_ = nullptr, *item_ = nullptr;
    std::map<int, int> roleOfTouch_;
    bool left_ = false, right_ = false, jumpHeld_ = false, jumpEdge_ = false, attackEdge_ = false;
    bool attackHeld_ = false, stanceEdge_ = false, stanceOn_ = true, enabled_ = true;
    bool menuEdge_ = false, itemEdge_ = false, actionEdge_ = false, actionOn_ = false;
    int itemTouch_ = -1;
    float itemHold_ = 0;
    bool fanOpen_ = false, fanOpenEdge_ = false, fanReleaseEdge_ = false;
    cocos2d::Vec2 fanPos_, fanReleasePos_;
    cocos2d::Rect actionRect_, ignoreRect_;
    std::map<int, float> dpadX_;                  // posicion x de cada dedo sobre el D-pad
    float clock_ = 0, lastTapT_ = -1;             // reloj propio para el doble toque (ControlLayer lastTouchDir_/timestamp)
    int lastTapDir_ = 0, dashEdge_ = 0;
};

}  // namespace fl
