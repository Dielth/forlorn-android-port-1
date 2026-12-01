#include <android/log.h>
#include <jni.h>

#include <memory>

#include "AppDelegate.h"

namespace {
std::unique_ptr<AppDelegate> appDelegate;
}

// Lo llama el runtime de cocos2d-x al cargar la libreria nativa (ver android.app.lib_name en el manifiesto).
void cocos_android_app_init(JNIEnv* env) {
    __android_log_print(ANDROID_LOG_INFO, "FLSPIKE", "cocos_android_app_init");
    appDelegate.reset(new AppDelegate());
}
