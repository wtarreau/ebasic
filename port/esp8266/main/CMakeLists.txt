# SPDX-License-Identifier: MIT
set(E ../../esp32/main)
idf_component_register(
	SRCS "${E}/main.c" "${E}/port_esp32.c" "${E}/ext_esp32.c" "../../../src/basic.c"
	INCLUDE_DIRS "${E}" "../../../include"
	REQUIRES spiffs esp8266 pthread)

# prepared file system with the examples, written by "idf.py flash"
set(img ${CMAKE_BINARY_DIR}/storage.bin)
add_custom_target(storage_image ALL
	COMMAND python ${CMAKE_CURRENT_SOURCE_DIR}/../spiffsgen.py
		--page-size 256 --block-size 4096 --obj-name-len 32 --meta-len 4
		--use-magic --use-magic-len --aligned-obj-ix-tables
		0x100000 ${CMAKE_CURRENT_SOURCE_DIR}/../../../examples ${img}
	COMMENT "Generating the SPIFFS image of the examples")
esptool_py_flash_project_args(storage 0x100000 ${img} FLASH_IN_PROJECT)
