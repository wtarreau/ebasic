# SPDX-License-Identifier: MIT
set(E ../../esp32/main)
idf_component_register(
	SRCS "${E}/main.c" "${E}/port_esp32.c" "${E}/ext_esp32.c" "../../../glue/hw_espux.c"
	     "../../../core/basic.c"
	INCLUDE_DIRS "${E}" "../../../include"
	REQUIRES spiffs esp8266 pthread espux)

# the version from git, in a header rewritten only when it changes
set(vh ${CMAKE_CURRENT_BINARY_DIR}/bas_version.h)
add_custom_target(ebasic_version ALL
	COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/../../../tools/version.sh -o ${vh}
	BYPRODUCTS ${vh} VERBATIM)
add_dependencies(${COMPONENT_LIB} ebasic_version)
target_include_directories(${COMPONENT_LIB} PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(${COMPONENT_LIB} PRIVATE BAS_VERSION_H "BAS_HOME=\"FLASH:\"")

# prepared file system with the examples, written by "idf.py flash"
set(img ${CMAKE_BINARY_DIR}/storage.bin)
add_custom_target(storage_image ALL
	COMMAND python ${CMAKE_CURRENT_SOURCE_DIR}/../spiffsgen.py
		--page-size 256 --block-size 4096 --obj-name-len 32 --meta-len 4
		--use-magic --use-magic-len --aligned-obj-ix-tables
		0x100000 ${CMAKE_CURRENT_SOURCE_DIR}/../../../examples ${img}
	COMMENT "Generating the SPIFFS image of the examples")
esptool_py_flash_project_args(storage 0x100000 ${img} FLASH_IN_PROJECT)
