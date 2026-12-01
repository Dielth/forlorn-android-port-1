// Objetos, monedas y bloques destructibles, reconstruidos de BlockItem / ItemDropper / ItemManager / BlockDestructable (ver docs/DEV_NOTES.md, Milestone 13, análisis del binario).
//   - BlockItem: sprite del icono (ShopItems.plist: iconName, animationType, instant, scale). Animaciones: estatico, flotar, hundirse (cae a -0.2/fotograma)
//     y rebotar (los que suelta un enemigo: velocidad inicial x = +-(1 + [0,1)*2), y = 5 + [0,1)*3; gravedad * 0.8; x *= 0.98 por fotograma).
//   - Recoger: monedas (kItemCoin1/2/5/10/20) suman 1/2/5/10/20 al oro; kItemHealth cura 2 si falta salud; los unicos (kItemFireStance, kItemMelee,
//     kItemMelee3...) se apuntan como recogidos (no vuelven a aparecer), desbloquean su habilidad y llaman a su activationGroup.
//   - ItemDropper: 'single' suelta su objeto con probabilidad 'chance'; 'multiple' elige entre itemsToPickMin y itemsToPickMax de sus 'items' ponderando por 'chance'.
//   - BlockDestructable (tarros): vida 'health'; el danio del tipo que lo inmuniza no cuenta; al llegar a 0 se desvanece, llama a switchGroupID y suelta su dropItem.
// NO incluido: trozos de corazon (solo se cuentan), cofres/superContainer, sonido, efectos de destruccion por particulas.
#pragma once

#include "Collision.h"
#include "LevelData.h"
#include "cocos2d.h"

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace fl {

// Progreso que sobrevive entre niveles (GameManager: playerCoins, habilidades desbloqueadas, objetos unicos recogidos). Se guarda en UserDefault.
struct Progress {
    int coins = 0;
    bool fire = false, melee = false, melee3 = true;      // melee3 = true: el original lo vende en la tienda; la compra esta desbloqueada de forma local
    int heartPieces = 0;
    std::set<std::string> unique;
    std::map<std::string, int> inventory;                  // ItemManager: itemID -> cantidad (objetos comprados en la tienda)
    std::vector<std::string> quickSlots;                   // ItemManager::quickSlot1..3: objetos usables en el hueco rapido (el primero es el activo)
    bool itemTutShown = false;                             // GameManager::showItemTutorial_ (la ventana tutorial_item se muestra una vez)
    static bool isUsableItem(const std::string& id) { return id == "kItemHealthPotion" || id == "kItemTimeWarp" || id == "kItemElementalBomb"; }   // ShopItems.plist 'usable'
    // ItemManager::pickedUpNewItem: un usable nuevo va a la primera ranura libre (3 como maximo)
    void autoSlot(const std::string& id) {      // pickedUpNewItem:: primera ranura libre (las ranuras vacias son "" y se conservan)
        if (!isUsableItem(id)) return;
        for (const auto& q : quickSlots) if (q == id) return;
        for (auto& q : quickSlots) if (q.empty()) { q = id; return; }
        if (quickSlots.size() < 3) quickSlots.push_back(id);
    }
    int activeIdx = 0;                                       // ItemManager::activeQuickSlotNum - 1: ranura que muestra el boton del HUD
    std::string activeSlot() const {                         // quickSlotActive_: la ranura activa; si esta vacia, la primera con objeto
        if (activeIdx >= 0 && activeIdx < static_cast<int>(quickSlots.size()) && !quickSlots[static_cast<size_t>(activeIdx)].empty()) return quickSlots[static_cast<size_t>(activeIdx)];
        for (const auto& q : quickSlots) if (!q.empty()) return q;
        return std::string();
    }
    void consumeOne(const std::string& id) {
        auto it = inventory.find(id);
        if (it == inventory.end()) return;
        if (--it->second <= 0) { inventory.erase(it); for (auto& q : quickSlots) if (q == id) q.clear(); }
    }
    int itemCount(const std::string& id) const { auto it = inventory.find(id); return it == inventory.end() ? 0 : it->second; }
    // 'level' = "Level003"...: sin partida guardada se supone que se recogieron los objetos de los niveles anteriores
    static Progress load(const std::string& level);
    void save() const;
};

class ItemSystem {
public:
    ItemSystem();
    ~ItemSystem();                       // fuera de linea: Item es un tipo incompleto aqui
    struct Hooks {
        std::function<void(int)> addCoins;
        std::function<void(int)> heal;
        std::function<int()> health, maxHealth;
        std::function<void(const std::string& itemType, const std::string& title)> unique;     // objeto unico recogido
        std::function<void(const std::string& group)> callGroup;
        std::function<bool(const std::string& key)> isPicked;
        std::function<void(const std::string& key)> markPicked;
        std::function<cocos2d::Size(const BlockDef&)> frameSize;
        std::function<void(const BlockDef*, float)> fadeSprite;                               // desvanece (y oculta) el sprite de un bloque
        std::function<void(const std::string&)> log;
        std::function<void(const std::string& name, const cocos2d::Vec2& pos)> sound;        // efecto de sonido en el mundo (tarros: pot_shatter)
    };
    void build(const LevelDef& level, cocos2d::Node* parent, const CollisionWorld* world, const Hooks& hooks);
    void update(float dtFrames, const Box& playerBox);
    void reset(const LevelDef& level);                   // al reaparecer: los objetos colocados reaparecen (salvo unicos recogidos) y los destructibles se reparan
    // ItemDropper::spawnItemsAtPosition: suelta lo que corresponda segun el dropper en 'pos'
    void drop(const DropDef& d, const cocos2d::Vec2& pos);
    // Golpe (melee: ranged = false) o proyectil sobre los destructibles. Devuelve 0 = nada, 1 = danio, 2 = rechazado, 3 = rechazado (inmune a distancia)
    int hit(const Box& rect, int damage, int type, bool ranged);
    int itemCount() const { return static_cast<int>(items_.size()); }
    int activeItems() const;
    int destructibles() const { return static_cast<int>(dests_.size()); }
    // PlayLayer::willHitEnemy: tambien cuenta el registro 'especial' (myType 9 y 10: interruptores y destructibles); aqui los destructibles sin romper
    bool willHit(const Box& rect) const { for (const auto& t : dests_) if (!t.broken && overlap(rect, t.box)) return true; return false; }
    int brokenCount() const { return broken_; }
    int pickedCount() const { return picked_; }

private:
    static bool overlap(const Box& a, const Box& b) { return a.l < b.r && a.r > b.l && a.b < b.t && a.t > b.b; }
    struct Item;
    struct Dest {
        const BlockDef* d = nullptr;
        Box box{0, 0, 0, 0};
        float health = 1;
        int immunity = 5;
        bool broken = false;
    };
    struct ShopInfo { std::string icon, anim, title; bool instant = false; float scale = 1.0f; };
    void loadShop();
    const ShopInfo* shop(const std::string& type) const;
    Item* spawn(const ItemDef& def, const cocos2d::Vec2& pos, bool dropped);
    void pickup(Item& it);
    void select(const DropDef& d, std::vector<const ItemDef*>& out);
    cocos2d::Node* parent_ = nullptr;
    const CollisionWorld* world_ = nullptr;
    Hooks hooks_;
    std::vector<std::unique_ptr<Item>> items_;
    std::vector<Dest> dests_;
    std::map<std::string, ShopInfo> shop_;
    bool shopLoaded_ = false;
    int broken_ = 0, picked_ = 0;
};

}  // namespace fl
