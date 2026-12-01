// Tienda de la bruja (TriggerShop -> ActionButton -> FLShopLayer), reconstruida del binario (ver docs/DEV_NOTES.md, «Original HUD and the witch's shop: verification»).
// VERIFICADO en el binario: flujo, textos, umbral de confirmacion (precio >= 50), cuadricula de 3x2 (x = centro -135 / centro / centro +135,
// y = 203 la fila de arriba y 122 la de abajo, en 480x320), icono a +30 sobre su posicion, precio debajo (ancla (0.5,1), posicion (0,-2), escala 0.8),
// boton Comprar en (365, 66), zona de mensaje del tendero en (58, 96) de 200 de ancho con ancla (0,1), contador de oro a la derecha de x=270 y a y=282
// con escala 0.9 y color amarillo, capa interna desplazada (0,-5), fondo negro con alfa 150.
// NO verificado (propio): posicion del boton de salir, aspecto de las ventanas de aviso (el original usa un fotograma 'square01_001' que no esta en los datos),
// aspecto del precio, sonidos (OOT_Error.caf / unlock004.caf: pendientes con el audio).
#pragma once

#include "LevelData.h"
#include "cocos2d.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace fl {

// ItemInstance de la tienda: titulo, descripcion, icono y precio salen de ShopItems.plist (GameStoreManager::getSetupDictForItem:), salvo los
// objetos 'custom', que usan su propio diccionario del nivel.
struct ShopEntry {
    std::string itemID, uniqueID, title, desc, saleDesc, icon;     // icon vacio -> icon_none.png (ItemInstance::iconName)
    int price = 0, maxCount = 0;
    bool usable = false, consumable = false;                       // ShopItems.plist 'usable' / 'consumable'
    bool known = true;                                             // false: el identificador no existe en ShopItems.plist (restos de versiones anteriores: queda en blanco y a precio 0)
};

// 'inventory': reservado para elegir el rango (ItemManager::getRankForItem:, sin resolver); hoy se usa siempre el rango 1
std::vector<ShopEntry> buildShopEntries(const TriggerDef& t, const std::map<std::string, int>& inventory);

// Texto con etiquetas de color del juego (<cg> verde, <cy> amarillo, <cl> claro, <cr> rojo ... </c>): etiqueta BMFont con color por letra
cocos2d::Label* makeRichLabel(const std::string& text, const char* fntBase, float width, const cocos2d::Color3B& base, cocos2d::TextHAlignment align = cocos2d::TextHAlignment::LEFT);
// FLAlertLayer: ventana de aviso con titulo, mensaje y uno o dos botones (b2 vacio = solo b1). Botones: etiqueta kTagAlertOk (el unico / el segundo) y kTagAlertCancel (el primero si hay dos).
cocos2d::Node* buildAlert(const cocos2d::Size& vs, const std::string& title, const std::string& msg, const std::string& b1, const std::string& b2);
std::string stripColorTags(const std::string& s);

class ShopLayer : public cocos2d::LayerColor {
public:
    struct Host {
        std::function<int()> coins;
        std::function<bool(int)> withdraw;                          // GameManager::withdrawGold:
        std::function<int(const std::string& itemID)> itemCount;    // ItemManager::getItemCount:
        std::function<bool(const std::string& uniqueID)> isPicked;  // ItemManager::isItemPickedUp:
        std::function<void(const ShopEntry&)> addToInventory;       // ItemManager::addToInventory:
        std::function<void(const std::string& name)> sound;         // efecto de la interfaz (unlock004 al comprar)
        std::function<void()> closed;                               // FLShopLayer::closeShop
        std::function<void(const std::string&)> log;
    };
    static ShopLayer* create(const TriggerDef& trigger, std::vector<ShopEntry> entries, const Host& host);
    bool init(const TriggerDef& trigger, std::vector<ShopEntry> entries, const Host& host);
    void update(float dt) override;

    // Etiquetas de los hijos tocables (las usa el guion de pruebas)
    static constexpr int kTagBuy = 10, kTagExit = 11, kTagItem = 100, kTagAlertOk = 21, kTagAlertCancel = 22;

private:
    struct Slot {
        ShopEntry e;
        cocos2d::Node* node = nullptr;
        cocos2d::Sprite* icon = nullptr;
        bool soldOut = false;
    };
    static cocos2d::Vec2 itemPosition(int n);                       // FLShopLayer::itemPositionForNumber:
    void selectItem(int i);
    void deselect();
    void setIcon(Slot& s, const char* suffix);                      // "": normal, "_on": seleccionado, "_off": agotado
    void onBuy();
    void purchase(int i);
    void askPurchase(int i);
    void showAlert(int kind, const std::string& title, const std::string& msg, const std::string& b1, const std::string& b2);
    void closeAlert();
    void checkDeactivate(int i);
    void updateGold(bool instant);
    void closeShop();
    bool onTouchBegan(cocos2d::Touch* t);
    void onTouchEnded(cocos2d::Touch* t);
    int hitTest(const cocos2d::Vec2& p) const;                      // etiqueta tocable bajo el punto (0 = ninguna)

    Host host_;
    TriggerDef trigger_;
    std::vector<Slot> slots_;
    cocos2d::Node* inner_ = nullptr;
    cocos2d::Sprite *buy_ = nullptr, *exit_ = nullptr;
    cocos2d::Label *gold_ = nullptr, *message_ = nullptr;
    cocos2d::Node* alert_ = nullptr;
    int alertKind_ = -1, selected_ = -1, pressed_ = 0, shownGold_ = 0;
};

}  // namespace fl
