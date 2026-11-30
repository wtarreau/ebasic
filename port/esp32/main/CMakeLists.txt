# SPDX-License-Identifier: MIT
# glue has the optional units: hardware and networking statements over
# espux, shared with the other ports (headers in include/)
set(srcs "main.c" "port_esp32.c" "ext_esp32.c" "../../../glue/hw_espux.c" "../../../core/basic.c")
set(incs "." "../../../include")
# names without device are on the internal flash, "FLASH:"
set(defs "BAS_HOME=\"FLASH:\"")

# a display: the graphics statements and the LCD console
if(CONFIG_UX_LCD_ILI9341)
	list(APPEND srcs "keys_odroid.c" "../../../glue/lcdcon.c" "../../../glue/lcdkeys.c")
	if(CONFIG_EBASIC_LCD_FONT_16)
		list(APPEND defs "LCD_FONT_H=16")
	endif()
	list(APPEND defs "BAS_GRAPHICS=1" "BAS_GFX_BPP=${CONFIG_EBASIC_LCD_BPP}" "BAS_ROWS=30")
endif()

# BTKEYB, for espux's Bluetooth keyboard on the LCD console
if(CONFIG_EBASIC_BT_KEYBOARD)
	list(APPEND srcs "keys_bt.c")
endif()

# Wi-Fi, and the core's networking statements over it (glue/ with
# espux's sockets)
if(CONFIG_EBASIC_WIFI)
	list(APPEND srcs "net_esp32.c" "../../../glue/net_espux.c")
	list(APPEND defs "BAS_NET=1" "NET_NTP_SERVER=\"${CONFIG_EBASIC_NTP_SERVER}\"")
	if(CONFIG_EBASIC_QEMU_ETH)
		list(APPEND defs "NET_QEMU_ETH=1")
	endif()
endif()

# SHELL, with esp32shell's component (found by ../CMakeLists.txt)
if(CONFIG_EBASIC_ESH)
	list(APPEND srcs "shell_esp32.c")
	list(APPEND defs "BAS_ESH=1")
endif()

idf_component_register(
	SRCS ${srcs}
	INCLUDE_DIRS ${incs}
	REQUIRES espux esp_timer nvs_flash esp_wifi esp_netif lwip esp_eth)
# linked here: the requirements above are read before the configuration
if(CONFIG_EBASIC_ESH)
	idf_component_get_property(esh_lib esh COMPONENT_LIB)
	target_link_libraries(${COMPONENT_LIB} PRIVATE ${esh_lib})
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE ${defs})

# the version from git, in a header rewritten only when it changes
set(vh ${CMAKE_CURRENT_BINARY_DIR}/bas_version.h)
add_custom_target(ebasic_version ALL
	COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/../../../tools/version.sh -o ${vh}
	BYPRODUCTS ${vh} VERBATIM)
add_dependencies(${COMPONENT_LIB} ebasic_version)
target_include_directories(${COMPONENT_LIB} PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(${COMPONENT_LIB} PRIVATE BAS_VERSION_H)

# prepared file system with the examples, written by "idf.py flash"
# (littlefs comes with espux)
littlefs_create_partition_image(storage ../../../examples FLASH_IN_PROJECT)
