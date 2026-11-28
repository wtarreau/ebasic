# SPDX-License-Identifier: MIT
# ebasic for ESP8266_RTOS_SDK v3.4 (ESP8266, e.g. Wemos D1 mini), using
# the sources of ../esp32:
#   . $IDF_PATH/export.sh; idf.py build flash monitor
cmake_minimum_required(VERSION 3.5)
# espux, the hardware and system layer shared with esp32shell, from the
# repository next to this one unless ESPUX_PATH says otherwise
set(ESPUX_PATH ${CMAKE_CURRENT_LIST_DIR}/../../../espux CACHE PATH "espux repository")
list(APPEND EXTRA_COMPONENT_DIRS ${ESPUX_PATH}/components)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(ebasic)
