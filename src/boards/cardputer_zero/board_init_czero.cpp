// CardputerZero: nothing to raise here. The cap's 5 V and RF switch are
// brought up by mesh_radio.cpp (linuxCapPowerOn / linuxCapArmRfSwitch), and
// the framebuffer and keyboard belong to the kernel.
#include "board_init.h"

void boardEarlyInit() {}
void boardReport() {}
