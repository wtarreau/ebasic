# SPDX-License-Identifier: MIT
# ebasic for ESP-IDF (ESP32, ESP32-S2/S3, ESP32-C3/C6...):
#   . $IDF_PATH/export.sh; idf.py set-target esp32; idf.py build flash monitor
cmake_minimum_required(VERSION 3.16)
# espux, the hardware and system layer shared with esp32shell, from the
# repository next to this one unless ESPUX_PATH says otherwise
set(ESPUX_PATH ${CMAKE_CURRENT_LIST_DIR}/../../../espux CACHE PATH "espux repository")
list(APPEND EXTRA_COMPONENT_DIRS ${ESPUX_PATH}/idf)
# esp32shell for SHELL (CONFIG_EBASIC_ESH), when its repository is there
set(ESH_PATH ${CMAKE_CURRENT_LIST_DIR}/../../../esp32shell CACHE PATH "esp32shell repository")
if(EXISTS ${ESH_PATH}/port/esp32/components/esh)
	list(APPEND EXTRA_COMPONENT_DIRS ${ESH_PATH}/port/esp32/components)
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(ebasic)
