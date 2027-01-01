# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      CMakeLists.txt
#       Purpose :   The library, as an ESP-IDF component. Its parts are in parts.cmake.
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
set(LIBDIR ${CMAKE_CURRENT_LIST_DIR})
if (NOT EXISTS ${LIBDIR}/../shared/environment/library.cmake)
    execute_process(COMMAND git submodule update --init source/shared WORKING_DIRECTORY ${LIBDIR}/../..)
endif()
include(${LIBDIR}/../shared/environment/library.cmake)
if (CMAKE_BUILD_EARLY_EXPANSION)
    return()                                                                        # (ESP-IDF was only asking what it needs.)
endif()
#
#       ESP-IDF turns jump tables off, as they are in flash, and code that runs while the flash
#       can't be read mustn't need them. Without one, choosing each of Z80 instructions is a
#       chain of compares. The machine doesn't run then, and its table is in internal RAM (linker.lf).
#
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/enterprise/src/enterprise_machine.c PROPERTIES
    COMPILE_OPTIONS "-fjump-tables;-ftree-switch-conversion")
#
#       Display lines in each waiting row : fewer than the usual 8 take less internal RAM.
#
target_compile_definitions(${COMPONENT_LIB} PRIVATE ROW_LINES=3)
