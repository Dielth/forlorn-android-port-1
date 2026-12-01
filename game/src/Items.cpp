#include "Items.h"
#include "SaveSlot.h"

#include "Particles.h"

#include <android/log.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

USING_NS_CC;

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FLGAME", __VA_ARGS__)

namespace fl {

namespace {
float rnd01() { return static_cast<float>(std::rand()) / (static_cast<float>(RAND_MAX) + 1.0f); }
std::string progressKey() { return slotPrefix() + "fl_progress_v1"; }     // ranura 0 = clave antigua
}  // namespace

// ---------------------------------------------------------------- progreso

Progress Progress::load(const std::string& level) {
    Progress p;
    auto ud = UserDefault::getInstance();
    const std::string s = ud ? ud->getStringForKey(progressKey().c_str(), "") : "";
    if (!s.empty()) {
        int fire = 0, melee = 0, melee3 = 1, hp = 0, coins = 0, n = 0;
        if (sscanf(s.c_str(), "%d;%d;%d;%d;%d;%n", &coins, &fire, &melee, &melee3, &hp, &n) >= 5) {
            p.coins = coins; p.fire = fire != 0; p.melee = melee != 0; p.melee3 = melee3 != 0; p.heartPieces = hp;
            std::string rest = s.substr(static_cast<size_t>(std::max(0, n)));
            std::string inv, slots, flags;
            const size_t bar = rest.find('|');
            if (bar != std::string::npos) {                       // "unicos|inventario|ranuras|banderas"
                std::string tail = rest.substr(bar + 1); rest = rest.substr(0, bar);
                const size_t b2 = tail.find('|');
                inv = tail.substr(0, b2);
                if (b2 != std::string::npos) {
                    std::string t2 = tail.substr(b2 + 1);
                    const size_t b3 = t2.find('|');
                    slots = t2.substr(0, b3);
                    if (b3 != std::string::npos) flags = t2.substr(b3 + 1);
                }
            }
            { size_t q = 0; while (q < slots.size()) { size_t e = slots.find(',', q); if (e == std::string::npos) e = slots.size(); if (p.quickSlots.size() < 3) p.quickSlots.push_back(slots.substr(q, e - q)); q = e + 1; } }
            p.itemTutShown = flags.find("tut") != std::string::npos;
            { const size_t a = flags.find("act"); if (a != std::string::npos && a + 3 < flags.size()) p.activeIdx = flags[a + 3] - '0'; }
            size_t pos = 0;
            while (pos < rest.size()) {
                size_t e = rest.find(',', pos);
                if (e == std::string::npos) e = rest.size();
                if (e > pos) p.unique.insert(rest.substr(pos, e - pos));
                pos = e + 1;
            }
            pos = 0;
            while (pos < inv.size()) {                          // "id:n,id:n"
                size_t e = inv.find(',', pos);
                if (e == std::string::npos) e = inv.size();
                const std::string ent = inv.substr(pos, e - pos);
                const size_t colon = ent.rfind(':');
                if (colon != std::string::npos && colon > 0) p.inventory[ent.substr(0, colon)] = atoi(ent.c_str() + colon + 1);
                pos = e + 1;
            }
        }
    } else {                                           // sin partida: se supone la progresion normal (Level002 con Fuego, Level003 con melee...)
        p.coins = 1000;                                // GameManager::createNewSaveInSlot:WithName: fija playerCoins_ = 1000 en la partida nueva [V]
        int n = 1;
        if (level.size() > 5) n = atoi(level.c_str() + level.size() - 3);
        if (level == "LevelCave") n = 6;
        p.fire = n >= 2; p.melee = n >= 3;
        if (p.fire) p.unique.insert("kItemFireStance");
        if (p.melee) p.unique.insert("kItemMelee");
    }
    return p;
}

void Progress::save() const {
    auto ud = UserDefault::getInstance();
    if (!ud) return;
    std::string u;
    for (const auto& k : unique) { if (!u.empty()) u += ","; u += k; }
    char head[96];
    snprintf(head, sizeof head, "%d;%d;%d;%d;%d;", coins, fire ? 1 : 0, melee ? 1 : 0, melee3 ? 1 : 0, heartPieces);
    std::string inv;
    for (const auto& kv : inventory) { if (kv.second <= 0) continue; if (!inv.empty()) inv += ","; inv += kv.first + ":" + std::to_string(kv.second); }
    std::string slots;
    for (size_t qi = 0; qi < quickSlots.size(); ++qi) { if (qi) slots += ","; slots += quickSlots[qi]; }
    ud->setStringForKey(progressKey().c_str(), std::string(head) + u + "|" + inv + "|" + slots + "|" + (itemTutShown ? "tut" : "") + std::string("act") + std::to_string(activeIdx));
    ud->flush();
}

// ---------------------------------------------------------------- objetos

struct ItemSystem::Item {
    ItemDef def;
    std::string key, icon, title;
    Sprite* sprite = nullptr;
    Vec2 pos, vel, base;
    int anim = 0;                    // 0 estatico, 2 flotar, 3 hundirse, 4 rebotar
    float w = 16, h = 16, t = 0;
    bool active = true, dropped = false, instant = false, onGround = false;
};

ItemSystem::ItemSystem() {}
ItemSystem::~ItemSystem() {}

void ItemSystem::loadShop() {
    if (shopLoaded_) return;
    shopLoaded_ = true;
    auto fu = FileUtils::getInstance();
    if (!fu->isFileExist("data/ShopItems.plist")) { LOGI("OBJETOS aviso: falta data/ShopItems.plist"); return; }
    ValueMap root = fu->getValueMapFromFile("data/ShopItems.plist");
    for (auto& kv : root) {
        if (kv.second.getType() != Value::Type::MAP) continue;
        const ValueMap& m = kv.second.asValueMap();
        ShopInfo s;
        auto g = [&](const char* k) { auto it = m.find(k); return it == m.end() ? std::string() : it->second.asString(); };
        s.icon = g("iconName"); s.anim = g("animationType"); s.title = g("title");
        s.instant = g("instant") == "1" || g("instant") == "true";
        const std::string sc = g("scale");
        if (!sc.empty()) s.scale = static_cast<float>(atof(sc.c_str()));
        shop_[kv.first] = s;
    }
}

const ItemSystem::ShopInfo* ItemSystem::shop(const std::string& type) const {
    auto it = shop_.find(type);
    return it == shop_.end() ? nullptr : &it->second;
}

void ItemSystem::build(const LevelDef& level, Node* parent, const CollisionWorld* world, const Hooks& hooks) {
    parent_ = parent; world_ = world; hooks_ = hooks;
    items_.clear(); dests_.clear(); broken_ = 0; picked_ = 0;
    loadShop();
    auto fu = FileUtils::getInstance();
    for (const std::string& f : {std::string("UISheet-hd.plist"), std::string("UISheet.plist")})
        if (fu->isFileExist(f)) { SpriteFrameCache::getInstance()->addSpriteFramesWithFile(f); break; }
    int placed = 0, already = 0;
    for (const auto& d : level.items) {
        const std::string key = (d.uniqueID != "0" && !d.uniqueID.empty()) ? d.uniqueID : d.type;
        if (hooks_.isPicked && hooks_.isPicked(key)) { ++already; continue; }      // PlayLayer::createItem: ya recogido -> no se crea
        if (spawn(d, d.pos, false)) ++placed;
    }
    int dst = 0;
    for (const auto& b : level.blocks) {
        if (b.type != "destructable") continue;
        Size sz = hooks_.frameSize ? hooks_.frameSize(b) : Size::ZERO;
        if (sz.width <= 0 || sz.height <= 0) continue;
        Dest t;
        t.d = &b;
        t.box = Box{b.pos.x - sz.width / 2, b.pos.y - sz.height / 2, b.pos.x + sz.width / 2, b.pos.y + sz.height / 2};
        t.health = std::max(1.0f, b.health);
        t.immunity = b.damageType == "Fire" ? 0 : (b.damageType == "Frost" ? 1 : 5);   // PlayLayer::getDamageTypeFromString:
        dests_.push_back(t);
        ++dst;
    }
    LOGI("OBJETOS colocados=%d ya_recogidos=%d destructibles=%d", placed, already, dst);
}

ItemSystem::Item* ItemSystem::spawn(const ItemDef& def, const Vec2& pos, bool dropped) {
    if (!parent_) return nullptr;
    const ShopInfo* si = shop(def.type);
    std::string icon = si && !si->icon.empty() ? si->icon : "";
    if (icon.empty() || icon == "-") icon = "item_none.png";
    auto fr = SpriteFrameCache::getInstance()->getSpriteFrameByName(icon);
    if (!fr) { LOGI("OBJETOS aviso: sin icono para %s (%s)", def.type.c_str(), icon.c_str()); return nullptr; }
    std::unique_ptr<Item> it(new Item());
    it->def = def;
    it->key = (def.uniqueID != "0" && !def.uniqueID.empty()) ? def.uniqueID : def.type;
    it->icon = icon;
    it->title = si ? si->title : "";
    it->instant = si ? si->instant : false;
    it->sprite = Sprite::createWithSpriteFrame(fr);
    if (!it->sprite) return nullptr;
    const float sc = si ? si->scale : 1.0f;
    it->sprite->setScale(sc);
    it->pos = it->base = pos;
    it->w = std::max(8.0f, it->sprite->getContentSize().width * sc);
    it->h = std::max(8.0f, it->sprite->getContentSize().height * sc);
    const std::string an = si ? si->anim : "";
    it->anim = an == "kItemAnimHover" ? 2 : (an == "kItemAnimSink" ? 3 : (an == "kItemAnimBounce" ? 4 : (an == "kitemAnimStatic" ? 1 : 0)));
    it->dropped = dropped;
    if (it->anim == 4) {                                                 // BlockItem::updateStartVelocity
        it->vel.x = (1.0f + rnd01() * 2.0f) * (rnd01() * 2.0f - 1.0f < 0 ? -1.0f : 1.0f);
        it->vel.y = 5.0f + rnd01() * 3.0f;
    } else if (it->anim == 3) it->vel.y = -0.2f;                         // runItemAnimation: hundirse
    it->sprite->setPosition(pos);
    parent_->addChild(it->sprite, 19900);
    items_.push_back(std::move(it));
    return items_.back().get();
}

int ItemSystem::activeItems() const {
    int n = 0;
    for (const auto& i : items_) n += i->active ? 1 : 0;
    return n;
}

void ItemSystem::update(float dt, const Box& pb) {
    const float df = std::min(5.0f, dt);
    for (auto& up : items_) {
        Item& it = *up;
        if (!it.active) continue;
        it.t += df;
        if (it.anim == 4 || it.anim == 3) {                              // BlockItem::update:
            if (it.anim == 4) it.vel.y -= 0.3f * 0.8f * df;              // gravedad * gravityMod (0.8): suposicion de la gravedad base 0.3
            it.vel.y = std::max(-7.0f, it.vel.y);
            it.vel.x = std::fabs(it.vel.x) > 0.05f ? it.vel.x * std::pow(0.98f, df) : 0.0f;
            if (world_) {
                const MoveResult rx = world_->moveX(it.pos, it.w, it.h, it.vel.x * df);
                if (rx.hitLeft || rx.hitRight) it.vel.x *= -0.5f;
                const MoveResult ry = world_->moveY(it.pos, it.w, it.h, it.vel.y * df, false);
                if (ry.landed && it.vel.y <= 0) { it.vel.y = 0; it.onGround = true; }
                else it.onGround = false;
            } else it.pos += it.vel * df;
            if (it.pos.y < it.base.y - 3000.0f) { it.active = false; it.sprite->setVisible(false); continue; }
        } else if (it.anim == 2) {                                       // flotar (kItemAnimHover): vaiven vertical (amplitud supuesta)
            it.pos.y = it.base.y + std::sin(it.t * 0.06f) * 4.0f;
        }
        it.sprite->setPosition(it.pos);
        if (overlap(Box{it.pos.x - it.w / 2, it.pos.y - it.h / 2, it.pos.x + it.w / 2, it.pos.y + it.h / 2}, pb)) pickup(it);
    }
    items_.erase(std::remove_if(items_.begin(), items_.end(), [](const std::unique_ptr<Item>& i) {
        if (i->active) return false;
        if (i->sprite) i->sprite->removeFromParent();
        return true;
    }), items_.end());
}

void ItemSystem::reset(const LevelDef& level) {
    for (auto& i : items_) if (i->sprite) i->sprite->removeFromParent();
    items_.clear();
    const Hooks h = hooks_;
    Node* p = parent_;
    const CollisionWorld* w = world_;
    build(level, p, w, h);
}

void ItemSystem::pickup(Item& it) {
    it.active = false;
    ++picked_;
    const std::string& t = it.def.type;
    int gold = 0;
    if (t == "kItemCoin1") gold = 1; else if (t == "kItemCoin2") gold = 2; else if (t == "kItemCoin5") gold = 5;
    else if (t == "kItemCoin10") gold = 10; else if (t == "kItemCoin20") gold = 20;
    if (gold > 0) { if (hooks_.addCoins) hooks_.addCoins(gold); }
    else if (t == "kItemHealth") {                                       // ItemManager::instantUse: si falta salud, +2
        const int hp = hooks_.health ? hooks_.health() : 0, mx = hooks_.maxHealth ? hooks_.maxHealth() : 0;
        if (hp < mx && hooks_.heal) hooks_.heal(std::min(2, mx - hp));
    } else if (!it.instant) {                                            // objeto unico / de inventario
        if (hooks_.markPicked) hooks_.markPicked(it.key);
        if (hooks_.unique) hooks_.unique(t, it.title);
    }
    if (hooks_.log) hooks_.log("recogido " + t + (gold > 0 ? " (+" + std::to_string(gold) + " oro)" : ""));
    if (gold > 0 || t == "kItemHealth") {                                // PlayLayer::pickupCoinAtPosition:Type: -> coinEffect.plist con el color de la gema
        if (auto ps = createParticle("coinEffect.plist")) {
            Color4F c(0.25f, 1.0f, 0.25f, 1.0f);
            if (t == "kItemCoin2") c = Color4F(0.0f, 0.5f, 1.0f, 1.0f);
            else if (t == "kItemCoin5") c = Color4F(1.0f, 0.5f, 0.0f, 1.0f);
            ps->setStartColor(c); ps->setEndColor(c);
            ps->setPositionType(ParticleSystem::PositionType::RELATIVE);
            ps->setPosition(it.pos);
            ps->setAutoRemoveOnFinish(true);
            if (parent_) parent_->addChild(ps, 19950);
        }
    }
    if (it.def.activationGroup != "0" && !it.def.activationGroup.empty() && hooks_.callGroup) hooks_.callGroup(it.def.activationGroup);   // BlockItem::pickup
    if (it.sprite) it.sprite->setVisible(false);
}

// ---------------------------------------------------------------- droppers

void ItemSystem::select(const DropDef& d, std::vector<const ItemDef*>& out) {
    if (!d.valid) return;
    if (!d.multiple) {                                                   // single: random() <= chance
        if (rnd01() <= d.item.chance) out.push_back(&d.item);
        return;
    }
    int n = d.maxPick;
    if (d.maxPick != d.minPick) {
        if (d.evenCount) n = static_cast<int>(std::lround(d.minPick + rnd01() * (d.maxPick - d.minPick)));
        else n = d.minPick + static_cast<int>(rnd01() * (d.maxPick - d.minPick + 1));
    }
    n = std::min(n, static_cast<int>(d.items.size()));
    std::vector<int> chosen;
    float used = 0;
    int guard = 0;
    while (static_cast<int>(chosen.size()) < n && ++guard < 400) {       // ItemDropper::getItemsToDrop: ruleta ponderada sin repetir
        const float r = rnd01();
        float cum = 0;
        const float denom = std::max(0.0001f, 1.0f - used);
        for (size_t i = 0; i < d.items.size(); ++i) {
            cum += d.items[i].chance / denom;
            if (r <= cum && std::find(chosen.begin(), chosen.end(), static_cast<int>(i)) == chosen.end()) {
                chosen.push_back(static_cast<int>(i));
                used += d.items[i].chance;
                break;
            }
        }
    }
    for (int i : chosen) {
        const DropDef& c = d.items[static_cast<size_t>(i)];
        if (c.multiple) select(c, out);
        else if (c.valid) out.push_back(&c.item);
    }
}

void ItemSystem::drop(const DropDef& d, const Vec2& pos) {
    std::vector<const ItemDef*> out;
    select(d, out);
    for (const ItemDef* it : out) {
        const std::string key = (it->uniqueID != "0" && !it->uniqueID.empty()) ? it->uniqueID : it->type;
        if (hooks_.isPicked && hooks_.isPicked(key) && it->uniqueID != "0") continue;      // isUniquePickedUp
        spawn(*it, pos, true);
    }
    if (hooks_.log && !out.empty()) hooks_.log("suelta " + std::to_string(out.size()) + " objeto(s)");
}

// ---------------------------------------------------------------- destructibles

int ItemSystem::hit(const Box& rect, int damage, int type, bool ranged) {
    for (auto& t : dests_) {
        if (t.broken || !overlap(rect, t.box)) continue;
        if (t.immunity == 0 && (type | 2) == 2) return 2;                // BlockDestructable::takeDamage: el tipo inmune no cuenta
        if (t.immunity == 1 && (type | 2) == 3) return 2;
        if (t.d->immuneToRanged && ranged && type < 2) return 3;
        t.health -= std::max(1, damage);
        if (t.health <= 0) {
            t.broken = true; ++broken_;
            if (hooks_.fadeSprite) hooks_.fadeSprite(t.d, 0.3f);
            if (hooks_.sound) hooks_.sound("pot_shatter", t.d->pos);          // BlockDestructable::destroyBlock: destroySound = pot_shatter
            if (t.d->drop.valid) drop(t.d->drop, t.d->pos);
            if (hooks_.log) hooks_.log("destructible roto en (" + std::to_string(static_cast<int>(t.d->pos.x)) + "," + std::to_string(static_cast<int>(t.d->pos.y)) + ")");
        }
        return 1;
    }
    return 0;
}

}  // namespace fl
