# Werkzeug Toolbelt (README.md).
#
#   mkdir build && cd build && cmake .. && make
#
# builds
#   toolbelt.uf2      the installer: drop it on the RP2040's own drive (BOOT
#                     held while pressing RESET); it installs the Toolbelt
#                     that fits the board's flash and restarts into it
#   toolbelt_4m.*     Toolbelt for 4 MB boards, linked at 0x103E0000
#   toolbelt_1m.*     Toolbelt for 1 MB boards, linked at 0x100E0000
# and, with -DTB_TESTS=1, nothing more: the host tests are in test/ (make -C test).

cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD machdyne_werkzeug CACHE STRING "Board type")
# The SDK's Werkzeug board file says 1 MB of flash, and the SDK's flash
# routines refuse (hard_assert) any write beyond PICO_FLASH_SIZE_BYTES. Toolbelt
# and its installer write up to the top of a 4 MB chip, so: the largest
# Werkzeug's size (it is only that upper limit; tb_layout.h decides the rest).
set(PICO_FLASH_SIZE_BYTES 4194304)
add_compile_definitions(PICO_FLASH_SIZE_BYTES=4194304)
include(pico_sdk_import.cmake)
project(toolbelt C CXX ASM)
pico_sdk_init()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(TB ${CMAKE_CURRENT_LIST_DIR})
set(TB_BIN2C ${Python3_EXECUTABLE} ${TB}/tools/bin2c.py)

set(TB_CORE
	${TB}/src/tb_crc.c ${TB}/src/tb_image.c ${TB}/src/tb_copy.c ${TB}/src/tb_disk.c
	${TB}/src/tb_state.c ${TB}/src/tb_config.c ${TB}/src/tb_menu.c ${TB}/src/tb_boot.c
	${TB}/src/tb_sys.c ${TB}/src/diskio.c)

add_library(tb_fatfs STATIC ${TB}/fatfs/ff.c ${TB}/fatfs/ffunicode.c)
target_include_directories(tb_fatfs PUBLIC ${TB}/fatfs ${TB}/src)
target_compile_options(tb_fatfs PRIVATE -w)

# Toolbelt for one layout: its flash set-up code (the SDK's boot2_w25q080
# with the exit of boot2/), and Toolbelt linked at the top of the flash.
function(toolbelt_variant NAME LAYOUT ORIGIN LENGTH)
	set(B2 ${NAME}_boot2)
	pico_define_boot_stage2(${B2} ${PICO_SDK_PATH}/src/rp2040/boot_stage2/boot2_w25q080.S)
	target_include_directories(${B2} BEFORE PRIVATE ${TB}/boot2)
	target_compile_definitions(${B2} PRIVATE TB_ENTRY=${ORIGIN})
	set(B2H ${CMAKE_CURRENT_BINARY_DIR}/${NAME}/tb_boot2.h)
	add_custom_command(OUTPUT ${B2H}
		DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/${B2}.bin ${TB}/tools/bin2c.py
		COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/${NAME}
		COMMAND ${TB_BIN2C} --boot2 ${CMAKE_CURRENT_BINARY_DIR}/${B2}.bin ${B2H} tb_boot2
		VERBATIM)

	set(TB_ORIGIN ${ORIGIN})
	set(TB_LENGTH ${LENGTH})
	configure_file(${TB}/src/toolbelt.ld.in ${CMAKE_CURRENT_BINARY_DIR}/${NAME}.ld @ONLY)

	add_executable(${NAME}
		${TB}/src/main.c ${TB}/src/usb.c ${TB}/src/tb_early.c ${TB}/src/tb_flash_rp2040.c
		${TB_CORE} ${B2H})
	target_compile_definitions(${NAME} PRIVATE TB_LAYOUT_${LAYOUT}=1
		PICO_STACK_SIZE=0x1000)
	# the early entry runs before the C runtime: no calls the compiler might
	# add for loops (memset, memcpy go through ROM tables set up later)
	set_source_files_properties(${TB}/src/tb_early.c ${TB}/src/tb_crc.c ${TB}/src/tb_boot.c
		${TB}/src/tb_state.c PROPERTIES COMPILE_OPTIONS "-fno-tree-loop-distribute-patterns")
	target_include_directories(${NAME} PRIVATE ${TB}/src ${CMAKE_CURRENT_BINARY_DIR}/${NAME})
	target_compile_options(${NAME} PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation)
	pico_set_linker_script(${NAME} ${CMAKE_CURRENT_BINARY_DIR}/${NAME}.ld)
	pico_set_program_name(${NAME} "Werkzeug Toolbelt")
	pico_set_program_version(${NAME} "1.0")
	pico_set_program_url(${NAME} "https://github.com/machdyne/werkzeug")
	target_link_libraries(${NAME} pico_stdlib pico_unique_id pico_bootrom hardware_flash
		hardware_watchdog hardware_sync tinyusb_device tb_fatfs)
	pico_add_extra_outputs(${NAME})
endfunction()

toolbelt_variant(toolbelt_4m 4M 0x103E0000 0x1F000)
toolbelt_variant(toolbelt_1m 1M 0x100E0000 0x1F000)

# The installer: an ordinary app at the start of the flash, carrying both.
set(INST_H ${CMAKE_CURRENT_BINARY_DIR}/installer/payload.h)
add_custom_command(OUTPUT ${INST_H}
	DEPENDS toolbelt_4m toolbelt_1m ${TB}/tools/bin2c.py
		${CMAKE_CURRENT_BINARY_DIR}/toolbelt_4m_boot2.bin ${CMAKE_CURRENT_BINARY_DIR}/toolbelt_1m_boot2.bin
	COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/installer
	COMMAND ${TB_BIN2C} --pad 4096 ${CMAKE_CURRENT_BINARY_DIR}/toolbelt_4m.bin ${CMAKE_CURRENT_BINARY_DIR}/installer/tb4m.h tb_image_4m
	COMMAND ${TB_BIN2C} --pad 4096 ${CMAKE_CURRENT_BINARY_DIR}/toolbelt_1m.bin ${CMAKE_CURRENT_BINARY_DIR}/installer/tb1m.h tb_image_1m
	COMMAND ${TB_BIN2C} --boot2 ${CMAKE_CURRENT_BINARY_DIR}/toolbelt_4m_boot2.bin ${CMAKE_CURRENT_BINARY_DIR}/installer/b4m.h tb_boot2_4m
	COMMAND ${TB_BIN2C} --boot2 ${CMAKE_CURRENT_BINARY_DIR}/toolbelt_1m_boot2.bin ${CMAKE_CURRENT_BINARY_DIR}/installer/b1m.h tb_boot2_1m
	COMMAND ${CMAKE_COMMAND} -E echo "#include \"tb4m.h\"" > ${INST_H}
	COMMAND ${CMAKE_COMMAND} -E echo "#include \"tb1m.h\"" >> ${INST_H}
	COMMAND ${CMAKE_COMMAND} -E echo "#include \"b4m.h\"" >> ${INST_H}
	COMMAND ${CMAKE_COMMAND} -E echo "#include \"b1m.h\"" >> ${INST_H}
	VERBATIM)

add_executable(toolbelt ${TB}/installer/installer.c ${TB}/src/tb_crc.c ${TB}/src/tb_state.c ${INST_H})
target_include_directories(toolbelt PRIVATE ${TB}/src ${CMAKE_CURRENT_BINARY_DIR}/installer)
target_compile_options(toolbelt PRIVATE -Wall -Wextra -Wno-unused-parameter)
pico_set_program_name(toolbelt "Werkzeug Toolbelt installer")
pico_set_program_version(toolbelt "1.0")
pico_set_program_url(toolbelt "https://github.com/machdyne/werkzeug")
target_link_libraries(toolbelt pico_stdlib hardware_flash hardware_watchdog hardware_sync)
pico_add_extra_outputs(toolbelt)
