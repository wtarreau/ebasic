# SPDX-License-Identifier: MIT
set(srcs "main.c" "port_esp32.c" "ext_esp32.c" "../../hw/hw_ux.c" "../../../src/basic.c")
set(incs "." "../../../include" "../../hw")
# names without device are on the internal flash, "FLASH:"
set(defs "BAS_HOME=\"FLASH:\"")

# a display: the graphics statements and the LCD console
if(CONFIG_UX_LCD_ILI9341)
	list(APPEND srcs "keys_odroid.c" "../../lcd/lcdcon.c" "../../lcd/lcdkeys.c")
	list(APPEND incs "../../lcd")
	if(CONFIG_EBASIC_LCD_FONT_16)
		list(APPEND defs "LCD_FONT_H=16")
	endif()
	list(APPEND defs "BAS_GRAPHICS=1" "BAS_GFX_BPP=${CONFIG_EBASIC_LCD_BPP}" "BAS_ROWS=30")
endif()

# BTKEYB, for espux's Bluetooth keyboard on the LCD console
if(CONFIG_EBASIC_BT_KEYBOARD)
	list(APPEND srcs "keys_bt.c")
endif()

# Wi-Fi, and the core's networking statements over it
# (port/net/net_lwip.c, shared with the Wio Terminal's port)
if(CONFIG_EBASIC_WIFI)
	list(APPEND srcs "net_esp32.c" "../../net/net_lwip.c")
	list(APPEND incs "../../net")
	list(APPEND defs "BAS_NET=1" "NET_NTP_SERVER=\"${CONFIG_EBASIC_NTP_SERVER}\"")
	if(CONFIG_EBASIC_QEMU_ETH)
		list(APPEND defs "NET_QEMU_ETH=1")
	endif()
endif()

idf_component_register(
	SRCS ${srcs}
	INCLUDE_DIRS ${incs}
	REQUIRES espux esp_timer nvs_flash esp_wifi esp_netif lwip esp_eth)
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
