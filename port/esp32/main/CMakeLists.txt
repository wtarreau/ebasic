# SPDX-License-Identifier: MIT
set(srcs "main.c" "port_esp32.c" "ext_esp32.c" "hw_esp32.c" "ramfs_esp32.c" "../../../src/basic.c")
set(incs "." "../../../include")
# names without device are on the internal flash, "FLASH:"
set(defs "BAS_HOME=\"FLASH:\"")

# a display: the graphics statements and the LCD console
if(CONFIG_EBASIC_LCD_ILI9341)
	list(APPEND srcs "lcd_esp32.c" "keys_odroid.c" "../../lcd/lcdcon.c" "../../lcd/lcdkeys.c")
	list(APPEND incs "../../lcd")
	if(CONFIG_EBASIC_LCD_FONT_16)
		list(APPEND srcs "../../lcd/font8x16.c")
		list(APPEND defs "LCD_FONT_H=16")
	else()
		list(APPEND srcs "../../lcd/font8x8.c")
	endif()
	list(APPEND defs "BAS_GRAPHICS=1" "BAS_GFX_BPP=${CONFIG_EBASIC_LCD_BPP}" "BAS_ROWS=30")
endif()

# a Bluetooth keyboard for the LCD console (the requirements are listed
# below in all cases: they are resolved before the configuration is read)
if(CONFIG_EBASIC_BT_KEYBOARD)
	list(APPEND srcs "keys_bt.c")
endif()

# Wi-Fi, and the core's networking statements over it
if(CONFIG_EBASIC_WIFI)
	list(APPEND srcs "net_esp32.c")
	list(APPEND defs "BAS_NET=1")
endif()

idf_component_register(
	SRCS ${srcs}
	INCLUDE_DIRS ${incs}
	REQUIRES esp_driver_uart esp_driver_gpio esp_driver_usb_serial_jtag
	         esp_driver_sdmmc esp_driver_sdspi esp_driver_spi esp_driver_ledc esp_driver_i2c esp_driver_pcnt esp_adc espux fatfs
	         esp_timer littlefs bt esp_hid nvs_flash esp_wifi esp_netif lwip esp_eth)
target_compile_definitions(${COMPONENT_LIB} PRIVATE ${defs})

# the version from git, in a header rewritten only when it changes
set(vh ${CMAKE_CURRENT_BINARY_DIR}/bas_version.h)
add_custom_target(ebasic_version ALL
	COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/../../../tools/version.sh -o ${vh}
	BYPRODUCTS ${vh} VERBATIM)
add_dependencies(${COMPONENT_LIB} ebasic_version)
target_include_directories(${COMPONENT_LIB} PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(${COMPONENT_LIB} PRIVATE BAS_VERSION_H)

# prepared files system with the examples, written by "idf.py flash"
littlefs_create_partition_image(storage ../../../examples FLASH_IN_PROJECT)
