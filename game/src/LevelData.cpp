#include "LevelData.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <utility>

USING_NS_CC;

namespace fl {

Vec2 parsePoint(const std::string& s) {
    float v[2] = {0, 0};
    int n = 0;
    const char* p = s.c_str();
    while (*p && n < 2) {
        if ((*p >= '0' && *p <= '9') || *p == '-' || *p == '.') {
            char* e = nullptr;
            v[n++] = strtof(p, &e);
            if (e == p) { ++p; --n; } else p = e;
        } else {
            ++p;
        }
    }
    return Vec2(v[0], v[1]);
}

namespace {

const Value* find(const ValueMap& m, const char* k) {
    auto it = m.find(k);
    return it == m.end() ? nullptr : &it->second;
}

std::string S(const ValueMap& m, const char* k, const std::string& def = "") {
    const Value* v = find(m, k);
    return v ? v->asString() : def;
}

float F(const ValueMap& m, const char* k, float def = 0) {
    const Value* v = find(m, k);
    return v ? v->asFloat() : def;
}

int I(const ValueMap& m, const char* k, int def = 0) {
    const Value* v = find(m, k);
    return v ? v->asInt() : def;
}

bool has(const ValueMap& m, const char* k) { return find(m, k) != nullptr; }

const ValueMap* M(const ValueMap& m, const char* k) {
    const Value* v = find(m, k);
    return (v && v->getType() == Value::Type::MAP) ? &v->asValueMap() : nullptr;
}

ItemDef parseItem(const ValueMap& m) {
    ItemDef it;
    it.type = S(m, "itemType"); it.uniqueID = S(m, "uniqueID", "0"); it.activationGroup = S(m, "activationGroup", "0");
    it.defaultGroup = S(m, "defaultGroup", "0"); it.id = S(m, "p_uID"); it.pos = parsePoint(S(m, "position"));
    it.chance = F(m, "chance"); it.isDropped = I(m, "isDropped") != 0;
    return it;
}

// ItemDropper::generateItemsFromDict: single -> el propio diccionario; multiple -> sus 'items' (item_N, en orden de N)
DropDef parseDrop(const ValueMap& m) {
    DropDef d;
    const std::string dt = S(m, "dropType");
    d.chance = F(m, "chance");
    if (dt == "multiple") {
        d.multiple = true; d.valid = true;
        d.minPick = I(m, "itemsToPickMin"); d.maxPick = I(m, "itemsToPickMax"); d.evenCount = I(m, "evenCountChance") != 0;
        if (const ValueMap* im = M(m, "items")) {
            std::vector<std::pair<int, DropDef>> tmp;
            for (auto& kv : *im) {
                if (kv.second.getType() != Value::Type::MAP) continue;
                DropDef c = parseDrop(kv.second.asValueMap());
                if (!c.valid) continue;
                int idx = 0;
                const size_t us = kv.first.rfind('_');
                if (us != std::string::npos) idx = atoi(kv.first.c_str() + us + 1);
                tmp.push_back(std::make_pair(idx, c));
            }
            std::sort(tmp.begin(), tmp.end(), [](const std::pair<int, DropDef>& a, const std::pair<int, DropDef>& b) { return a.first < b.first; });
            for (auto& p : tmp) d.items.push_back(p.second);
        }
    } else if (dt == "single" || has(m, "itemType")) {
        d.valid = !S(m, "itemType").empty();
        d.item = parseItem(m);
    }
    return d;
}

BlockDef parseBlock(const ValueMap& m, int* anomalies) {
    BlockDef b;
    b.sheet = S(m, "spriteSheet");
    b.texture = S(m, "texture");
    b.type = S(m, "type", "disabled");
    b.layer = S(m, "sheetType", S(m, "bgType"));
    b.pos = parsePoint(S(m, "position"));
    if (has(m, "scale")) b.scale = parsePoint(S(m, "scale"));
    const Vec2 fl = parsePoint(S(m, "flipped"));
    b.flipX = fl.x != 0; b.flipY = fl.y != 0;
    b.rotation = F(m, "rotation");
    b.z = I(m, "zValue");
    b.mType = I(m, "mType");
    b.darken = I(m, "darken") != 0;
    b.isLight = I(m, "isLight") != 0;
    b.passable = I(m, "passable") != 0;
    b.playerExclusive = I(m, "playerExclusive") != 0;
    b.invisible = I(m, "invisible") != 0;
    b.id = S(m, "p_uID");
    b.freeMode = I(m, "freeMode") != 0;
    b.customX = I(m, "customXVar") != 0;
    b.customY = I(m, "customYVar") != 0;
    b.customVar = parsePoint(S(m, "customVar"));
    b.groupID = S(m, "groupID");
    b.trapControlled = I(m, "trapControlled") != 0;
    b.bounceX = F(m, "bounceX"); b.bounceY = F(m, "bounceY");
    b.actionType = S(m, "actionType"); b.easingType = S(m, "easingType");
    b.target = parsePoint(S(m, "target")); b.duration = F(m, "duration"); b.actionDelay = F(m, "delay");
    b.spawnedByTrigger = I(m, "spawnedByTrigger") != 0;
    b.switchGroupID = S(m, "switchGroupID");
    b.bType = S(m, "bType"); b.trapID = S(m, "ID"); b.lockedTo = S(m, "lockedTo");
    b.bSpeed = F(m, "bSpeed"); b.bInt = F(m, "bInt"); b.bDur = F(m, "bDur");
    b.laserType = S(m, "laserType"); b.maxLaserLength = F(m, "maxLaserLength"); b.boxHeight = F(m, "boxHeight");
    b.health = F(m, "health", 1); b.damageType = S(m, "damageType"); b.damagePoints = I(m, "damagePoints") > 0 ? I(m, "damagePoints") : 1; b.immuneToRanged = I(m, "immuneToRanged") != 0;
    b.relPos = I(m, "relativePosition") != 0; b.relGroup = I(m, "relativeGroup") != 0; if (has(m, "relativeTarget")) b.relTarget = parsePoint(S(m, "relativeTarget"));
    b.globalGroupID = S(m, "globalGroupID"); b.objSpawnGroupID = S(m, "spawnGroupID"); b.spawnInterval = F(m, "interval"); b.maxObjects = I(m, "maxObjects");
    b.dontReactivate = I(m, "dontReactivate") != 0; b.activateByTrigger = I(m, "activateByTrigger") != 0;
    b.combination = S(m, "combination"); b.passGroupID = S(m, "passGroupID"); b.failGroupID = S(m, "failGroupID");
    b.fadeOnComplete = I(m, "fadeOnComplete") != 0; b.resetOnFail = I(m, "resetOnFail") != 0;
    if (has(m, "size")) b.lockSize = parsePoint(S(m, "size"));
    if (const ValueMap* di = M(m, "dropItem")) b.drop = parseDrop(*di);
    b.durationON = F(m, "durationON"); b.durationOFF = F(m, "durationOFF");
    if (const ValueMap* cp = M(m, "checkpoints")) {
        std::vector<std::pair<int, BlockDef::Checkpoint>> tmp;
        for (auto& kv : *cp) {
            if (kv.second.getType() != Value::Type::MAP) continue;
            const ValueMap& q = kv.second.asValueMap();
            BlockDef::Checkpoint c;
            c.pos = parsePoint(S(q, "position")); c.delay = F(q, "delay"); c.duration = F(q, "duration");
            c.ease = S(q, "easingType"); c.spawnGroup = S(q, "spawnGroupID");
            const size_t us = kv.first.rfind('_');
            tmp.emplace_back(atoi(kv.first.c_str() + (us == std::string::npos ? 0 : us + 1)), c);
        }
        std::sort(tmp.begin(), tmp.end(), [](const std::pair<int, BlockDef::Checkpoint>& a, const std::pair<int, BlockDef::Checkpoint>& c) { return a.first < c.first; });
        for (auto& t : tmp) b.checkpoints.push_back(t.second);
    }
    if (has(m, "startColor")) {                       // "r g b" (0..255), separado por espacios
        int c[3] = {255, 255, 255};
        const std::string s = S(m, "startColor");
        if (sscanf(s.c_str(), "%d %d %d", &c[0], &c[1], &c[2]) == 3) {
            b.hasStartColor = true;
            b.sr = (unsigned char)std::max(0, std::min(255, c[0]));
            b.sg = (unsigned char)std::max(0, std::min(255, c[1]));
            b.sb = (unsigned char)std::max(0, std::min(255, c[2]));
        }
    }
    if (has(m, "red") || has(m, "green") || has(m, "blue") || has(m, "opacity")) {
        b.hasTint = true;
        // red/green/blue/opacity vienen como reales 0..1 (PlayLayer::createBackgroundObject:/createBlock: los multiplican por 255.0); antes se leian como enteros
        // (0,53 -> 0): todas las luces y decorados teñidos salian negros/transparentes o a pleno brillo
        auto ch = [&](const char* k) { return (unsigned char)std::max(0, std::min(255, static_cast<int>(std::lround(F(m, k, 1.0f) * 255.0f)))); };
        b.r = ch("red"); b.g = ch("green"); b.b = ch("blue"); b.opacity = ch("opacity");
    }
    if (const ValueMap* pts = M(m, "points")) {
        std::vector<std::pair<int, Vec2>> tmp;
        for (auto& kv : *pts) {
            if (kv.second.getType() != Value::Type::MAP) { if (anomalies) ++*anomalies; continue; }
            const int idx = atoi(kv.first.c_str() + (kv.first.rfind('_') == std::string::npos ? 0 : kv.first.rfind('_') + 1));
            tmp.emplace_back(idx, parsePoint(S(kv.second.asValueMap(), "position")));
        }
        std::sort(tmp.begin(), tmp.end(), [](const std::pair<int, Vec2>& a, const std::pair<int, Vec2>& c) { return a.first < c.first; });
        for (auto& t : tmp) b.points.push_back(t.second);
    }
    if (b.texture.empty() && anomalies) ++*anomalies;
    return b;
}

void forEach(const ValueMap& root, const char* key, const std::function<void(const ValueMap&)>& fn, int* anomalies) {
    const Value* v = find(root, key);
    if (!v) return;
    if (v->getType() != Value::Type::MAP) { if (anomalies) ++*anomalies; return; }
    for (auto& kv : v->asValueMap()) {
        if (kv.second.getType() == Value::Type::MAP) fn(kv.second.asValueMap());
        else if (anomalies) ++*anomalies;
    }
}

}  // namespace

bool loadLevel(const std::string& name, LevelDef& out, std::string* err) {
    auto fail = [&](const char* m) { if (err) *err = m; return false; };
    const std::string path = "levels/" + name + ".plist";
    auto fu = FileUtils::getInstance();
    if (!fu->isFileExist(path)) return fail("no existe el archivo de nivel");
    ValueMap root = fu->getValueMapFromFile(path);
    if (root.empty() || !has(root, "blockContainer")) return fail("plist vacio o no es un nivel");

    out = LevelDef();
    out.name = name;
    const Vec2 sz = parsePoint(S(root, "levelSize"));
    out.size = Size(sz.x, sz.y);
    out.spawn = parsePoint(S(root, "playerSpawn"));
    out.weather = S(root, "weather");
    out.ambient = S(root, "sounds");
    if (const ValueMap* st = M(root, "settings")) {
        out.bgImage = S(*st, "bgImage");
        out.bgMusic = S(*st, "bgMusic");
        out.shadowMode = I(*st, "enableShadowMode") != 0;
        out.introText = S(*st, "introLevelText");
        out.introColor = cocos2d::Color3B(static_cast<GLubyte>(F(*st, "textRed", 255)), static_cast<GLubyte>(F(*st, "textGreen", 255)), static_cast<GLubyte>(F(*st, "textBlue", 255)));
    }
    // lotes: el indice del nombre "sheet_N" es el orden de dibujado (verificado en los 6 niveles)
    if (const ValueMap* sc = M(root, "sheetContainer")) {
        for (auto& kv : *sc) {
            if (kv.second.getType() != Value::Type::MAP) { ++out.anomalies; continue; }
            BatchDef b;
            const size_t us = kv.first.rfind('_');
            b.index = atoi(kv.first.c_str() + (us == std::string::npos ? 0 : us + 1));
            b.layer = S(kv.second.asValueMap(), "type");
            b.sheet = S(kv.second.asValueMap(), "texture");
            out.batches.push_back(b);
        }
        std::sort(out.batches.begin(), out.batches.end(), [](const BatchDef& a, const BatchDef& c) { return a.index < c.index; });
    }
    forEach(root, "blockContainer", [&](const ValueMap& m) { out.blocks.push_back(parseBlock(m, &out.anomalies)); }, &out.anomalies);
    forEach(root, "bgContainer", [&](const ValueMap& m) {
        BlockDef b = parseBlock(m, &out.anomalies);
        if (b.layer.empty()) b.layer = "mg";
        out.bgElements.push_back(b);
    }, &out.anomalies);
    forEach(root, "npcContainer", [&](const ValueMap& m) {
        NpcDef n; n.type = S(m, "npcType"); n.pos = parsePoint(S(m, "position")); n.aggroRange = F(m, "aggroRange"); n.id = S(m, "p_uID");
        n.patrolDistance = F(m, "patrolDistance", 80); n.patrolDistanceY = F(m, "patrolDistanceY", 90);
        n.maxChaseDistance = F(m, "maxChaseDistance", 500); n.spawnDelay = F(m, "spawnDelay");
        n.startDirRight = I(m, "startDirRight") != 0; n.spawnedByTrigger = I(m, "spawnedByTrigger") != 0;
        n.playSpawn = I(m, "playSpawn") != 0; n.ignoreDamage = I(m, "ignoreDamage") != 0; n.cinematic = I(m, "cinematic") != 0; n.groupID = S(m, "groupID"); n.globalGroupID = S(m, "globalGroupID"); n.callTriggerID = S(m, "callTriggerID");
        n.spawnCallTriggerID = S(m, "spawnCallTriggerID");
        n.customZLayer = S(m, "customZLayer");
        if (const ValueMap* di = M(m, "dropItem")) n.drop = parseDrop(*di);
        n.jumpForce = parsePoint(S(m, "jumpForce")); n.jumpForceVar = parsePoint(S(m, "jumpForceVar"));
        n.jumpForceXMin = F(m, "jumpForceXMin"); n.jumpDelay = F(m, "jumpDelay"); n.jumpDelayVar = F(m, "jumpDelayVar");
        n.gravityMod = std::fabs(F(m, "gravityMod", 1.0f)); n.gravityModVar = std::fabs(F(m, "gravityModVar"));
        out.npcs.push_back(n);
    }, &out.anomalies);
    // commandContainer: grupos de comandos de IA (AICommand*). Los comandos van en el orden de su clave 'command_N'.
    forEach(root, "commandContainer", [&](const ValueMap& m) {
        const std::string gid = S(m, "groupID");
        const ValueMap* cm = M(m, "commands");
        if (gid.empty() || !cm) return;
        std::vector<std::pair<int, AiCmd>> tmp;
        for (auto& kv : *cm) {
            if (kv.second.getType() != Value::Type::MAP) continue;
            const ValueMap& q = kv.second.asValueMap();
            AiCmd c;
            const std::string ct = S(q, "commandType");
            if (ct == "AICommandIdle") { c.type = AiCmd::Idle; c.duration = F(q, "duration"); }
            else if (ct == "AICommandGoto") { c.type = AiCmd::Goto; c.target = parsePoint(S(q, "target")); }
            else if (ct == "AICommandRunAnimation") { c.type = AiCmd::RunAnimation; c.name = S(q, "animName"); }
            else if (ct == "AICommandDeactivate") c.type = AiCmd::Deactivate;
            else if (ct == "AICommandResetAnim") c.type = AiCmd::ResetAnim;
            else if (ct == "AICommandDialog") { c.type = AiCmd::Dialog; c.name = S(q, "textGroupID"); c.duration = F(q, "duration"); }
            else if (ct == "AICommandSpawnGroup") { c.type = AiCmd::SpawnGroup; c.name = S(q, "groupID"); }
            else if (ct == "AICommandPowerOffBrain") c.type = AiCmd::PowerOffBrain;
            else if (ct == "AICommandPlaySound") { c.type = AiCmd::PlaySound; c.name = S(q, "soundName"); c.volume = F(q, "volume", 1.0f); }
            else { ++out.anomalies; continue; }
            int idx = 0;
            const size_t us = kv.first.rfind('_');
            if (us != std::string::npos) idx = atoi(kv.first.c_str() + us + 1);
            tmp.push_back(std::make_pair(idx, c));
        }
        std::sort(tmp.begin(), tmp.end(), [](const std::pair<int, AiCmd>& a, const std::pair<int, AiCmd>& b) { return a.first < b.first; });
        std::vector<AiCmd>& dst = out.commandGroups[gid];
        for (auto& p : tmp) dst.push_back(p.second);
    }, &out.anomalies);
    forEach(root, "itemContainer", [&](const ValueMap& m) {
        ItemDef it = parseItem(m);
        if (!it.type.empty()) out.items.push_back(it);
    }, &out.anomalies);
    forEach(root, "textContainer", [&](const ValueMap& m) {
        TextDef t;
        t.group = S(m, "groupID"); t.text = S(m, "textString"); t.pos = parsePoint(S(m, "position"));
        t.chat = I(m, "chat") != 0; t.flipBubble = I(m, "flipBubble") != 0; t.freeFloating = I(m, "freeFloating") != 0; t.tutorial = I(m, "tutorial") != 0;
        t.maxWidth = F(m, "maxWidth"); t.order = I(m, "order");
        out.texts.push_back(t);
    }, &out.anomalies);
    forEach(root, "triggerContainer", [&](const ValueMap& m) {
        TriggerDef t; t.type = S(m, "Type"); t.pos = parsePoint(S(m, "position")); t.scale = parsePoint(S(m, "scale")); t.id = S(m, "p_uID");
        t.aiTarget = S(m, "targetGroupID"); t.aiCommands = S(m, "commandGroupID");
        t.toggleOn = I(m, "toggleON") != 0;
        t.fade = I(m, "fade") != 0;
        t.shadowOpacity = I(m, "opacity");
        t.calledByEvent = I(m, "calledByEvent") != 0;
        t.weatherType = S(m, "weatherType");
        t.lightningType = S(m, "lightningType");
        t.groupID = S(m, "groupID");
        t.delay = F(m, "delay");
        t.delayVar = F(m, "delayVar");
        t.spawnGroupID = S(m, "spawnGroupID");
        t.sleep = I(m, "sleep") != 0;
        t.hasCallOnlyOnce = has(m, "callOnlyOnce");
        t.callOnlyOnce = I(m, "callOnlyOnce") != 0;
        t.triggerDelay = F(m, "triggerDelay");
        t.activateTarget = I(m, "activateTarget") != 0;
        t.deactivateTarget = I(m, "deactivateTarget") != 0;
        t.pauseTarget = I(m, "pauseTarget") != 0;
        t.resumeTarget = I(m, "resumeTarget") != 0;
        t.sleepTarget = I(m, "sleepTarget") != 0;
        t.wakeTarget = I(m, "wakeTarget") != 0;
        t.switchStateOnly = I(m, "switchStateOnly") != 0;
        t.zoomTarget = I(m, "zoomTarget");
        t.instantZoom = I(m, "instantZoom") != 0;
        t.lockCamera = I(m, "lockCamera") != 0;
        t.instantMove = I(m, "instantMove") != 0;
        t.fadeMove = I(m, "fadeMove") != 0;
        t.zoomDuration = F(m, "zoomDuration");
        t.offsetDuration = F(m, "offsetDuration");
        t.cameraLockType = S(m, "cameraLockType");
        t.zoomEasing = S(m, "zoomEasingType");
        t.offsetEasing = S(m, "offsetEasingType");
        t.cameraOffset = parsePoint(S(m, "cameraOffset"));
        t.targetPosition = parsePoint(S(m, "targetPosition"));
        t.limitType = S(m, "limitType");
        t.resetLimit = I(m, "resetLimit") != 0;
        t.dontMove = I(m, "dontMove") != 0;
        t.isInstant = I(m, "isInstant") != 0;
        t.fadeMode = I(m, "fadeMode") != 0;
        t.shakeDuration = F(m, "shakeDuration");
        t.shakeStrength = parsePoint(S(m, "shakeStrength"));
        if (t.type == "TriggerDialog") {
            t.passGroup = S(m, "passGroup", "0"); t.failGroup = S(m, "failGroup", "0"); t.startCall = S(m, "startCall", "0"); t.endCall = S(m, "endCall", "0");
            t.requiresItem = I(m, "requiresItem") != 0; t.consumeItem = I(m, "consumeItem") != 0; t.dialogItemID = S(m, "itemID", "0"); t.requiredAmount = I(m, "requiredAmount");
        }
        if (t.type == "TETutorialPopup") t.tutorialImage = S(m, "tutorialImage");
        if (t.type == "TriggerCameraMove") {
            t.cinematic = I(m, "cinematic") != 0; t.unskippable = I(m, "unskippable") != 0;
            t.dontReturnToPlayer = I(m, "dontReturnToPlayer") != 0; t.fadeEnding = I(m, "fadeEnding") != 0; t.hideBlackBars = I(m, "hideBlackBars") != 0;
            if (const ValueMap* cp = M(m, "checkpoints")) {
                std::vector<std::pair<int, TriggerDef::CamPoint>> tmp;
                for (auto& kv : *cp) {
                    if (kv.second.getType() != Value::Type::MAP) continue;
                    const ValueMap& s = kv.second.asValueMap();
                    TriggerDef::CamPoint p; p.pos = parsePoint(S(s, "position")); p.delay = F(s, "delay"); p.duration = F(s, "duration");
                    p.group = S(s, "spawnGroupID", "0"); p.ease = S(s, "easingType", "InOut");
                    const size_t us = kv.first.rfind('_');
                    tmp.push_back(std::make_pair(us == std::string::npos ? 0 : atoi(kv.first.c_str() + us + 1), p));
                }
                std::sort(tmp.begin(), tmp.end(), [](const std::pair<int, TriggerDef::CamPoint>& a, const std::pair<int, TriggerDef::CamPoint>& b) { return a.first < b.first; });
                for (auto& p : tmp) t.camPoints.push_back(p.second);
            }
        }
        if (t.type == "TriggerEventStopCameraMove") { t.stopCM = I(m, "stopCM") != 0; t.pauseCM = I(m, "pauseCM") != 0; t.resumeCM = I(m, "resumeCM") != 0; }
        if (t.type == "TriggerEventSound") {
            t.soundName = S(m, "soundName", "0"); t.soundID = S(m, "soundID", "0");
            t.soundLoop = I(m, "loop") != 0; t.soundBG = I(m, "isBG") != 0;
            t.pauseBG = I(m, "pauseBGMusic") != 0; t.resumeBG = I(m, "resumeBGMusic") != 0;
            t.targetVolume = F(m, "targetVolume", 1.0f);
        }
        if (t.type == "TriggerShop") {
            t.buttonPos = parsePoint(S(m, "buttonPosition"));
            t.shopMessage = S(m, "shopKeepMessage");
            t.shopImg = S(m, "shopImg", "frost");
            if (const ValueMap* im = M(m, "shopItems")) {
                std::vector<std::pair<int, ShopItemDef>> tmp;
                for (auto& kv : *im) {
                    if (kv.second.getType() != Value::Type::MAP) continue;
                    const ValueMap& s = kv.second.asValueMap();
                    ShopItemDef d;
                    d.type = S(s, "itemType"); d.uniqueID = S(s, "uniqueID", "0"); d.itemID = S(s, "itemID");
                    // ItemInstance::title/description/saleDescription/iconName leen exactamente estas claves (Level002 usa otras: sale en blanco, igual que en el original)
                    d.title = S(s, "title"); d.desc = S(s, "description");
                    d.saleDesc = S(s, "saleDescription");
                    d.icon = S(s, "iconName");
                    d.price = I(s, "price"); d.inStock = I(s, "inStock"); d.maxCount = I(s, "maxCount");
                    const size_t us = kv.first.rfind('_');
                    tmp.push_back(std::make_pair(us == std::string::npos ? 0 : atoi(kv.first.c_str() + us + 1), d));
                }
                std::sort(tmp.begin(), tmp.end(), [](const std::pair<int, ShopItemDef>& x, const std::pair<int, ShopItemDef>& y) { return x.first < y.first; });
                for (auto& p : tmp) t.shopItems.push_back(p.second);
            }
        }
        out.triggers.push_back(t);
    }, &out.anomalies);
    forEach(root, "fireflyContainer", [&](const ValueMap& m) { { LevelDef::FireflyDef f; f.pos = parsePoint(S(m, "position")); const Vec2 sc = parsePoint(S(m, "scale")); f.scale = sc.x > 0 ? sc.x : 1.0f; f.isLight = I(m, "isLight") != 0; out.fireflies.push_back(f); } }, &out.anomalies);
    return true;
}

}  // namespace fl
