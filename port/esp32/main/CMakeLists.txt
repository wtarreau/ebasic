idf_component_register(
	SRCS "main.c" "port_esp32.c" "ext_esp32.c" "../../../src/basic.c"
	INCLUDE_DIRS "." "../../../include"
	REQUIRES esp_driver_uart esp_driver_gpio esp_driver_usb_serial_jtag
	         esp_driver_sdmmc esp_driver_sdspi esp_driver_spi fatfs
	         esp_timer littlefs)

# prepared files system with the examples, written by "idf.py flash"
littlefs_create_partition_image(storage ../../../examples FLASH_IN_PROJECT)
