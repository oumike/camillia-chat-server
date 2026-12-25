# camillia chat server for the M5Stack CardputerZero (Linux, aarch64): src/
# built as a launcher app on the LCD. Adapted from camillia-mt's
# linux/CMakeLists.txt (see VENDORED.md); build with linux/build.sh.
cmake_minimum_required(VERSION 3.20)
if(POLICY CMP0169)
  cmake_policy(SET CMP0169 OLD)  # FetchContent_Populate: sources only, no add_subdirectory
endif()
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()
project(camillia-chat-server-czero CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(SRC ${ROOT}/src)
set(MESH ${ROOT}/lib/camillia_mesh)
set(SHIM ${CMAKE_CURRENT_SOURCE_DIR}/app/shim)
file(STRINGS ${ROOT}/VERSION APP_VERSION LIMIT_COUNT 1)
string(REGEX REPLACE "^v" "" CS_VERSION "${APP_VERSION}")

include(FetchContent)
FetchContent_Declare(radiolib
  URL https://github.com/jgromes/RadioLib/archive/refs/tags/7.8.1.tar.gz)
# rweather's Crypto (platformio.ini rweather/Crypto) as Meshtastic forks it,
# with HOST_BUILD for Linux; app/arduino_app.cpp supplies its RNG.
FetchContent_Declare(mtcrypto
  URL https://github.com/meshtastic/Crypto/archive/1c817c2f27aa4593e07d0f7e13b3dbf8d980bcae.tar.gz)
FetchContent_Declare(lvgl
  URL https://github.com/lvgl/lvgl/archive/refs/tags/v9.5.0.tar.gz)
FetchContent_Declare(pubsubclient
  URL https://github.com/knolleary/pubsubclient/archive/refs/tags/v2.8.tar.gz)
foreach(dep radiolib mtcrypto lvgl pubsubclient)
  FetchContent_GetProperties(${dep})
  if(NOT ${dep}_POPULATED)
    FetchContent_Populate(${dep})
  endif()
endforeach()

file(GLOB RADIOLIB_SRC
  ${radiolib_SOURCE_DIR}/src/*.cpp
  ${radiolib_SOURCE_DIR}/src/utils/*.cpp
  ${radiolib_SOURCE_DIR}/src/protocols/PhysicalLayer/*.cpp
  ${radiolib_SOURCE_DIR}/src/modules/SX126x/*.cpp)
add_library(radiolib STATIC ${RADIOLIB_SRC})
target_include_directories(radiolib PUBLIC ${radiolib_SOURCE_DIR}/src)
target_compile_definitions(radiolib PUBLIC RADIOLIB_EXCLUDE_APRS=1)

set(CRYPTO_DIR ${mtcrypto_SOURCE_DIR})
add_library(mtcrypto STATIC
  ${CRYPTO_DIR}/Crypto.cpp ${CRYPTO_DIR}/BigNumberUtil.cpp ${CRYPTO_DIR}/Hash.cpp
  ${CRYPTO_DIR}/SHA512.cpp ${CRYPTO_DIR}/Curve25519.cpp ${CRYPTO_DIR}/Ed25519.cpp)
target_include_directories(mtcrypto PUBLIC ${CRYPTO_DIR})
target_include_directories(mtcrypto PRIVATE ${SHIM})
target_compile_definitions(mtcrypto PUBLIC HOST_BUILD=1)

file(GLOB_RECURSE LVGL_SRC ${lvgl_SOURCE_DIR}/src/*.c)
add_library(lvgl STATIC ${LVGL_SRC})
target_include_directories(lvgl PUBLIC ${SRC} ${lvgl_SOURCE_DIR} ${SHIM})
target_compile_definitions(lvgl PUBLIC LV_CONF_INCLUDE_SIMPLE=1)

# The ESP32 builds' PubSubClient topic-length fix, applied from the same
# OLD_*/NEW_* strings in tools/patch_pubsubclient_topiclen.py.
file(READ ${ROOT}/tools/patch_pubsubclient_topiclen.py PUBSUB_PATCH)
file(READ ${pubsubclient_SOURCE_DIR}/src/PubSubClient.cpp PUBSUB_CPP)
function(pubsub_patch_string name out)
  string(FIND "${PUBSUB_PATCH}" "${name} = \"\"\"" at)
  if(at LESS 0)
    message(FATAL_ERROR "PubSubClient patch: ${name} missing")
  endif()
  string(LENGTH "${name} = \"\"\"" skip)
  math(EXPR at "${at} + ${skip}")
  string(SUBSTRING "${PUBSUB_PATCH}" ${at} -1 rest)
  string(FIND "${rest}" "\"\"\"" end)
  string(SUBSTRING "${rest}" 0 ${end} value)
  set(${out} "${value}" PARENT_SCOPE)
endfunction()
foreach(hunk READ LOOP)
  pubsub_patch_string(OLD_${hunk} old)
  pubsub_patch_string(NEW_${hunk} new)
  string(FIND "${PUBSUB_CPP}" "${old}" first)
  string(FIND "${PUBSUB_CPP}" "${old}" last REVERSE)
  if(first LESS 0 OR NOT first EQUAL last)
    message(FATAL_ERROR "PubSubClient patch: ${hunk} hunk does not match exactly once")
  endif()
  string(REPLACE "${old}" "${new}" PUBSUB_CPP "${PUBSUB_CPP}")
endforeach()
set(PUBSUB_SRC ${CMAKE_BINARY_DIR}/pubsubclient/PubSubClient.cpp)
file(CONFIGURE OUTPUT ${PUBSUB_SRC} CONTENT "${PUBSUB_CPP}" @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  ${ROOT}/tools/patch_pubsubclient_topiclen.py ${ROOT}/VERSION)

# Static mbedTLS so the device needs no extra packages.
foreach(lib mbedtls mbedx509 mbedcrypto)
  string(TOUPPER ${lib} var)
  find_library(${var}_STATIC NAMES lib${lib}.a)
  if(${var}_STATIC)
    set(${var} ${${var}_STATIC})
  else()
    find_library(${var} NAMES ${lib} REQUIRED)
  endif()
endforeach()
find_package(Threads REQUIRED)

# String/Print/Stream from the arduino-esp32 core the ESP32 builds use
# (espressif32@7.0.1 = arduino-esp32 2.0.17), so they behave identically.
set(ACORE_DIR ${CMAKE_BINARY_DIR}/arduino-core)
set(ACORE_URL https://raw.githubusercontent.com/espressif/arduino-esp32/2.0.17/cores/esp32)
foreach(f WString.h WString.cpp Print.h Print.cpp Printable.h Stream.h Stream.cpp
          StreamString.h StreamString.cpp stdlib_noniso.h stdlib_noniso.c WCharacter.h)
  if(NOT EXISTS ${ACORE_DIR}/${f})
    file(DOWNLOAD ${ACORE_URL}/${f} ${ACORE_DIR}/${f} STATUS st)
    list(GET st 0 rc)
    if(NOT rc EQUAL 0)
      file(REMOVE ${ACORE_DIR}/${f})
      message(FATAL_ERROR "download ${f}: ${st}")
    endif()
  endif()
endforeach()

# Every chat-server source but the other boards' hardware and the ESP32 OTA
# (src/boards/cardputer_zero/ota_none.cpp stands in for it).
file(GLOB APP_SRC ${SRC}/*.cpp)
list(FILTER APP_SRC EXCLUDE REGEX
  "/(status_display_oled|display_hal_[a-z0-9_]+|board_init_[a-z0-9_]+|battery_adc|battery_ads1115|xl9555|ota_update)\\.cpp$")
file(GLOB ZERO_SRC ${SRC}/boards/cardputer_zero/*.cpp)
file(GLOB MESH_SRC ${MESH}/*.cpp)
file(GLOB SHIM_SRC app/*.cpp)

add_executable(camillia-chat-server ${APP_SRC} ${ZERO_SRC} ${MESH_SRC} ${SHIM_SRC}
  ${ACORE_DIR}/WString.cpp ${ACORE_DIR}/Print.cpp ${ACORE_DIR}/Stream.cpp
  ${ACORE_DIR}/StreamString.cpp ${ACORE_DIR}/stdlib_noniso.c
  ${PUBSUB_SRC} hal/linux_hal.cpp hal/linux_board.cpp)
target_compile_definitions(camillia-chat-server PRIVATE
  CS_BOARD_HEADER="boards/cardputer_zero/board_cardputer_zero.h"
  DEVICE_CARDPUTER_ZERO=1 CS_HW_MODEL=255
  CS_VERSION="${CS_VERSION}" CS_PIO_ENV="cardputer-zero")
# app/shim first so its Arduino.h and ESP-IDF stand-ins win; ACORE_DIR for the
# String/Print/Stream headers they include.
target_include_directories(camillia-chat-server PRIVATE ${SHIM} ${ACORE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/app ${CMAKE_CURRENT_SOURCE_DIR}/hal ${SRC} ${MESH}
  ${pubsubclient_SOURCE_DIR}/src)
target_compile_options(camillia-chat-server PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17>)
target_link_libraries(camillia-chat-server PRIVATE lvgl radiolib mtcrypto
  ${MBEDTLS} ${MBEDX509} ${MBEDCRYPTO} Threads::Threads m)

# The .deb (linux/build.sh --deb): installs under /usr/share/APPLaunch, where
# the CardputerZero launcher finds its apps.
string(REGEX REPLACE "^v" "" APP_DEB_VERSION "${APP_VERSION}")
set(ICON share/images/camillia-chat-server.png)   # relative to /usr/share/APPLaunch
configure_file(install/camillia-chat-server.desktop ${CMAKE_CURRENT_BINARY_DIR}/camillia-chat-server.desktop @ONLY)
install(TARGETS camillia-chat-server RUNTIME DESTINATION share/APPLaunch/bin)
install(PROGRAMS install/camillia-chat-server-launch DESTINATION share/APPLaunch/bin)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/camillia-chat-server.desktop DESTINATION share/APPLaunch/applications)
install(FILES install/camillia-chat-server.png DESTINATION share/APPLaunch/share/images)
set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME camillia-chat-server)
set(CPACK_PACKAGE_VERSION "${APP_DEB_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "camillia-chat-server-cardputer-zero-${APP_VERSION}_arm64")
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_PACKAGE_CONTACT "oumike <michael.cojocari@gmail.com>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "camillia chat server: LoRa store-and-forward chat on the Cap LoRa-1262")
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION
  "Stores Meshtastic channel messages and serves them to camillia nodes that ask\n to catch up, with an MQTT bridge and a web config, on the M5Stack CardputerZero.")
set(CPACK_DEBIAN_PACKAGE_SECTION APPLaunch)
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE arm64)
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/oumike/camillia-chat-server")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_STRIP_FILES ON)
include(CPack)
