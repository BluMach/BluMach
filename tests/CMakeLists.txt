# BluMach host-side contract tests. These tests exercise deterministic emulator
# logic with bounded test doubles and do not require firmware or guest media.

function(blumach_add_host_contract target source)
    add_executable(${target} ${source} ${ARGN})
    target_compile_features(${target} PRIVATE c_std_11)
    target_include_directories(${target} PRIVATE
        "${PROJECT_SOURCE_DIR}/src/include"
        "${PROJECT_SOURCE_DIR}/src/cpu"
        "${PROJECT_SOURCE_DIR}/src/codegen"
        "${PROJECT_SOURCE_DIR}/src/codegen_new"
        "${PROJECT_BINARY_DIR}/src/include"
    )
    if(CMAKE_SYSTEM_NAME MATCHES "Linux")
        target_compile_definitions(${target} PRIVATE
            _FILE_OFFSET_BITS=64
            _LARGEFILE_SOURCE=1
            _LARGEFILE64_SOURCE=1
        )
    endif()

    # The contracts use assert() as their test oracle, including in Release
    # configurations where the application itself defines NDEBUG.
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX /UNDEBUG)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Werror -UNDEBUG)
    endif()

    add_test(NAME "host-contract.${target}" COMMAND ${target})
    set_tests_properties("host-contract.${target}" PROPERTIES TIMEOUT 30)
endfunction()

function(blumach_enable_dead_code_elimination target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /Gy)
        target_link_options(${target} PRIVATE /OPT:REF)
    else()
        target_compile_options(${target} PRIVATE -ffunction-sections -fdata-sections)
        if(APPLE)
            target_link_options(${target} PRIVATE "LINKER:-dead_strip")
        else()
            target_link_options(${target} PRIVATE "LINKER:--gc-sections")
        endif()
    endif()
endfunction()

blumach_add_host_contract(machine-runtime-controls machine_runtime_controls_test.c)
blumach_add_host_contract(vx0-nmi vx0_nmi_test.c)
blumach_add_host_contract(vx0-nmi-legacy vx0_nmi_test.c)
target_compile_definitions(vx0-nmi-legacy PRIVATE OLD_NMI_BEHAVIOR)

# Isolate the real legacy operand reader without duplicating its implementation
# or linking the complete emulator. Fail configuration if its boundary changes.
set(vx0_source "${PROJECT_SOURCE_DIR}/src/cpu/vx0.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${vx0_source}")
file(READ "${vx0_source}" vx0_text)
string(REPLACE "\r\n" "\n" vx0_text "${vx0_text}")
string(FIND "${vx0_text}" "static uint64_t\ngeteaq(void)\n" vx0_qword_start)
string(FIND "${vx0_text}" "\nstatic void\nread_ea(" vx0_qword_end)
if(vx0_qword_start LESS 0 OR vx0_qword_end LESS vx0_qword_start)
    message(FATAL_ERROR "Cannot isolate V30 qword reader for its regression test")
endif()
math(EXPR vx0_qword_length "${vx0_qword_end} - ${vx0_qword_start}")
string(SUBSTRING "${vx0_text}" ${vx0_qword_start} ${vx0_qword_length} vx0_qword_reader)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/vx0_geteaq.inc" "${vx0_qword_reader}")
blumach_add_host_contract(vx0-fpu-memory vx0_fpu_memory_test.c)
target_include_directories(vx0-fpu-memory PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

set(vx0_biu_source "${PROJECT_SOURCE_DIR}/src/cpu/vx0_biu.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${vx0_biu_source}")
file(READ "${vx0_biu_source}" vx0_biu_text)
string(REPLACE "\r\n" "\n" vx0_biu_text "${vx0_biu_text}")
string(FIND "${vx0_biu_text}" "void\nwait_vx0(" vx0_wait_start)
string(FIND "${vx0_biu_text}" "\n/* This is for external subtraction of cycles" vx0_wait_end)
if(vx0_wait_start LESS 0 OR vx0_wait_end LESS vx0_wait_start)
    message(FATAL_ERROR "Cannot isolate V30 BIU wait for its regression test")
endif()
math(EXPR vx0_wait_length "${vx0_wait_end} - ${vx0_wait_start}")
string(SUBSTRING "${vx0_biu_text}" ${vx0_wait_start} ${vx0_wait_length} vx0_wait_reader)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/vx0_wait.inc" "${vx0_wait_reader}")
blumach_add_host_contract(vx0-wait vx0_wait_test.c)
target_include_directories(vx0-wait PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
blumach_add_host_contract(pcs86-speed pcs86_speed_test.c
    "${PROJECT_SOURCE_DIR}/src/cpu/vx0_clock.c")
blumach_enable_dead_code_elimination(pcs86-speed)
# Compile only the board register handlers: the machine entry points are
# excluded, because COFF linkers (Clang ARM64) resolve them before --gc-sections.
target_compile_definitions(pcs86-speed PRIVATE BLUMACH_PCS86_BOARD_CONTRACT)
if(NOT MSVC)
    # The included legacy board header has an unrelated qualified int return;
    # helpers used only by the excluded entry points are not referenced.
    target_compile_options(pcs86-speed PRIVATE -Wno-ignored-qualifiers
        -Wno-unused-function -Wno-unused-variable)
endif()
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
    # MinGW retains public entry points from an included board implementation.
    # Internalize this harness only, so unrelated constructors are eliminated;
    # the real register handlers below remain exercised by main().
    set_source_files_properties(pcs86_speed_test.c PROPERTIES
        COMPILE_OPTIONS "-fwhole-program")
endif()
blumach_add_host_contract(m15-lcd-palette m15_lcd_palette_test.c)
target_sources(m15-lcd-palette PRIVATE "${PROJECT_SOURCE_DIR}/src/video/video_panel.c")
blumach_add_host_contract(machine-sound-policy machine_sound_policy_test.c "${PROJECT_SOURCE_DIR}/src/machine/machine_sound_policy.c")
blumach_add_host_contract(video-panel video_panel_test.c "${PROJECT_SOURCE_DIR}/src/video/video_panel.c")
blumach_add_host_contract(et6000-shadow et6000_shadow_test.c "${PROJECT_SOURCE_DIR}/src/chipset/et6000.c")
blumach_add_host_contract(selected-firmware selected_firmware_test.c "${PROJECT_SOURCE_DIR}/src/device_bios.c")
blumach_add_host_contract(toshiba-aform-slot toshiba_aform_slot_test.c)

# Production floppy controller, track engine and raw image reader on a
# generated disk. Only the test itself is held to -Werror.
if(NOT MSVC)
    set(fdc_scan_sources
        "${PROJECT_SOURCE_DIR}/src/floppy/fdc.c"
        "${PROJECT_SOURCE_DIR}/src/floppy/fdd.c"
        "${PROJECT_SOURCE_DIR}/src/floppy/fdd_86f.c"
        "${PROJECT_SOURCE_DIR}/src/floppy/fdd_img.c"
        "${PROJECT_SOURCE_DIR}/src/utils/crc.c"
        "${PROJECT_SOURCE_DIR}/src/utils/fifo.c")
    set_source_files_properties(${fdc_scan_sources} PROPERTIES COMPILE_OPTIONS "-Wno-error")
    blumach_add_host_contract(fdc-scan fdc_scan_test.c ${fdc_scan_sources})
    # The production sources use GNU extensions.
    set_target_properties(fdc-scan PROPERTIES C_EXTENSIONS ON)
    target_include_directories(fdc-scan PRIVATE "${PROJECT_SOURCE_DIR}/src/floppy/lzf")
    if(UNIX)
        target_link_libraries(fdc-scan PRIVATE m)
    endif()
endif()
blumach_add_host_contract(t5100-platform t5100_platform_test.c)
target_sources(t5100-platform PRIVATE "${PROJECT_SOURCE_DIR}/src/video/video_panel.c")
blumach_enable_dead_code_elimination(t5100-platform)

blumach_add_host_contract(t5200-display-hotkey t5200_display_hotkey_test.c)
if(NOT MSVC)
    target_compile_options(t5200-display-hotkey PRIVATE -Wno-ignored-qualifiers)
endif()

blumach_add_host_contract(t3200-mfm t3200_mfm_test.c)
blumach_enable_dead_code_elimination(t3200-mfm)
if(NOT MSVC)
    target_compile_options(t3200-mfm PRIVATE -Wno-empty-body)
endif()

blumach_add_host_contract(m15plus-hdu m15plus_hdu_test.c)
blumach_enable_dead_code_elimination(m15plus-hdu)
if(NOT MSVC)
    # Including the existing XTA implementation also parses its unused legacy
    # constructors and logging macros; keep their warning policy unchanged.
    target_compile_options(m15plus-hdu PRIVATE -Wno-empty-body -Wno-implicit-fallthrough)
endif()

blumach_add_host_contract(t3200-ags
    t3200_ags_test.c
    "${PROJECT_SOURCE_DIR}/src/io.c"
)
blumach_enable_dead_code_elimination(t3200-ags)
target_sources(t3200-ags PRIVATE "${PROJECT_SOURCE_DIR}/src/video/video_panel.c")

blumach_add_host_contract(coremach-engine-detect
    coremach_engine_test.c
    "${PROJECT_SOURCE_DIR}/src/coremach_engine.c"
)

# A [CoreMach] configuration never reaches the 86Box core or config_save(),
# whether or not this build includes CoreMach.
if(QT AND TARGET 86Box)
    if(BLUMACH_COREMACH_ENABLED)
        set(coremach_built ON)
    else()
        set(coremach_built OFF)
    endif()
    add_test(NAME coremach-startup-guard
        COMMAND "${CMAKE_COMMAND}"
            "-DBLUMACH=$<TARGET_FILE:86Box>"
            "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/coremach-startup-guard"
            "-DCOREMACH_BUILT=${coremach_built}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/coremach_startup_guard.cmake")
    set_tests_properties(coremach-startup-guard PROPERTIES TIMEOUT 300)
endif()

# CoreMach bridge contracts on synthetic data; no firmware is needed.
if(QT)
    find_package(Qt6 COMPONENTS Core Gui Widgets Test REQUIRED)
    add_executable(coremach-bridge
        coremach_bridge_test.cpp
        "${PROJECT_SOURCE_DIR}/src/qt/qt_coremach_profile.cpp"
    )
    set_target_properties(coremach-bridge PROPERTIES AUTOMOC ON)
    target_include_directories(coremach-bridge PRIVATE "${PROJECT_SOURCE_DIR}/src/qt")
    get_property(catalog_json GLOBAL PROPERTY BLUMACH_CATALOG_JSON)
    target_compile_definitions(coremach-bridge PRIVATE
        "BLUMACH_TEST_CATALOG_JSON=\"${catalog_json}\"")
    target_link_libraries(coremach-bridge PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test)
    if(BLUMACH_COREMACH_ENABLED)
        # Without BLUMACH_COREMACH_OPENAL the sound output is silent here.
        target_sources(coremach-bridge PRIVATE
            "${PROJECT_SOURCE_DIR}/src/qt/qt_coremach_audio.cpp"
            "${PROJECT_SOURCE_DIR}/src/qt/qt_coremach_buzzer.cpp"
            "${PROJECT_SOURCE_DIR}/src/qt/qt_coremach_display.cpp"
            "${PROJECT_SOURCE_DIR}/src/qt/qt_coremach_keys.cpp"
            "${PROJECT_SOURCE_DIR}/src/qt/qt_coremach_lcd.cpp"
            "${PROJECT_SOURCE_DIR}/src/qt/qt_coremach_session.cpp"
            "${PROJECT_SOURCE_DIR}/src/qt/qt_coremach_tape.cpp")
        target_compile_definitions(coremach-bridge PRIVATE BLUMACH_COREMACH)
        target_link_libraries(coremach-bridge PRIVATE blumach_coremach_systems)
    endif()
    add_test(NAME coremach-bridge COMMAND coremach-bridge)
    set_tests_properties(coremach-bridge PROPERTIES TIMEOUT 120 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# Exercise the production range recalculation with bounded mapping fixtures.
set(mem_map_source "${PROJECT_SOURCE_DIR}/src/mem/mem.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${mem_map_source}")
file(READ "${mem_map_source}" mem_map_text)
string(REPLACE "\r\n" "\n" mem_map_text "${mem_map_text}")
string(FIND "${mem_map_text}" "static __inline int\nmem_mapping_access_allowed(" mem_map_start)
string(FIND "${mem_map_text}" "\nvoid\nmem_set_wp(" mem_map_end)
if(mem_map_start LESS 0 OR mem_map_end LESS mem_map_start)
    message(FATAL_ERROR "Cannot isolate memory mapping recalculation for its regression test")
endif()
math(EXPR mem_map_length "${mem_map_end} - ${mem_map_start}")
string(SUBSTRING "${mem_map_text}" ${mem_map_start} ${mem_map_length} mem_map_impl)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/mem_mapping_recalc.inc" "${mem_map_impl}")
blumach_add_host_contract(mem-mapping-range mem_mapping_range_test.c)
target_include_directories(mem-mapping-range PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

# Keep the M203 contract on complete production functions, with fail-closed
# boundaries like the existing memory-map contract above.
function(blumach_extract_m203_contract output source start_marker end_marker)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
    file(READ "${source}" contract_text)
    string(REPLACE "\r\n" "\n" contract_text "${contract_text}")
    string(FIND "${contract_text}" "${start_marker}" contract_start)
    string(FIND "${contract_text}" "${end_marker}" contract_end)
    if(contract_start LESS 0 OR contract_end LESS contract_start)
        message(FATAL_ERROR "Cannot isolate production functions for ${output}")
    endif()
    math(EXPR contract_length "${contract_end} - ${contract_start}")
    string(SUBSTRING "${contract_text}" ${contract_start} ${contract_length} contract_impl)
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/${output}" "${contract_impl}")
endfunction()
set(m203_source "${PROJECT_SOURCE_DIR}/src/machine/m_at_olivetti_286.c")
blumach_extract_m203_contract(m203_memory_core.inc "${m203_source}"
    "#define OLIMCU_PAGE_SIZE" "\n/* Extended Setup F7")
blumach_extract_m203_contract(m203_memory_registers.inc "${m203_source}"
    "static uint8_t\nolivetti_pcs286s_olimcu_reg_read(" "\nstatic uint8_t\nolivetti_remap_read8(")
blumach_extract_m203_contract(m203_mapping_api.inc "${mem_map_source}"
    "void\nmem_mapping_set(" "\nvoid\nmem_a20_init(")
blumach_extract_m203_contract(m203_getpccache.inc "${mem_map_source}"
    "uint8_t *\ngetpccache(" "\nuint8_t\nread_mem_b(")
blumach_add_host_contract(m203-memory m203_memory_test.c)
target_include_directories(m203-memory PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
