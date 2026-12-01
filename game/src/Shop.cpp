#include "Shop.h"

#include <android/log.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

USING_NS_CC;

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FLGAME", __VA_ARGS__)

namespace fl {

constexpr int ShopLayer::kTagBuy;
constexpr int ShopLayer::kTagExit;
constexpr int ShopLayer::kTagItem;
constexpr int ShopLayer::kTagAlertOk;
constexpr int ShopLayer::kTagAlertCancel;

namespace {

const char* kShopPlist = "data/ShopItems.plist";

std::string getStr(const ValueMap& m, const char* k) {
    auto it = m.find(k);
    return it == m.end() ? std::string() : it->second.asString();
}

SpriteFrame* frameByName(const std::string& n) { return SpriteFrameCache::getInstance()->getSpriteFrameByName(n); }

// Color de cada etiqueta de color del texto del juego. Los codigos <cg>/<cy>/<cl> salen del binario; los colores concretos son una estimacion.
Color3B tagColor(const std::string& tag, const Color3B& base) {
    if (tag == "cg") return Color3B(120, 255, 120);
    if (tag == "cy") return Color3B(255, 225, 70);
    if (tag == "cl") return Color3B(150, 210, 255);
    if (tag == "cr") return Color3B(255, 110, 100);
    return base;
}

// Texto -> cadena sin etiquetas + color de cada caracter (por punto de codigo UTF-8)
void parseTags(const std::string& s, const Color3B& base, std::string* plain, std::vector<Color3B>* colors) {
    Color3B cur = base;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '<') {
            const size_t e = s.find('>', i);
            if (e != std::string::npos && e - i <= 4) {
                const std::string tag = s.substr(i + 1, e - i - 1);
                if (tag == "/c") { cur = base; i = e; continue; }
                if (tag.size() == 2 && tag[0] == 'c') { cur = tagColor(tag, base); i = e; continue; }
            }
        }
        plain->push_back(s[i]);
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) colors->push_back(cur);     // un color por punto de codigo
    }
}

std::string iconVariant(const std::string& icon, const char* suffix) {
    if (!suffix[0]) return icon;
    std::string r = icon;
    const size_t p = r.rfind(".png");
    if (p != std::string::npos) r.replace(p, 4, std::string(suffix) + ".png");
    return r;
}

}  // namespace

std::string stripColorTags(const std::string& s) {
    std::string plain; std::vector<Color3B> c;
    parseTags(s, Color3B::WHITE, &plain, &c);
    return plain;
}

Label* makeRichLabel(const std::string& text, const char* fntBase, float width, const Color3B& base, TextHAlignment align) {
    std::string plain; std::vector<Color3B> colors;
    parseTags(text, base, &plain, &colors);
    Label* l = nullptr;
    auto fu = FileUtils::getInstance();
    for (const std::string& f : {std::string(fntBase) + "-hd.fnt", std::string(fntBase) + ".fnt"}) {
        if (!fu->isFileExist(f)) continue;
        l = Label::createWithBMFont(f, plain, align, static_cast<int>(width));
        if (l) break;
    }
    if (!l) { l = Label::createWithSystemFont(plain, "sans-serif", 12, Size(width, 0)); }     // defensivo
    if (!l) return nullptr;
    l->setColor(base);
    for (size_t i = 0; i < colors.size(); ++i) {
        if (colors[i] == base) continue;
        if (Sprite* sp = l->getLetter(static_cast<int>(i))) sp->setColor(colors[i]);
    }
    return l;
}

std::vector<ShopEntry> buildShopEntries(const TriggerDef& t, const std::map<std::string, int>& /*inventory*/) {
    std::vector<ShopEntry> out;
    ValueMap root;
    auto fu = FileUtils::getInstance();
    if (fu->isFileExist(kShopPlist)) root = fu->getValueMapFromFile(kShopPlist);
    for (const ShopItemDef& d : t.shopItems) {
        ShopEntry e;
        const bool custom = (d.type == "custom");
        if (custom) {
            // ItemInstance::createCustomItem: el diccionario del propio objeto (precio, maxCount, title, description, saleDescription, iconName)
            e.itemID = d.itemID.empty() ? d.type : d.itemID; e.uniqueID = d.uniqueID;
            e.title = d.title; e.desc = d.desc; e.saleDesc = d.saleDesc.empty() ? d.desc : d.saleDesc;
            e.icon = d.icon; e.price = d.price; e.maxCount = d.maxCount;
        } else {
            // ItemInstance::createItem: sin diccionario propio; GameStoreManager::getSetupDictForItem: -> ShopItems.plist[tipo] (con 'ranks': el rango "%02d")
            e.itemID = d.type;
            auto it = root.find(d.type);
            if (it == root.end() || it->second.getType() != Value::Type::MAP) {
                e.known = false;                    // sin diccionario: titulo y descripcion en blanco, precio 0, icono 'icon_none' (comportamiento del original)
            } else {
                const ValueMap& m = it->second.asValueMap();
                const ValueMap* dict = &m;
                auto rk = m.find("ranks");
                ValueMap rankMap;
                if (rk != m.end() && rk->second.getType() == Value::Type::MAP) {
                    // GameStoreManager::getSetupDictForItem: ranks["%02d" % ItemManager::getRankForItem:]. getRankForItem no se ha podido resolver: se usa el rango 1
                    // (kItemBag y kItemQuickBoots traen mas rangos, pero son unicos y quedan agotados al comprarse).
                    const char* key = "01";
                    auto r = rk->second.asValueMap().find(key);
                    if (r != rk->second.asValueMap().end() && r->second.getType() == Value::Type::MAP) { rankMap = r->second.asValueMap(); dict = &rankMap; }
                    else { dict = nullptr; e.known = false; }
                }
                if (dict) {
                    e.title = getStr(*dict, "title"); e.desc = getStr(*dict, "description");
                    e.saleDesc = getStr(*dict, "saleDescription"); if (e.saleDesc.empty()) e.saleDesc = e.desc;
                    e.icon = getStr(*dict, "iconName");
                    e.price = atoi(getStr(*dict, "price").c_str()); e.maxCount = atoi(getStr(*dict, "maxCount").c_str());
                    e.usable = getStr(*dict, "usable") == "1"; e.consumable = getStr(*dict, "consumable") == "1";
                    const std::string u = getStr(*dict, "unique");
                    if (u == "1" || u == "true") e.uniqueID = d.type;          // ItemInstance::initItem: un objeto unico sin uniqueID usa su itemID
                }
            }
        }
        out.push_back(e);
    }
    return out;
}

// ------------------------------------------------------------------------------------------------ ShopLayer

ShopLayer* ShopLayer::create(const TriggerDef& trigger, std::vector<ShopEntry> entries, const Host& host) {
    auto s = new (std::nothrow) ShopLayer();
    if (s && s->init(trigger, std::move(entries), host)) { s->autorelease(); return s; }
    delete s;
    return nullptr;
}

Vec2 ShopLayer::itemPosition(int n) {
    // FLShopLayer::itemPositionForNumber: x = centro + {-135, 0, +135}[n % 3]; y = 203 (n < 3) o 122 (n >= 3), en 480x320 [verificado]
    const float cx = 240.0f;
    const float xs[3] = {cx - 135.0f, cx, cx + 135.0f};
    return Vec2(xs[((n % 3) + 3) % 3], n < 3 ? 203.0f : 122.0f);
}

bool ShopLayer::init(const TriggerDef& trigger, std::vector<ShopEntry> entries, const Host& host) {
    if (!LayerColor::initWithColor(Color4B(0, 0, 0, 150))) return false;      // 0x96000000: negro con alfa 150
    host_ = host; trigger_ = trigger;
    const Size vs = Director::getInstance()->getVisibleSize();
    setContentSize(vs);
    // hojas: UISheet ya esta cargada por Controls; el fondo shopUI_<img> es su propia hoja
    auto cache = SpriteFrameCache::getInstance();
    auto fu = FileUtils::getInstance();
    const std::string bgName = "shopUI_" + (trigger.shopImg.empty() ? std::string("frost") : trigger.shopImg);
    for (const std::string& p : {bgName + "-hd.plist", bgName + ".plist"}) {
        if (fu->isFileExist(p)) { cache->addSpriteFramesWithFile(p); break; }
    }
    inner_ = Node::create();                                    // internalLayer_: desplazada (0,-5)
    inner_->setPosition(Vec2(0, -5.0f));
    addChild(inner_);
    if (auto bg = Sprite::createWithSpriteFrameName(bgName + ".png")) { bg->setPosition(Vec2(vs.width, vs.height) * 0.5f); inner_->addChild(bg, 1); }

    exit_ = Sprite::createWithSpriteFrameName("Button_Exit.png");
    if (exit_) { exit_->setPosition(Vec2(vs.width - 40.0f, vs.height - 38.0f)); exit_->setTag(kTagExit); inner_->addChild(exit_, 2); }     // posicion propia (supuesto)
    buy_ = Sprite::createWithSpriteFrameName("Button_Buy.png");
    if (buy_) { buy_->setPosition(Vec2(365.0f, 66.0f)); buy_->setTag(kTagBuy); inner_->addChild(buy_, 2); }                              // (365, 66) [verificado]

    // mensaje del tendero: TextArea de 200 de ancho, ancla (0,1), en (58, 96), fuente chatFont, aparece en 0.4 s [verificado]
    message_ = makeRichLabel(trigger.shopMessage, "chatFont", 200.0f, Color3B::WHITE);
    if (message_) {
        message_->setAnchorPoint(Vec2(0, 1)); message_->setPosition(Vec2(58.0f, 96.0f));
        message_->setOpacity(0);
        message_->runAction(FadeIn::create(0.4f));
        inner_->addChild(message_, 3);
    }
    // oro: gema girada 45 grados y cifra goldFont (ancla (1,0.5), escala 0.9, amarillo) en (270, 282) [verificado salvo la altura de la gema]
    if (auto gem = Sprite::createWithSpriteFrameName("gem_green.png")) {
        gem->setRotation(45.0f); gem->setAnchorPoint(Vec2(0, 0.5f)); gem->setPosition(Vec2(276.0f, 282.0f)); inner_->addChild(gem, 4);
    }
    for (const char* f : {"goldFont-hd.fnt", "goldFont.fnt"}) {
        if (!fu->isFileExist(f)) continue;
        gold_ = Label::createWithBMFont(f, "0");
        if (gold_) break;
    }
    if (!gold_) gold_ = Label::createWithSystemFont("0", "sans-serif", 14);       // defensivo
    gold_->setAnchorPoint(Vec2(1.0f, 0.5f)); gold_->setScale(0.9f); gold_->setColor(Color3B(255, 255, 0)); gold_->setPosition(Vec2(270.0f, 282.0f));
    inner_->addChild(gold_, 4);
    shownGold_ = host_.coins ? host_.coins() : 0;
    updateGold(true);

    // objetos (createShopItems): uno por entrada, en la rejilla de 3 columnas
    for (size_t i = 0; i < entries.size() && i < 6; ++i) {
        Slot s;
        s.e = entries[i];
        s.node = Node::create();
        s.node->setPosition(itemPosition(static_cast<int>(i)));
        inner_->addChild(s.node, 2);
        const std::string icon = s.e.icon.empty() ? "icon_none.png" : s.e.icon;
        s.icon = Sprite::createWithSpriteFrameName(frameByName(icon) ? icon : "icon_none.png");
        if (s.icon) { s.icon->setPosition(Vec2(0, 30.0f)); s.icon->setTag(kTagItem + static_cast<int>(i)); s.node->addChild(s.icon); }
        // precio debajo: ancla (0.5, 1), posicion (0,-2), escala 0.8 [verificado]; el aspecto (gema + cifra) es propio
        auto price = Node::create();
        auto pl = Label::createWithBMFont(fu->isFileExist("goldFont-hd.fnt") ? "goldFont-hd.fnt" : "goldFont.fnt", std::to_string(s.e.price));
        auto pg = Sprite::createWithSpriteFrameName("gem_green.png");
        if (pl && pg) {
            const float gw = pg->getContentSize().width * 0.7f, lw = pl->getContentSize().width;
            const float total = gw + 4.0f + lw;
            pg->setScale(0.7f); pg->setAnchorPoint(Vec2(0, 0.5f)); pg->setPosition(Vec2(-total / 2, -8.0f));
            pl->setAnchorPoint(Vec2(0, 0.5f)); pl->setPosition(Vec2(-total / 2 + gw + 4.0f, -8.0f)); pl->setColor(Color3B(255, 255, 0));
            price->addChild(pg); price->addChild(pl);
        }
        price->setPosition(Vec2(0, -2.0f)); price->setScale(0.8f);
        s.node->addChild(price, 10);
        slots_.push_back(s);
    }
    for (size_t i = 0; i < slots_.size(); ++i) checkDeactivate(static_cast<int>(i));
    LOGI("TIENDA abierta (%s): %zu objetos, oro=%d", bgName.c_str(), slots_.size(), host_.coins ? host_.coins() : 0);
    for (size_t i = 0; i < slots_.size(); ++i)
        LOGI("TIENDA objeto %zu: id=%s conocido=%d titulo='%s' precio=%d max=%d unico='%s'%s", i, slots_[i].e.itemID.c_str(), slots_[i].e.known ? 1 : 0,
             slots_[i].e.title.c_str(), slots_[i].e.price, slots_[i].e.maxCount, slots_[i].e.uniqueID.c_str(), slots_[i].soldOut ? " AGOTADO" : "");

    auto l = EventListenerTouchOneByOne::create();       // captura todos los toques mientras la tienda esta abierta (setForcePrio / setTargetPrio del original)
    l->setSwallowTouches(true);
    l->onTouchBegan = [this](Touch* t, Event*) { return onTouchBegan(t); };
    l->onTouchEnded = [this](Touch* t, Event*) { onTouchEnded(t); };
    l->onTouchCancelled = [this](Touch*, Event*) { pressed_ = 0; };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(l, this);
    scheduleUpdate();
    return true;
}

void ShopLayer::update(float) {
    // CCCounterLabel: la cifra se acerca a la real contando
    updateGold(false);
}

void ShopLayer::updateGold(bool instant) {
    const int target = host_.coins ? host_.coins() : 0;
    if (instant || std::abs(target - shownGold_) <= 1) shownGold_ = target;
    else shownGold_ += (target - shownGold_) / 6 + (target > shownGold_ ? 1 : -1);
    if (gold_) {
        const std::string s = std::to_string(shownGold_);
        if (gold_->getString() != s) gold_->setString(s);
    }
}

void ShopLayer::setIcon(Slot& s, const char* suffix) {
    if (!s.icon) return;
    const std::string base = s.e.icon.empty() ? "icon_none.png" : s.e.icon;
    std::string n = iconVariant(base, suffix);
    if (!frameByName(n)) n = base;
    if (auto f = frameByName(n)) s.icon->setSpriteFrame(f);
}

void ShopLayer::deselect() {
    if (selected_ >= 0 && selected_ < static_cast<int>(slots_.size()) && !slots_[selected_].soldOut) setIcon(slots_[selected_], "");
    selected_ = -1;
}

void ShopLayer::selectItem(int i) {
    if (i < 0 || i >= static_cast<int>(slots_.size()) || slots_[i].soldOut || selected_ == i) return;
    deselect();
    selected_ = i;
    setIcon(slots_[i], "_on");
    // FLShopLayer::selectItem: "<cg>%@</c>\n%@" con titulo y descripcion de venta; showDescription: reemplaza el texto y lo muestra con fundido de 0.4 s
    const ShopEntry& e = slots_[i].e;
    if (message_) message_->removeFromParent();
    message_ = makeRichLabel("<cg>" + e.title + "</c>\n" + e.saleDesc, "chatFont", 200.0f, Color3B::WHITE);
    if (message_) {
        message_->setAnchorPoint(Vec2(0, 1)); message_->setPosition(Vec2(58.0f, 96.0f));
        message_->setOpacity(0); message_->runAction(FadeIn::create(0.4f));
        inner_->addChild(message_, 3);
    }
    if (host_.log) host_.log("seleccionado " + e.itemID);
}

// FLShopLayer::onBuy [verificado]: sin objeto elegido no hace nada; sin oro -> "Poverty"; en el maximo -> "Maxed Out"; precio >= 50 -> confirmacion; si no, compra
void ShopLayer::onBuy() {
    if (selected_ < 0) return;
    const ShopEntry& e = slots_[selected_].e;
    const int coins = host_.coins ? host_.coins() : 0;
    if (coins < e.price) {
        showAlert(1, "Poverty", "You don't have enough gems to purchase that item!", "OK", "");
        return;
    }
    const int have = host_.itemCount ? host_.itemCount(e.itemID) : 0;
    if (have < e.maxCount || e.maxCount == 0) {
        if (e.price < 50) purchase(selected_); else askPurchase(selected_);
        return;
    }
    showAlert(2, "Maxed Out", "You cannot carry more of that item!", "OK", "");
}

void ShopLayer::askPurchase(int i) {
    const ShopEntry& e = slots_[i].e;
    char buf[320];
    snprintf(buf, sizeof buf, "Do you want to buy <cg>%s</c> for <cy>%d</c> gold coins?", e.title.c_str(), e.price);
    showAlert(0, "Buy Item", buf, "Cancel", "Buy");
}

void ShopLayer::purchase(int i) {
    if (i < 0 || i >= static_cast<int>(slots_.size())) return;
    const ShopEntry& e = slots_[i].e;
    if (host_.withdraw && !host_.withdraw(e.price)) return;
    if (host_.addToInventory) host_.addToInventory(e);
    updateGold(false);
    checkDeactivate(i);
    if (host_.sound) host_.sound("unlock004");                                     // FLShopLayer::purchaseItem:
    if (host_.log) host_.log("comprado " + e.itemID + " por " + std::to_string(e.price));
}

// FLShopLayer::checkDeactivateItem: los unicos ya recogidos quedan agotados (soldout_image) y no se pueden elegir
void ShopLayer::checkDeactivate(int i) {
    Slot& s = slots_[i];
    if (s.soldOut) return;
    const bool picked = !s.e.uniqueID.empty() && s.e.uniqueID != "0" && host_.isPicked && host_.isPicked(s.e.uniqueID);
    if (!picked) return;
    s.soldOut = true;
    if (selected_ == i) { selected_ = -1; }
    setIcon(s, "_off");
    if (auto so = Sprite::createWithSpriteFrameName("soldout_image.png")) { so->setRotation(-15.0f); so->setPosition(Vec2(0, 30.0f)); s.node->addChild(so, 5); }   // rotacion y posicion propias
}

// FLAlertLayer: titulo, mensaje y uno o dos botones; el aspecto es propio (el original usa un fotograma que no esta en los datos)
Node* buildAlert(const Size& vs, const std::string& title, const std::string& msg, const std::string& b1, const std::string& b2) {
    auto root = LayerColor::create(Color4B(0, 0, 0, 120), vs.width, vs.height);
    auto panel = DrawNode::create();
    const Vec2 c = Vec2(vs.width, vs.height) * 0.5f;
    panel->drawSolidRect(c - Vec2(165, 70), c + Vec2(165, 70), Color4F(0.13f, 0.09f, 0.07f, 0.97f));
    panel->drawRect(c - Vec2(165, 70), c + Vec2(165, 70), Color4F(0.85f, 0.6f, 0.25f, 1.0f));
    root->addChild(panel);
    if (auto t = makeRichLabel("<cy>" + title + "</c>", "chatFont", 300.0f, Color3B::WHITE)) { t->setAnchorPoint(Vec2(0.5f, 1)); t->setPosition(c + Vec2(0, 60)); root->addChild(t); }
    if (auto m = makeRichLabel(msg, "chatFont", 300.0f, Color3B::WHITE)) { m->setAnchorPoint(Vec2(0.5f, 1)); m->setPosition(c + Vec2(0, 30)); root->addChild(m); }
    auto button = [&](const std::string& text, int tag, float x) {
        auto b = LayerColor::create(Color4B(150, 40, 20, 255), 100, 28);
        b->setIgnoreAnchorPointForPosition(false);
        b->setAnchorPoint(Vec2(0.5f, 0.5f));
        b->setPosition(c + Vec2(x, -46));
        b->setTag(tag);
        root->addChild(b);
        if (auto l = makeRichLabel(text, "chatFont", 90.0f, Color3B::WHITE)) { l->setAnchorPoint(Vec2(0.5f, 0.5f)); l->setPosition(Vec2(50, 14)); b->addChild(l); }
    };
    if (b2.empty()) button(b1, ShopLayer::kTagAlertOk, 0);
    else { button(b1, ShopLayer::kTagAlertCancel, -60); button(b2, ShopLayer::kTagAlertOk, 60); }
    return root;
}

// FLAlertLayer: titulo, mensaje y uno o dos botones; el aspecto es propio (el original usa un fotograma que no esta en los datos)
void ShopLayer::showAlert(int kind, const std::string& title, const std::string& msg, const std::string& b1, const std::string& b2) {
    closeAlert();
    alertKind_ = kind;
    alert_ = buildAlert(Director::getInstance()->getVisibleSize(), title, msg, b1, b2);
    addChild(alert_, 50);
    if (host_.log) host_.log("aviso '" + title + "'");
}

void ShopLayer::closeAlert() {
    if (alert_) { alert_->removeFromParent(); alert_ = nullptr; }
    alertKind_ = -1;
}

int ShopLayer::hitTest(const Vec2& p) const {
    auto hit = [&](Node* n) { return n && n->getParent() && n->getBoundingBox().containsPoint(n->getParent()->convertToNodeSpace(p)); };
    if (alert_) {
        if (auto b = alert_->getChildByTag(kTagAlertOk)) if (hit(b)) return kTagAlertOk;
        if (auto b = alert_->getChildByTag(kTagAlertCancel)) if (hit(b)) return kTagAlertCancel;
        return -1;                                              // con un aviso abierto el resto de la tienda no responde
    }
    if (hit(exit_)) return kTagExit;
    if (hit(buy_)) return kTagBuy;
    for (size_t i = 0; i < slots_.size(); ++i) if (!slots_[i].soldOut && hit(slots_[i].icon)) return kTagItem + static_cast<int>(i);
    return 0;
}

bool ShopLayer::onTouchBegan(Touch* t) {
    pressed_ = hitTest(t->getLocation());
    if (pressed_ == kTagBuy && buy_) { if (auto f = frameByName("Button_Buy_Dwn.png")) buy_->setSpriteFrame(f); }
    return true;                                                // la tienda traga todos los toques
}

void ShopLayer::onTouchEnded(Touch* t) {
    if (buy_) { if (auto f = frameByName("Button_Buy.png")) buy_->setSpriteFrame(f); }
    const int tag = hitTest(t->getLocation());
    const int was = pressed_;
    pressed_ = 0;
    if (tag <= 0 || tag != was) return;
    if (alert_) {
        const int kind = alertKind_;
        closeAlert();
        // FLShopLayer::FLAlert:Clicked: solo el segundo boton ("Buy") de la confirmacion (etiqueta 0) compra
        if (kind == 0 && tag == kTagAlertOk) purchase(selected_);
        return;
    }
    if (tag == kTagExit) closeShop();
    else if (tag == kTagBuy) onBuy();
    else if (tag >= kTagItem) selectItem(tag - kTagItem);
}

void ShopLayer::closeShop() {
    if (host_.log) host_.log("tienda cerrada");
    auto cb = host_.closed;
    removeFromParentAndCleanup(true);
    if (cb) cb();                                               // (this ya no es valido)
}

}  // namespace fl
