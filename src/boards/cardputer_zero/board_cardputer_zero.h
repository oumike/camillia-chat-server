#pragma once
// M5Stack CardputerZero (Raspberry Pi CM0, Debian, aarch64) with the Cap
// LoRa-1262. A Linux app built by linux/CMakeLists.txt, not PlatformIO: pin
// numbers are BCM GPIO line offsets on /dev/gpiochip0. Values are camillia-mt's
// src/hal/hw_cardputer_zero.h (camillia-mt f7235a0), trimmed to what this
// build uses; that file has the cap's pin table.
//
// The ST7789 belongs to the kernel and appears as a 320x170 RGB565
// framebuffer (/dev/fb_lcd or /dev/fb0); the keyboard is evdev. Wi-Fi is the
// system's NetworkManager connection, so there is no config AP
// (CS_SYSTEM_WIFI), and updates come as .deb packages, so no OTA.

#define DEVICE_CARDPUTER_ZERO      1

#define LINUX_LORA_SPI_DEV        "/dev/spidev0.1"
#define LINUX_GPIO_CHIP           "/dev/gpiochip0"
#define LINUX_CAP_I2C_DEV         "/dev/i2c-1"
#define LINUX_CAP_IOE_ADDR        0x43
#define LINUX_CAP_POWER_LED       "/sys/class/leds/ext_5v_out/brightness"

// LoRa — SX1262 on the cap. SPI and CS (CE1) belong to the spidev driver.
#define LORA_SPI_SCK              -1
#define LORA_SPI_MISO             -1
#define LORA_SPI_MOSI             -1
#define LORA_CS                   -1
#define LORA_DIO1                 23
#define LORA_RST                  26
#define LORA_BUSY                 22
#define LORA_FEM_POWER_PIN        -1
#define LORA_FEM_ENABLE_PIN       -1
#define LORA_FEM_TX_MODE_PIN      -1
#define MESH_TCXO_V             3.0f

// Display — already landscape in the kernel.
#define TFT_LANDSCAPE_W          320
#define TFT_LANDSCAPE_H          170
#define TFT_BRIGHTNESS_DEFAULT   150

// The web config listens on the port in NVS cs/webPort (web_port.h), set from
// the on-screen prompt: port 80 needs root.
#define CS_WEB_PORT_SETTING        1
#define CS_SYSTEM_WIFI             1
