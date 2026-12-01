// Datos de nivel (LevelXXX.plist), formato de exportador de editor. Carga defensiva: ninguna clave
// ausente o mal formada puede provocar un fallo; se usan valores por defecto y se cuentan las anomalias.
#pragma once

#include "cocos2d.h"

#include <map>
#include <string>
#include <vector>

namespace fl {

cocos2d::Vec2 parsePoint(const std::string& s);   // "{12.5, -3}" -> (12.5, -3); tolera "{20, }"

// Objeto de nivel (BlockItem): itemContainer y los 'dropItem' de NPC y bloques destructibles
struct ItemDef {
    std::string type, uniqueID, activationGroup, defaultGroup, id;
    cocos2d::Vec2 pos;
    float chance = 0;
    bool isDropped = false;
};
// ItemDropper: 'single' (un objeto con probabilidad 'chance') o 'multiple' (elige entre min y max de sus 'items' ponderando por su 'chance')
struct DropDef {
    bool valid = false, multiple = false, evenCount = false;
    ItemDef item;                        // single
    float chance = 0;                    // peso dentro de un 'multiple' padre
    int minPick = 0, maxPick = 0;
    std::vector<DropDef> items;          // multiple
};

struct BlockDef {
    std::string sheet;        // spriteSheet: hoja ("ForestSheet_02", "light", "particle")
    std::string texture;      // nombre de frame (o nombre de plist de particulas si sheet == "particle")
    std::string type;         // disabled | solid | curved | damaging | trap | bouncy | shaky | checkpoint | BlockSpring | moving | light | particle
    std::string layer;        // sheetType: B1..B4, F1..F4, mg, light, particle (con sufijos +/-)
    cocos2d::Vec2 pos;
    cocos2d::Vec2 scale{1.0f, 1.0f};
    bool flipX = false, flipY = false;
    float rotation = 0.0f;
    int z = 0;                // orden dentro de su lote
    int mType = 0;            // material (sonido de pasos / efectos), significado por confirmar
    bool darken = false;
    bool hasTint = false;
    unsigned char r = 255, g = 255, b = 255, opacity = 255;
    bool isLight = false;
    bool passable = false;
    bool playerExclusive = false;          // solo colisiona con el jugador (paredes invisibles de la arena del jefe)
    bool invisible = false;
    std::vector<cocos2d::Vec2> points;   // solo 'curved': polilinea de colision en coordenadas de mundo
    std::string id;           // p_uID
    // solo bloques 'particle' (ParticleBlock): freeMode, customVar+flags (varianza de posicion), startColor, grupo
    bool freeMode = false;
    bool customX = false, customY = false;
    cocos2d::Vec2 customVar;
    bool hasStartColor = false;
    unsigned char sr = 255, sg = 255, sb = 255;
    std::string groupID, callTriggerID;      // callTriggerID: grupo al que llama al morir
    bool trapControlled = false;
    // 'bouncy' (BlockBouncy): velocidad que da al jugador al tocarlo
    float bounceX = 0, bounceY = 0;
    // 'moving' (MovingBlock): acciones de movimiento (PlayLayer::generateBlockAction:)
    struct Checkpoint { cocos2d::Vec2 pos; float delay = 0, duration = 0; std::string ease, spawnGroup; };
    std::string actionType, easingType;      // repeat | once | (otro = ida y vuelta)
    cocos2d::Vec2 target;
    float duration = 0, actionDelay = 0;
    bool spawnedByTrigger = false;
    std::vector<Checkpoint> checkpoints;
    // 'BlockSpring'
    float durationON = 0, durationOFF = 0;
    // 'switch' (SwitchBlock): grupo que activa al golpearlo
    std::string switchGroupID;
    // 'trap' / 'damaging' (Trap, TrapArea): bType = nombre del proyectil o "Area"; ID = identificador del trap; lockedTo = ID del trap al que pertenece
    std::string bType, trapID, lockedTo;
    float bSpeed = 0, bInt = 0, bDur = 0;
    // 'trapLaser' (TrapLaser): laserType "Fire"/"Frost", maxLaserLength; 'trapFalling' (TrapFalling): boxHeight = alto de la zona que lo dispara
    std::string laserType;
    float maxLaserLength = 0, boxHeight = 0;
    // 'destructable' (BlockDestructable): vida, tipo de danio que lo rompe y objetos que suelta
    float health = 1;
    std::string damageType;
    int damagePoints = 1;                // 'damaging': daño por contacto (damagePoints del plist)
    bool immuneToRanged = false;
    // elementos de fondo (bgContainer, createBackgroundObject:): relPos = ancla de paralaje, relGroup = sigue a su ancla `relTarget`
    bool relPos = false, relGroup = false;
    cocos2d::Vec2 relTarget;
    // 'shaky' (ShakyBlock): dontReactivate = no reaparece, activateByTrigger = solo lo arranca su grupo, delay = espera para reaparecer (0 -> 3 s) en actionDelay;
    // 'rolling' (RollingBlock): globalGroupID = grupo del que toma sus ruedas el 'BlockObjectSpawner' (spawnGroupID, interval, maxObjects)
    std::string globalGroupID, objSpawnGroupID;
    float spawnInterval = 0;
    int maxObjects = 0;
    bool dontReactivate = false, activateByTrigger = false;
    // 'BlockCombinationLock': combination = fichas separadas por espacio (RB, BB, RS, BS), grupos que llama al abrir / fallar, size = {ancho, alto} del bloque
    std::string combination, passGroupID, failGroupID;
    bool fadeOnComplete = false, resetOnFail = false;
    cocos2d::Vec2 lockSize;
    DropDef drop;
};

struct BatchDef { int index = 0; std::string layer; std::string sheet; };

struct NpcDef {
    std::string type; cocos2d::Vec2 pos; float aggroRange = 0; std::string id;
    float patrolDistance = 80, patrolDistanceY = 90, maxChaseDistance = 500, spawnDelay = 0;
    bool startDirRight = false, spawnedByTrigger = false, playSpawn = false, ignoreDamage = false, cinematic = false;
    std::string groupID, callTriggerID;      // callTriggerID: grupo al que llama al morir
    std::string globalGroupID;               // PlayLayer::createNPC: el NPC se guarda en el grupo `groupID` Y en `globalGroupID` (getGroup: los de las emboscadas 'zombie1'...)
    bool inGroup(const std::string& g) const { return !g.empty() && g != "0" && (groupID == g || globalGroupID == g); }
    DropDef drop;                            // dropItem: lo que suelta al morir
    std::string spawnCallTriggerID;          // grupo al que llama al aparecer por primera vez (NPC::runFirstSpawn)
    std::string customZLayer;                // PlayLayer::createNPC: si no es vacio ni "0" el NPC se dibuja justo encima de esa capa (B2 en las brujas)
    // NPCJumper (StoneFish): datos por instancia (NPCJumper::setupSpecial:)
    cocos2d::Vec2 jumpForce, jumpForceVar;
    float jumpForceXMin = 0, jumpDelay = 0, jumpDelayVar = 0, gravityMod = 1, gravityModVar = 0;
};
// TriggerShop (ActionTrigger): objeto en venta. 'custom' (la llave) trae su propio titulo/descripcion/icono; el resto sale de ShopItems.plist
struct ShopItemDef {
    std::string type, uniqueID, itemID, title, desc, saleDesc, icon;
    int price = 0, inStock = 0, maxCount = 0;
};
struct TriggerDef {
    std::string type; cocos2d::Vec2 pos; cocos2d::Vec2 scale{1, 1}; std::string id;
    // TriggerEventWeather / TriggerEventLightning
    bool toggleOn = false, fade = false, calledByEvent = false;
    int shadowOpacity = 0;               // TriggerEventToggleShadow: opacity (0..255)
    std::string weatherType, lightningType, groupID;
    float delay = 0, delayVar = 0;
    // comunes a todos los Trigger (PlayLayer::createTrigger::)
    std::string spawnGroupID;            // grupo al que llama (callGroupID)
    bool sleep = false;                  // 'sleep': empieza dormido
    bool hasCallOnlyOnce = false, callOnlyOnce = false;
    float triggerDelay = 0;
    // TriggerOnOff
    bool activateTarget = false, deactivateTarget = false, pauseTarget = false, resumeTarget = false;
    bool sleepTarget = false, wakeTarget = false, switchStateOnly = false;
    // cameraTrigger
    int zoomTarget = 0;
    bool instantZoom = false, lockCamera = false, instantMove = false, fadeMove = false;
    float zoomDuration = 0, offsetDuration = 0;
    std::string cameraLockType, zoomEasing, offsetEasing;
    cocos2d::Vec2 cameraOffset, targetPosition;
    // TriggerEventCameraLimit / Shake / ExitLevel / teleportTrigger
    std::string limitType;
    bool resetLimit = false, dontMove = false, isInstant = false, fadeMode = false;
    float shakeDuration = 0;
    cocos2d::Vec2 shakeStrength;
    // TriggerAICommand: grupo de NPC al que da la orden y grupo de comandos (commandContainer)
    std::string aiTarget, aiCommands;
    // TriggerShop: boton de accion en el mundo, frase del tendero, fondo (forest / frost / village) y objetos (shopItem_N en orden de N)
    cocos2d::Vec2 buttonPos;
    // TriggerDialog: grupo de textos (passGroup), grupo si falta el objeto, llamadas al empezar y acabar
    std::string passGroup, failGroup, startCall, endCall;
    bool requiresItem = false, consumeItem = false;
    std::string dialogItemID;
    int requiredAmount = 0;
    std::string tutorialImage;                           // TETutorialPopup
    // TriggerEventSound
    std::string soundName, soundID;
    bool soundLoop = false, soundBG = false, pauseBG = false, resumeBG = false;
    float targetVolume = 1.0f;
    std::string shopMessage, shopImg;
    std::vector<ShopItemDef> shopItems;
    // TriggerCameraMove: camara guiada (PlayLayer::startCameraMove:FromTrigger:Skippable:). Los puntos van ordenados por su indice; el ULTIMO no es un
    // movimiento: da la espera, el grupo y la duracion/suavizado del regreso al jugador (setupLastActionDuration:Easing:Delay:SpawnGroup:)
    struct CamPoint { cocos2d::Vec2 pos; float delay = 0, duration = 0; std::string group, ease; };
    std::vector<CamPoint> camPoints;
    bool cinematic = false, unskippable = false, dontReturnToPlayer = false, fadeEnding = false, hideBlackBars = false;
    // TriggerEventStopCameraMove (stopCM / pauseCM / resumeCM)
    bool stopCM = false, pauseCM = false, resumeCM = false;
};

// Comando de IA (AICommand*): se encolan en el 'cerebro' de un NPC (AIBrain). Orden del enum = AICommandType del binario.
struct AiCmd {
    enum Type { Idle = 0, Goto = 1, RunAnimation = 2, Deactivate = 3, ResetAnim = 4, Dialog = 5, SpawnGroup = 6, PowerOffBrain = 7, PlaySound = 8, Unknown = 99 };
    Type type = Unknown;
    float duration = 0, volume = 1;
    cocos2d::Vec2 target;
    std::string name;                    // animName / textGroupID / groupID / soundName
};

// Texto del nivel (textContainer): globo de dialogo (chat), texto flotante o aviso
struct TextDef {
    std::string group, text;
    cocos2d::Vec2 pos;
    bool chat = false, flipBubble = false, freeFloating = false, tutorial = false;
    float maxWidth = 0;
    int order = 0;                       // orden de las paginas de un dialogo (DialogLayer ordena por 'order')
};

struct LevelDef {
    std::string name;
    cocos2d::Size size;
    cocos2d::Vec2 spawn;
    std::string bgImage, bgMusic, introText, weather, ambient;
    bool shadowMode = false;               // settings.enableShadowMode (PlayLayer::setupSpotlightSystem)
    cocos2d::Color3B introColor = cocos2d::Color3B::WHITE;     // settings textRed/Green/Blue (PlayLayer::showIntroText:WithColor:)
    std::vector<BatchDef> batches;      // ordenados por indice = orden de dibujado
    std::vector<BlockDef> blocks;       // bloques de juego
    std::vector<BlockDef> bgElements;   // elementos de fondo ('mg')
    std::vector<NpcDef> npcs;
    std::vector<TriggerDef> triggers;
    std::map<std::string, std::vector<AiCmd>> commandGroups;    // commandContainer: groupID -> comandos en orden
    std::vector<TextDef> texts;
    std::vector<ItemDef> items;                                 // itemContainer (objetos colocados en el nivel)
    struct FireflyDef { cocos2d::Vec2 pos; float scale = 1.0f; bool isLight = false; };
    std::vector<FireflyDef> fireflies;
    int anomalies = 0;                  // claves ausentes/ilegibles encontradas al cargar
};

// Carga "levels/<name>.plist". Devuelve false (con err) si el archivo falta o no es un nivel; nunca lanza.
bool loadLevel(const std::string& name, LevelDef& out, std::string* err);

}  // namespace fl
