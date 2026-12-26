#include <Preferences.h>
#include "board.h"
#include "web_port.h"

uint16_t webPortLoad() {
#if defined(CS_WEB_PORT_SETTING)
    Preferences p;
    uint16_t port = 0;
    if (p.begin("cs", true)) {
        port = p.getUShort("webPort", 0);
        p.end();
    }
    return port ? port : WEB_PORT_ZERO_DEFAULT;
#else
    return WEB_PORT_DEFAULT;
#endif
}

void webPortSave(uint16_t port) {
    Preferences p;
    if (!p.begin("cs", false)) return;
    p.putUShort("webPort", port);
    p.end();
}
