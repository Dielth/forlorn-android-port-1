// Propiedades de depuracion (`adb shell setprop debug.fl.*`) y ganchos de prueba: SOLO existen en la compilacion Debug (FL_DEBUG_HOOKS).
// En Release dbgProp() devuelve siempre 0 (propiedad ausente), asi que el juego arranca como el original: sin atajos, bot ni contador de FPS.
#pragma once

#include <sys/system_properties.h>

namespace fl {

inline int dbgProp(const char* name, char* value) {
#ifdef FL_DEBUG_HOOKS
    return __system_property_get(name, value);
#else
    (void)name;
    if (value) value[0] = '\0';
    return 0;
#endif
}

}  // namespace fl
