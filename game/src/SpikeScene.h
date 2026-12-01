#pragma once

#include "cocos2d.h"

// Escena del spike: no es juego, solo demuestra la cadena (pak -> plist/png/fnt -> GL) y emite
// lineas "FLSPIKE ..." a logcat que se pueden comprobar sin mirar la pantalla.
class SpikeScene : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene();
    bool init() override;

private:
    void runChecks();
    int failures_ = 0;
    int recreated_ = 0;
    int beat_ = 0;
    cocos2d::Label* status_ = nullptr;
};
