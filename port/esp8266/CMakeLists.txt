# SPDX-License-Identifier: MIT
# ebasic for ESP8266_RTOS_SDK v3.4 (ESP8266, e.g. Wemos D1 mini), using
# the sources of ../esp32:
#   . $IDF_PATH/export.sh; idf.py build flash monitor
cmake_minimum_required(VERSION 3.5)
# espux, the hardware and system layer shared with esp32shell, from the
# repository next to this one unless ESPUX_PATH says otherwise
set(ESPUX_PATH ${CMAKE_CURRENT_LIST_DIR}/../../../espux CACHE PATH "espux repository")
list(APPEND EXTRA_COMPONENT_DIRS ${ESPUX_PATH}/idf)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(ebasic)

# ebasic-full.bin: the whole flash content in one file, to write at 0x0
# (see README)
idf_build_get_property(python PYTHON)
add_custom_target(full_image ALL
	COMMAND ${python} ${CMAKE_CURRENT_LIST_DIR}/tools/merge_image.py
		${CMAKE_BINARY_DIR} ${CMAKE_BINARY_DIR}/ebasic-full.bin
	DEPENDS gen_project_binary bootloader partition_table storage_image
	VERBATIM)
