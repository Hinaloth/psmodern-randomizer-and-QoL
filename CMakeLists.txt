# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.20)
# Keep assertions in the optimized validation build, as in MMModern.
set(CMAKE_C_FLAGS_RELWITHDEBINFO "-O2 -g" CACHE STRING "RelWithDebInfo flags")
set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "-O2 -g" CACHE STRING "RelWithDebInfo flags")
set(CMAKE_OBJCXX_FLAGS_RELWITHDEBINFO "-O2 -g" CACHE STRING "RelWithDebInfo flags")  # macOS platform layer
project(PSModern VERSION 1.12.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PSMODERN_ROM_TESTS "Register tests requiring external ROMs" ON)
# Review R3 M1 of milestone 14: also register every test with interrupt sweeps a second time as
# <test>_full_sweep (label full_sweep), with PSMODERN_FULL_SWEEPS=1: every cycle of every swept body
# instead of the default sample (one position per instruction interval plus the test's own stride).
# Off by default: the complete suite does not run them; run them with `ctest -L full_sweep`.
option(PSMODERN_FULL_SWEEP_TESTS "Register the full interrupt sweeps (label full_sweep)" OFF)
# Milestone 19: the playthrough group (the chain links, their chain test and the
# prepared-state routes, label playthrough). Off by default: the complete suite
# does not run it; it runs at milestone closure with `ctest -L playthrough`.
option(PSMODERN_PLAYTHROUGH_TESTS "Register the playthrough group (label playthrough)" OFF)
set(PSMODERN_ROM_US "" CACHE FILEPATH "US Rev-A ROM for tests")
set(PSMODERN_ROM_BR "" CACHE FILEPATH "Brazilian ROM for tests")
set(PSMODERN_ROM_JP "" CACHE FILEPATH "Japanese text and sound source ROM for tests")
set(PSMODERN_REFERENCE_DIR "" CACHE PATH "External reference emulator output")
set(PSMODERN_REFERENCE_SHA256 "4f9168fa95b17979bababe777a42ac270f3d6399e35a6a45ef6be80528ea4511"
    CACHE STRING "Expected reference executable SHA-256 for checkpoints")
string(LENGTH "${PSMODERN_REFERENCE_SHA256}" _reference_sha256_length)
if(NOT _reference_sha256_length EQUAL 64 OR NOT PSMODERN_REFERENCE_SHA256 MATCHES "^[0-9a-f]+$")
  message(FATAL_ERROR "PSMODERN_REFERENCE_SHA256 must be 64 lowercase hexadecimal digits")
endif()
set(PSMODERN_REFERENCE_EXECUTABLE "" CACHE FILEPATH "External MesenCE build for authored driver regressions")
set(PSMODERN_Z80_TEST_DIR "" CACHE PATH "External Z80 conformance program directory")
set(PSMODERN_VDP_TEST_DIR "" CACHE PATH "External pinned VDPTest ROM and symbol directory")

if(ANDROID)
  set(SDL_SHARED ON CACHE BOOL "" FORCE)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
  set(SDL_TEST OFF CACHE BOOL "" FORCE)
  add_subdirectory("${PSMODERN_SDL2}" sdl2 EXCLUDE_FROM_ALL)
  add_compile_options(-O2)
else()
  find_package(SDL2 CONFIG REQUIRED)
  # A static SDL2 (the macOS universal build) only exports SDL2::SDL2-static.
  if(NOT TARGET SDL2::SDL2 AND TARGET SDL2::SDL2-static)
    add_library(SDL2::SDL2 ALIAS SDL2::SDL2-static)
  endif()
  add_library(redcode_z80 STATIC third_party/redcode-z80/sources/Z80.c)
  target_include_directories(redcode_z80 PUBLIC third_party/redcode-z80/API third_party/zeta/API)
  target_compile_definitions(redcode_z80 PUBLIC Z80_STATIC)
  target_compile_definitions(redcode_z80 PRIVATE Z80_WITH_Q Z80_WITH_ZILOG_NMOS_LD_A_IR_BUG)
  if(NOT MSVC)
    target_compile_options(redcode_z80 PRIVATE $<$<CONFIG:RelWithDebInfo>:-O3>)
  endif()
endif()
if(MINGW)
  # Every target added below, tests included, compiles with warnings; the
  # vendored redcode_z80 above does not. The dense one-line style is
  # intentional, hence -Wno-misleading-indentation.
  add_compile_options(-Wall -Wextra -Wpedantic -Wno-misleading-indentation)
endif()
if(NOT MSVC)
  add_compile_options($<$<CONFIG:RelWithDebInfo>:-O3>)
endif()
add_library(miniz_reader STATIC third_party/miniz/miniz.c
  third_party/miniz/miniz_tinfl.c third_party/miniz/miniz_zip.c)
target_include_directories(miniz_reader PUBLIC third_party/miniz)
target_compile_definitions(miniz_reader PUBLIC MINIZ_NO_DEFLATE_APIS MINIZ_NO_STDIO
  MINIZ_NO_TIME MINIZ_NO_ZLIB_APIS MINIZ_NO_ZLIB_COMPATIBLE_NAMES)
add_library(nuked_opll STATIC third_party/nuked-opll/opll.c)
target_include_directories(nuked_opll PUBLIC third_party/nuked-opll)
if(NOT MSVC)
  target_compile_options(nuked_opll PRIVATE $<$<CONFIG:RelWithDebInfo>:-O3>)
endif()
add_library(psmodern_hw src/hw/cpu.cpp src/hw/memory.cpp src/hw/vdp.cpp src/hw/psg.cpp src/hw/fm.cpp src/machine/console.cpp src/machine/machine.cpp src/machine/routines.cpp src/machine/comparison.cpp)
target_link_libraries(psmodern_hw PRIVATE nuked_opll)
target_include_directories(psmodern_hw PUBLIC src)
if(NOT MSVC)
  target_compile_options(psmodern_hw PRIVATE $<$<CONFIG:RelWithDebInfo>:-O3>)
endif()
add_library(psmodern_rom src/rom/rom.cpp src/rom/sha1.cpp src/rom/sha256.cpp)
target_include_directories(psmodern_rom PUBLIC src)
if(NOT MSVC)
  target_compile_options(psmodern_rom PRIVATE $<$<CONFIG:RelWithDebInfo>:-O3>)
endif()
add_library(psmodern_game
  src/game/joins.cpp
  src/game/routines.cpp src/game/interaction_messages.cpp src/game/interaction_prompts.cpp
  src/game/interaction_party.cpp src/game/interaction_state.cpp src/game/interaction_story.cpp
  src/game/interaction_handoffs.cpp src/game/interaction_replies.cpp src/game/interaction_setup.cpp
  src/game/interaction_progress.cpp src/game/interaction_companion.cpp
  src/game/interaction_letter.cpp src/game/interaction_rescue.cpp
  src/game/interaction_progression.cpp src/game/interaction_sales.cpp src/game/interaction_trade.cpp
  src/game/common.cpp src/game/dispatch.cpp src/game/arithmetic.cpp src/game/random.cpp
  src/game/encounters.cpp src/game/experience.cpp src/game/money.cpp src/game/battle_setup.cpp
  src/game/dungeon_tables.cpp src/game/dungeon_cells.cpp src/game/dungeon_movement.cpp
  src/game/dungeon_objects.cpp src/game/automap.cpp src/game/text.cpp src/game/map_screens.cpp
  src/game/map_video.cpp src/game/map_scroll.cpp src/game/map_objects.cpp src/game/map_terrain.cpp
  src/game/frame_updates.cpp src/game/map_display.cpp src/game/map_entrances.cpp
  src/game/map_modes.cpp src/game/menu_engine.cpp src/game/menu_windows.cpp src/game/menu_select.cpp
  src/game/menu_field.cpp src/game/menu_places.cpp src/game/menu_fades.cpp src/game/sound.cpp
  src/game/sound_sequence.cpp src/game/sound_output.cpp src/game/sound_voice.cpp
  src/game/sound_envelope.cpp src/game/sound_tick.cpp src/game/sound_setup.cpp
  src/game/sound_notes.cpp src/game/sound_effects.cpp src/game/sound_request.cpp
  src/game/sound_bridge.cpp src/game/japanese_sound.cpp src/game/recovery.cpp src/game/block_transfer.cpp src/game/save_menu.cpp
  src/game/battle_commands.cpp src/game/battle_turn.cpp src/game/battle_magic.cpp
  src/game/battle_sprites.cpp src/game/battle_animation.cpp src/game/scene_objects.cpp
  src/game/battle_outcomes.cpp src/game/items_field.cpp src/game/items_story.cpp
  src/game/party_helpers.cpp src/game/battle_enemy_magic.cpp src/game/battle_enemy.cpp
  src/game/battle_actor.cpp src/game/battle_damage.cpp src/game/battle_status.cpp
  src/game/field_magic.cpp src/game/dungeon_escape.cpp src/game/dungeon_load.cpp
  src/game/dungeon_layout.cpp src/game/dungeon_stream.cpp src/game/dungeon_view.cpp
  src/game/dungeon_frame.cpp src/game/dungeon_overlay.cpp src/game/video_transfer.cpp
  src/game/scenes.cpp src/game/scenes_name.cpp src/game/scenes_script.cpp
  src/game/scenes_animation.cpp src/game/scenes_persistence.cpp src/game/scenes_interaction.cpp
  src/game/scenes_visual.cpp src/game/scenes_quests.cpp src/game/menu_remainder.cpp)
target_link_libraries(psmodern_game PUBLIC psmodern_hw psmodern_rom)
if(MINGW)
  # GCC 16 reports a false -Wmaybe-uninitialized in the inlined destructor of
  # the estimating bus's optional memory copy (game/dungeon_kit.h) when it
  # inlines the sound-note segments' cost estimates.
  set_source_files_properties(src/game/sound_notes.cpp PROPERTIES COMPILE_OPTIONS -Wno-maybe-uninitialized)
endif()
# Milestone 24: the optional item randomizer (catalog, logic, seeds, image patch).
add_library(psmodern_rando src/rando/catalog.cpp src/rando/logic.cpp src/rando/generator.cpp src/rando/patch.cpp src/rando/session.cpp)
target_include_directories(psmodern_rando PUBLIC src)
target_link_libraries(psmodern_rando PUBLIC psmodern_game)
add_library(psmodern_replay src/replay/recording.cpp src/replay/verification.cpp src/replay/census.cpp)
target_link_libraries(psmodern_replay PUBLIC psmodern_game)
if(NOT ANDROID)
  # The test oracle (milestone 14): the frozen native machine on the pinned
  # core and the lockstep dual run. Linked only by the tests and the runner.
  add_library(psmodern_oracle src/oracle/native_machine.cpp src/oracle/lockstep.cpp)
  if(NOT MSVC)
    target_compile_options(psmodern_oracle PRIVATE $<$<CONFIG:RelWithDebInfo>:-O3>)
  endif()
  # The pinned Z80 core is compiled into the test oracle only (milestone 14).
  target_link_libraries(psmodern_oracle PUBLIC psmodern_hw PRIVATE redcode_z80)
  # The opcode check of the renderers compares with both game images when the
  # build knows them (test-only library; review H4).
  if(PSMODERN_ROM_US AND PSMODERN_ROM_BR)
    target_compile_definitions(psmodern_oracle PRIVATE "PSMODERN_CHECK_ROM_US=\"${PSMODERN_ROM_US}\"" "PSMODERN_CHECK_ROM_BR=\"${PSMODERN_ROM_BR}\"")
  endif()
endif()
configure_file(cmake/PSModernVersion.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/PSModernVersion.h @ONLY)
add_library(psmodern_app src/app/host.cpp src/app/touch_controls.cpp src/app/settings.cpp src/app/rom_list.cpp src/app/rom_import.cpp src/app/start_screen.cpp src/app/randomizer_screen.cpp src/app/save_store.cpp src/app/save_times.cpp src/app/frame_driver.cpp src/app/wide_view.cpp src/app/tempo_audio.cpp src/app/options_menu.cpp
  src/app/automap_store.cpp src/app/automap_screen.cpp src/app/bindings.cpp src/app/controls_screen.cpp
  src/app/language.cpp src/app/session_roms.cpp src/app/localization.cpp src/app/language_screen.cpp src/app/shared_save.cpp
  src/app/clean_background.cpp src/app/retro_font.cpp src/app/retro_screen.cpp src/app/retro_field_motion.cpp src/app/retro_helpers.cpp src/app/retro_play_text.cpp src/app/retro_cartridge.cpp src/app/retro_text.cpp src/app/retro_windows.cpp src/app/retro_menu_motion.cpp
  src/app/crt_filter.cpp src/app/crt_preference.cpp src/app/fm_audio.cpp src/app/sound_preference.cpp src/app/translation_archive.cpp src/app/translation_pack.cpp src/app/translation_grammar.cpp src/app/translation_text.cpp src/app/japanese_text.cpp src/app/translation_import.cpp src/app/translation_credits.cpp src/app/launcher_language.cpp src/app/rando_translation.cpp)
find_package(Threads REQUIRED)
target_link_libraries(psmodern_app PUBLIC psmodern_hw psmodern_rom psmodern_replay psmodern_rando PRIVATE miniz_reader Threads::Threads)
target_include_directories(psmodern_app PUBLIC ${CMAKE_CURRENT_BINARY_DIR}/generated)
if(NOT MSVC)
  target_compile_options(psmodern_game PRIVATE $<$<CONFIG:RelWithDebInfo>:-O3>)
  target_compile_options(psmodern_app PRIVATE $<$<CONFIG:RelWithDebInfo>:-O3>)
endif()
if(ANDROID)
  add_library(main SHARED src/app/main.cpp src/app/sdl_host.cpp src/app/start_loop.cpp
    src/app/platform_android.cpp src/app/android_controls.cpp)
  target_link_libraries(main PRIVATE psmodern_app SDL2::SDL2 log)
  return()
endif()
add_executable(psmodern_replay_runner src/replay/main.cpp)
set_target_properties(psmodern_replay_runner PROPERTIES OUTPUT_NAME psmodern_replay)
target_link_libraries(psmodern_replay_runner PRIVATE psmodern_replay psmodern_oracle psmodern_rando)
if(APPLE)
  enable_language(OBJCXX)
  add_library(psmodern_platform STATIC src/app/platform_macos.mm src/app/translation_download_curl.cpp)
  target_compile_options(psmodern_platform PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
  target_link_libraries(psmodern_platform PRIVATE curl "-framework AppKit" "-framework UniformTypeIdentifiers")
else()
  add_library(psmodern_platform STATIC src/app/platform_windows.cpp)
endif()
target_link_libraries(psmodern_platform PUBLIC psmodern_app SDL2::SDL2)
add_executable(psmodern src/app/main.cpp src/app/sdl_host.cpp src/app/start_loop.cpp)
if(APPLE)
  # PSModern.app: double-click from Finder. The bare executable inside
  # (Contents/MacOS/psmodern) still takes the command-line flags.
  set_target_properties(psmodern PROPERTIES MACOSX_BUNDLE TRUE OUTPUT_NAME PSModern
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/cmake/MacOSXBundleInfo.plist.in
    MACOSX_BUNDLE_BUNDLE_NAME PSModern MACOSX_BUNDLE_GUI_IDENTIFIER org.psmodern.game
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION} MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
endif()
target_link_libraries(psmodern PRIVATE psmodern_platform)
if(WIN32)
  # A GUI program: no console window on double-click. attach_parent_console()
  # keeps redirected streams and reaches the starting terminal otherwise.
  set_target_properties(psmodern PROPERTIES WIN32_EXECUTABLE TRUE)
  target_link_libraries(psmodern_platform PRIVATE comdlg32 shell32 ole32 wininet)
endif()
if(NOT APPLE)
  add_custom_command(TARGET psmodern POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE_DIR:psmodern>)
endif()
if(MINGW)
  # The GUI must also start from Explorer without the UCRT64 directory on PATH.
  get_filename_component(_compiler_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
  foreach(_runtime libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll)
    find_file(_runtime_path_${_runtime} NAMES "${_runtime}" PATHS "${_compiler_bin}" NO_DEFAULT_PATH REQUIRED)
    add_custom_command(TARGET psmodern POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${_runtime_path_${_runtime}}" $<TARGET_FILE_DIR:psmodern>)
  endforeach()
endif()

include(CTest)
if(BUILD_TESTING)
  # Every test executable may verify against the oracle.
  link_libraries(psmodern_oracle)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_executable(psmodern_fm_tests tests/fm_tests.cpp)
  target_link_libraries(psmodern_fm_tests PRIVATE psmodern_hw)
  add_test(NAME fm_unit COMMAND psmodern_fm_tests)
  add_executable(psmodern_sound_storage_tests tests/sound_storage_tests.cpp)
  target_link_libraries(psmodern_sound_storage_tests PRIVATE psmodern_app)
  add_test(NAME sound_storage_unit COMMAND psmodern_sound_storage_tests)
  add_executable(psmodern_crt_tests tests/crt_tests.cpp)
  target_link_libraries(psmodern_crt_tests PRIVATE psmodern_app)
  add_test(NAME crt_display_unit COMMAND psmodern_crt_tests)
  set_tests_properties(fm_unit sound_storage_unit crt_display_unit PROPERTIES LABELS fast)
  if(PSMODERN_ROM_TESTS)
    add_executable(psmodern_fm_session_tests tests/fm_session_tests.cpp)
    target_link_libraries(psmodern_fm_session_tests PRIVATE psmodern_app)
    add_executable(psmodern_japanese_sound_tests tests/japanese_sound_tests.cpp)
    target_link_libraries(psmodern_japanese_sound_tests PRIVATE psmodern_game psmodern_rom psmodern_oracle)
    add_test(NAME rom_japanese_sound COMMAND psmodern_japanese_sound_tests "${PSMODERN_ROM_JP}")
    set_tests_properties(rom_japanese_sound PROPERTIES SKIP_RETURN_CODE 77 LABELS rom)
    add_executable(psmodern_fm_timing_tests tests/fm_timing_tests.cpp)
    target_link_libraries(psmodern_fm_timing_tests PRIVATE psmodern_app psmodern_oracle)
    add_test(NAME rom_fm_timing COMMAND psmodern_fm_timing_tests "${PSMODERN_ROM_JP}")
    set_tests_properties(rom_fm_timing PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
    foreach(region us br)
      string(TOUPPER "${region}" region_upper)
      set(game_path "${PSMODERN_ROM_${region_upper}}")
      file(GLOB sound_recordings CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${region}/*.psrec")
      foreach(rec IN LISTS sound_recordings)
        get_filename_component(stem "${rec}" NAME_WE)
        set(test_name "rom_${region}_fm_${stem}")
        add_test(NAME "${test_name}" COMMAND psmodern_fm_session_tests "${game_path}" "${PSMODERN_ROM_JP}" "${rec}" "${PSMODERN_REFERENCE_DIR}")
        set_tests_properties("${test_name}" PROPERTIES SKIP_RETURN_CODE 77 LABELS "rom;fm_replay" PROCESSORS 2)
        # These long replays otherwise move to the end after isolated profiling.
        if(stem MATCHES "^(boss|ending|dungeon-walk-[12])$")
          set_property(TEST "${test_name}" PROPERTY COST 30)
        endif()
      endforeach()
      add_test(NAME rom_${region}_fm_speed COMMAND psmodern_fm_session_tests "${game_path}" "${PSMODERN_ROM_JP}"
        "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${region}/first-battle.psrec" "${PSMODERN_REFERENCE_DIR}" speed)
      set_tests_properties(rom_${region}_fm_speed PROPERTIES SKIP_RETURN_CODE 77 LABELS "rom;fast" PROCESSORS 2)
    endforeach()
    add_test(NAME rom_sound_storage COMMAND psmodern_sound_storage_tests "${PSMODERN_ROM_US}" "${PSMODERN_ROM_BR}" "${PSMODERN_ROM_JP}")
    set_tests_properties(rom_sound_storage PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
  endif()
  add_executable(psmodern_touch_tests tests/touch_controls_tests.cpp)
  target_link_libraries(psmodern_touch_tests PRIVATE psmodern_app)
  add_test(NAME touch_controls_unit COMMAND psmodern_touch_tests)
  set_tests_properties(touch_controls_unit PROPERTIES LABELS fast)
  add_executable(psmodern_shared_save_tests tests/shared_save_tests.cpp)
  target_link_libraries(psmodern_shared_save_tests PRIVATE psmodern_app)
  add_test(NAME shared_save_unit COMMAND psmodern_shared_save_tests)
  add_test(NAME shared_save_process COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/shared_save_process_tests.py $<TARGET_FILE:psmodern_shared_save_tests>)
  set_tests_properties(shared_save_unit shared_save_process PROPERTIES LABELS fast)
  set_tests_properties(shared_save_process PROPERTIES PROCESSORS 2)
  # Exercises a real Windows handle released after 80 ms during cleanup.
  set_tests_properties(shared_save_unit PROPERTIES RUN_SERIAL TRUE)
  add_executable(psmodern_language_core_tests tests/language_core_tests.cpp)
  target_link_libraries(psmodern_language_core_tests PRIVATE psmodern_app)
  add_test(NAME language_core COMMAND psmodern_language_core_tests)
  set_tests_properties(language_core PROPERTIES LABELS fast)
  set(PSMODERN_TRANSLATION_ZIP "" CACHE FILEPATH "Player-supplied SMS Power! v2.6.1 source ZIP for local verification")
  add_executable(psmodern_translation_tests tests/translation_tests.cpp)
  target_link_libraries(psmodern_translation_tests PRIVATE psmodern_app)
  add_test(NAME translation_grammar COMMAND psmodern_translation_tests)
  set_tests_properties(translation_grammar PROPERTIES LABELS fast)
  # The session tests' region/script/argument matrix (milestone 23): written
  # with placeholders in every configuration, checked in CI without assets,
  # and the only source of the local registrations below.
  set(PSMODERN_TRANSLATION_SESSIONS "")
  foreach(region US BR)
    string(TOLOWER "${region}" region_dir)
    foreach(variant en literal fr fr-extended pt-br es ca de)
      list(APPEND PSMODERN_TRANSLATION_SESSIONS
        "translation_session_${region}_${variant}|@ZIP@|@ROM_${region}@|@REFERENCE@/${region_dir}/playthrough/link-25/cart-ram.bin|${variant}")
    endforeach()
  endforeach()
  string(REPLACE ";" "\n" _translation_session_lines "${PSMODERN_TRANSLATION_SESSIONS}")
  file(WRITE "${CMAKE_BINARY_DIR}/translation_session_matrix.txt" "${_translation_session_lines}\n")
  add_test(NAME translation_session_matrix COMMAND psmodern_translation_tests --session-matrix
    "${CMAKE_BINARY_DIR}/translation_session_matrix.txt")
  set_tests_properties(translation_session_matrix PROPERTIES LABELS fast)
  if(PSMODERN_TRANSLATION_ZIP)
    add_test(NAME translation_official_archive COMMAND psmodern_translation_tests "${PSMODERN_TRANSLATION_ZIP}")
    set_tests_properties(translation_official_archive PROPERTIES SKIP_RETURN_CODE 77)
    # A present file that is not a ROM must be refused as a ROM: that alone
    # passes. A missing input skips; a damaged archive, an accepted or
    # unreadable "ROM" fails.
    add_test(NAME translation_invalid_rom COMMAND psmodern_translation_tests --invalid-rom
      "${PSMODERN_TRANSLATION_ZIP}" "${PSMODERN_TRANSLATION_ZIP}")
    set_tests_properties(translation_invalid_rom PROPERTIES SKIP_RETURN_CODE 77)
    if(PSMODERN_ROM_TESTS AND PSMODERN_ROM_US AND PSMODERN_ROM_BR)
      add_executable(psmodern_translation_session tests/translation_session.cpp)
      target_link_libraries(psmodern_translation_session PRIVATE psmodern_app)
      foreach(region US BR)
        add_test(NAME translation_bindings_${region} COMMAND psmodern_translation_tests
          "${PSMODERN_TRANSLATION_ZIP}" "${PSMODERN_ROM_${region}}")
        set_tests_properties(translation_bindings_${region} PROPERTIES LABELS rom SKIP_RETURN_CODE 77)
      endforeach()
      if(PSMODERN_REFERENCE_DIR)
        # Every imported script (milestone 23) on both cartridges, from the matrix.
        foreach(entry IN LISTS PSMODERN_TRANSLATION_SESSIONS)
          string(REPLACE "@ZIP@" "${PSMODERN_TRANSLATION_ZIP}" entry "${entry}")
          string(REPLACE "@ROM_US@" "${PSMODERN_ROM_US}" entry "${entry}")
          string(REPLACE "@ROM_BR@" "${PSMODERN_ROM_BR}" entry "${entry}")
          string(REPLACE "@REFERENCE@" "${PSMODERN_REFERENCE_DIR}" entry "${entry}")
          string(REPLACE "|" ";" fields "${entry}")
          list(GET fields 0 name)
          list(SUBLIST fields 1 4 arguments)
          add_test(NAME ${name} COMMAND psmodern_translation_session ${arguments})
          set_tests_properties(${name} PROPERTIES LABELS rom SKIP_RETURN_CODE 77)
        endforeach()
      endif()
      if(PSMODERN_REFERENCE_DIR)
        # The session program refuses a script it does not know.
        add_test(NAME translation_session_unknown_script COMMAND psmodern_translation_session
          "${PSMODERN_TRANSLATION_ZIP}" "${PSMODERN_ROM_US}"
          "${PSMODERN_REFERENCE_DIR}/us/playthrough/link-25/cart-ram.bin" la)
        set_tests_properties(translation_session_unknown_script PROPERTIES LABELS rom
          PASS_REGULAR_EXPRESSION "Unknown script name: la")
        # All eight scripts are registered for both cartridges: sixteen names.
        add_test(NAME translation_session_registered COMMAND ${CMAKE_CTEST_COMMAND} --test-dir "${CMAKE_BINARY_DIR}" -N
          -R "^translation_session_(US|BR)_(en|literal|fr|fr-extended|pt-br|es|ca|de)$")
        set_tests_properties(translation_session_registered PROPERTIES LABELS rom
          PASS_REGULAR_EXPRESSION "Total Tests: 16\n")
      endif()
    endif()
  endif()
  # Milestone 23 fit sweep: the checker and PSModern's own text on a fixture
  # in CI; every imported script with the real ZIP and each ROM locally.
  add_executable(psmodern_fit_sweep_tests tests/fit_sweep_tests.cpp)
  target_link_libraries(psmodern_fit_sweep_tests PRIVATE psmodern_app)
  add_test(NAME translation_fit_fixture COMMAND psmodern_fit_sweep_tests)
  set_tests_properties(translation_fit_fixture PROPERTIES LABELS fast)
  if(PSMODERN_TRANSLATION_ZIP AND PSMODERN_ROM_TESTS AND PSMODERN_ROM_US AND PSMODERN_ROM_BR)
    foreach(region US BR)
      add_test(NAME translation_fit_${region} COMMAND psmodern_fit_sweep_tests
        "${PSMODERN_TRANSLATION_ZIP}" "${PSMODERN_ROM_${region}}")
      set_tests_properties(translation_fit_${region} PROPERTIES LABELS rom SKIP_RETURN_CODE 77)
    endforeach()
  endif()
  add_executable(psmodern_retro_font_tests tests/retro_font_tests.cpp)
  target_link_libraries(psmodern_retro_font_tests PRIVATE psmodern_app)
  add_test(NAME retro_font_unit COMMAND psmodern_retro_font_tests)
  set_tests_properties(retro_font_unit PROPERTIES LABELS fast)
  # PSModern's own in-play text and the translation credits: every string
  # present, drawable and within its limit. Japanese uses its ROM font.
  add_executable(psmodern_host_text_tests tests/host_text_tests.cpp)
  target_link_libraries(psmodern_host_text_tests PRIVATE psmodern_app)
  add_test(NAME retro_host_text COMMAND psmodern_host_text_tests)
  set_tests_properties(retro_host_text PROPERTIES LABELS fast)
  add_executable(psmodern_language_tests tests/language_tests.cpp)
  target_link_libraries(psmodern_language_tests PRIVATE psmodern_app)
  add_test(NAME language_storage_screen COMMAND psmodern_language_tests)
  set_tests_properties(language_storage_screen PROPERTIES LABELS fast)
  add_executable(psmodern_session_roms_tests tests/session_roms_tests.cpp)
  target_link_libraries(psmodern_session_roms_tests PRIVATE psmodern_app)
  add_executable(psmodern_language_session_tests tests/language_session_tests.cpp)
  target_link_libraries(psmodern_language_session_tests PRIVATE psmodern_app)
  add_executable(psmodern_language_ui_session tests/language_ui_session.cpp)
  target_link_libraries(psmodern_language_ui_session PRIVATE psmodern_platform)
  # Milestone 17: the actual main.cpp flow of the Options Sound row.
  add_executable(psmodern_sound_ui_session tests/sound_ui_session.cpp)
  target_link_libraries(psmodern_sound_ui_session PRIVATE psmodern_platform)
  if(PSMODERN_ROM_TESTS)
    add_executable(psmodern_japanese_text_tests tests/japanese_text_tests.cpp)
    target_link_libraries(psmodern_japanese_text_tests PRIVATE psmodern_app)
    add_test(NAME rom_japanese_text COMMAND psmodern_japanese_text_tests "${PSMODERN_ROM_JP}")
    set_tests_properties(rom_japanese_text PROPERTIES LABELS "rom;language" SKIP_RETURN_CODE 77)
    add_test(NAME rom_japanese_host_text COMMAND psmodern_host_text_tests "${PSMODERN_ROM_JP}")
    set_tests_properties(rom_japanese_host_text PROPERTIES LABELS "rom;language" SKIP_RETURN_CODE 77)
    add_test(NAME rom_japanese_fit COMMAND psmodern_fit_sweep_tests --japanese "${PSMODERN_ROM_US}" "${PSMODERN_ROM_JP}")
    set_tests_properties(rom_japanese_fit PROPERTIES LABELS "rom;language" SKIP_RETURN_CODE 77)
    add_executable(psmodern_japanese_session_tests tests/japanese_session_tests.cpp)
    target_link_libraries(psmodern_japanese_session_tests PRIVATE psmodern_app)
    add_test(NAME rom_japanese_session COMMAND psmodern_japanese_session_tests
      "${PSMODERN_ROM_US}" "${PSMODERN_ROM_BR}" "${PSMODERN_ROM_JP}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings")
    set_tests_properties(rom_japanese_session PROPERTIES LABELS "rom;language" SKIP_RETURN_CODE 77)
    add_test(NAME rom_japanese_ending COMMAND psmodern_japanese_session_tests
      "${PSMODERN_ROM_US}" "${PSMODERN_ROM_BR}" "${PSMODERN_ROM_JP}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings"
      --ending "${PSMODERN_REFERENCE_DIR}")
    set_tests_properties(rom_japanese_ending PROPERTIES LABELS "rom;language" SKIP_RETURN_CODE 77)
    add_test(NAME rom_us_sound_ui_flow
      COMMAND psmodern_sound_ui_session "${PSMODERN_ROM_US}" "${PSMODERN_ROM_BR}" "${PSMODERN_ROM_JP}"
      "${CMAKE_CURRENT_SOURCE_DIR}/recordings")
    set_tests_properties(rom_us_sound_ui_flow PROPERTIES LABELS "rom;language;fm" SKIP_RETURN_CODE 77)
    add_test(NAME rom_language_inventory COMMAND psmodern_session_roms_tests "${PSMODERN_ROM_US}" "${PSMODERN_ROM_BR}")
    set_tests_properties(rom_language_inventory PROPERTIES LABELS "rom;language" SKIP_RETURN_CODE 77)
    foreach(_language_profile us br)
      add_test(NAME rom_${_language_profile}_language_ui_flow
        COMMAND psmodern_language_ui_session "${PSMODERN_ROM_US}" "${PSMODERN_ROM_BR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/recordings" ${_language_profile})
      set_tests_properties(rom_${_language_profile}_language_ui_flow PROPERTIES LABELS "rom;language" SKIP_RETURN_CODE 77)
      foreach(_language_scene town world dungeon)
        add_test(NAME rom_${_language_profile}_language_${_language_scene}
          COMMAND psmodern_language_session_tests "${PSMODERN_ROM_US}" "${PSMODERN_ROM_BR}"
          "${CMAKE_CURRENT_SOURCE_DIR}/recordings" ${_language_profile} ${_language_scene})
        set_tests_properties(rom_${_language_profile}_language_${_language_scene} PROPERTIES LABELS "rom;language" SKIP_RETURN_CODE 77)
      endforeach()
      add_test(NAME rom_${_language_profile}_fm_language_town
        COMMAND psmodern_language_session_tests "${PSMODERN_ROM_US}" "${PSMODERN_ROM_BR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/recordings" ${_language_profile} town "${PSMODERN_ROM_JP}")
      set_tests_properties(rom_${_language_profile}_fm_language_town PROPERTIES LABELS "rom;language" SKIP_RETURN_CODE 77)
    endforeach()
  endif()
  add_executable(psmodern_options_tests tests/options_tests.cpp)
  target_link_libraries(psmodern_options_tests PRIVATE psmodern_app)
  add_test(NAME options_storage_runtime_menu COMMAND psmodern_options_tests)
  add_test(NAME options_process_crashes COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/options_crash_tests.py $<TARGET_FILE:psmodern_options_tests>)
  set_tests_properties(options_process_crashes PROPERTIES LABELS fast)
  add_executable(psmodern_sdl_audio_pause_tests tests/sdl_audio_pause_tests.cpp)
  target_link_libraries(psmodern_sdl_audio_pause_tests PRIVATE psmodern_app SDL2::SDL2)
  add_test(NAME sdl_audio_modal_pause COMMAND psmodern_sdl_audio_pause_tests)
  set_tests_properties(sdl_audio_modal_pause PROPERTIES LABELS fast)
  add_executable(psmodern_fast_forward_session tests/fast_forward_session.cpp)
  target_link_libraries(psmodern_fast_forward_session PRIVATE psmodern_platform)
  add_executable(psmodern_tempo_audio_tests tests/tempo_audio_tests.cpp)
  target_link_libraries(psmodern_tempo_audio_tests PRIVATE psmodern_app)
  add_executable(psmodern_options_session tests/options_session.cpp)
  target_link_libraries(psmodern_options_session PRIVATE psmodern_platform)
  add_executable(psmodern_options_battle_tests tests/options_battle_tests.cpp)
  target_link_libraries(psmodern_options_battle_tests PRIVATE psmodern_app)
  add_executable(psmodern_options_native_tests tests/options_native_tests.cpp)
  target_link_libraries(psmodern_options_native_tests PRIVATE psmodern_app)
  add_executable(psmodern_options_stale_reward_tests tests/options_stale_reward_tests.cpp)
  target_link_libraries(psmodern_options_stale_reward_tests PRIVATE psmodern_app)
  set_tests_properties(options_storage_runtime_menu PROPERTIES LABELS fast)
  # Milestone 8: the controls model and the Controls screen, ROM- and SDL-free.
  add_executable(psmodern_bindings_tests tests/bindings_tests.cpp)
  target_link_libraries(psmodern_bindings_tests PRIVATE psmodern_app)
  add_test(NAME bindings_unit COMMAND psmodern_bindings_tests)
  add_executable(psmodern_controls_tests tests/controls_screen_tests.cpp)
  target_link_libraries(psmodern_controls_tests PRIVATE psmodern_app)
  add_test(NAME controls_unit COMMAND psmodern_controls_tests)
  set_tests_properties(bindings_unit controls_unit PROPERTIES LABELS fast)
  foreach(_region us br)
    if(_region STREQUAL us)
      set(_options_rom "${PSMODERN_ROM_US}")
    else()
      set(_options_rom "${PSMODERN_ROM_BR}")
    endif()
    if(PSMODERN_ROM_TESTS)
      add_test(NAME rom_${_region}_language_screen COMMAND psmodern_language_tests "${_options_rom}" "${CMAKE_CURRENT_BINARY_DIR}/language-${_region}")
      set_tests_properties(rom_${_region}_language_screen PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      add_test(NAME rom_${_region}_retro_gameplay COMMAND psmodern_retro_gameplay_tests "${_options_rom}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${_region}/first-battle.psrec")
      set_tests_properties(rom_${_region}_retro_gameplay PROPERTIES SKIP_RETURN_CODE 77 LABELS rom)
      add_test(NAME rom_${_region}_options_ui COMMAND psmodern_options_tests "${_options_rom}")
      set_tests_properties(rom_${_region}_options_ui PROPERTIES SKIP_RETURN_CODE 77 LABELS rom)
      add_test(NAME rom_${_region}_controls_screen COMMAND psmodern_controls_tests "${_options_rom}" "${CMAKE_CURRENT_BINARY_DIR}/controls-${_region}")
      set_tests_properties(rom_${_region}_controls_screen PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      add_test(NAME rom_${_region}_fast_forward_session COMMAND psmodern_fast_forward_session "${_options_rom}" "${CMAKE_CURRENT_BINARY_DIR}/fast-forward-${_region}")
      set_tests_properties(rom_${_region}_fast_forward_session PROPERTIES RUN_SERIAL TRUE SKIP_RETURN_CODE 77 LABELS "fast;rom")
      add_test(NAME rom_${_region}_tempo_audio COMMAND psmodern_tempo_audio_tests "${_options_rom}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${_region}/first-battle.psrec")
      set_tests_properties(rom_${_region}_tempo_audio PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      add_test(NAME rom_${_region}_options_session COMMAND psmodern_options_session "${_options_rom}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${_region}/first-battle.psrec")
      set_tests_properties(rom_${_region}_options_session PROPERTIES SKIP_RETURN_CODE 77 LABELS rom)
      add_test(NAME rom_${_region}_options_pending_battle COMMAND psmodern_options_battle_tests "${_options_rom}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${_region}/first-battle.psrec")
      set_tests_properties(rom_${_region}_options_pending_battle PROPERTIES SKIP_RETURN_CODE 77 LABELS rom)
      add_test(NAME rom_${_region}_options_native COMMAND psmodern_options_native_tests "${_options_rom}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${_region}/first-battle.psrec" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${_region}/first-dungeon.psrec" "${_region}")
      set_tests_properties(rom_${_region}_options_native PROPERTIES SKIP_RETURN_CODE 77 LABELS rom)
      add_test(NAME rom_${_region}_options_stale_reward COMMAND psmodern_options_stale_reward_tests "${_options_rom}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${_region}/first-battle.psrec")
      set_tests_properties(rom_${_region}_options_stale_reward PROPERTIES SKIP_RETURN_CODE 77 LABELS rom)
    endif()
  endforeach()
  # Python tests run with -B: they import from tools/ and must not leave
  # __pycache__ in the source tree.
  add_executable(psmodern_interaction_messages_tests tests/interaction_messages_tests.cpp)
  add_executable(psmodern_battle_sprites_tests tests/battle_sprites_tests.cpp)
  target_link_libraries(psmodern_interaction_messages_tests PRIVATE psmodern_replay)
  target_link_libraries(psmodern_battle_sprites_tests PRIVATE psmodern_replay)
  add_executable(psmodern_common_tests tests/common_tests.cpp)
  target_link_libraries(psmodern_common_tests PRIVATE psmodern_replay)
  add_executable(psmodern_sound_tests tests/sound_tests.cpp)
  add_executable(psmodern_recovery_tests tests/recovery_tests.cpp)
  add_executable(psmodern_battle_commands_tests tests/battle_commands_tests.cpp)
  add_executable(psmodern_battle_turn_tests tests/battle_turn_tests.cpp)
  add_executable(psmodern_battle_magic_tests tests/battle_magic_tests.cpp)
  add_executable(psmodern_battle_damage_tests tests/battle_damage_tests.cpp)
  add_executable(psmodern_battle_status_tests tests/battle_status_tests.cpp)
  add_executable(psmodern_field_magic_tests tests/field_magic_tests.cpp)
  add_executable(psmodern_battle_actor_tests tests/battle_actor_tests.cpp)
  add_executable(psmodern_battle_enemy_tests tests/battle_enemy_tests.cpp)
  add_executable(psmodern_menu_remainder_tests tests/menu_remainder_tests.cpp)
  target_link_libraries(psmodern_menu_remainder_tests PRIVATE psmodern_replay)
  add_executable(psmodern_battle_outcomes_tests tests/battle_outcomes_tests.cpp)
  add_executable(psmodern_battle_option_victory_tests tests/battle_option_victory_tests.cpp)
  add_executable(psmodern_items_field_tests tests/items_field_tests.cpp)
  add_executable(psmodern_items_story_tests tests/items_story_tests.cpp)
  add_executable(psmodern_party_helpers_tests tests/party_helpers_tests.cpp)
  add_executable(psmodern_battle_enemy_magic_tests tests/battle_enemy_magic_tests.cpp)
  target_link_libraries(psmodern_battle_turn_tests PRIVATE psmodern_app)
  target_link_libraries(psmodern_battle_magic_tests PRIVATE psmodern_app)
  target_link_libraries(psmodern_battle_damage_tests PRIVATE psmodern_app)
  target_link_libraries(psmodern_battle_status_tests PRIVATE psmodern_app)
  target_link_libraries(psmodern_field_magic_tests PRIVATE psmodern_app)
  target_link_libraries(psmodern_battle_actor_tests PRIVATE psmodern_app)
  target_link_libraries(psmodern_battle_enemy_tests PRIVATE psmodern_app)
  target_link_libraries(psmodern_battle_outcomes_tests PRIVATE psmodern_app)
  target_link_libraries(psmodern_battle_option_victory_tests PRIVATE psmodern_app)
  target_link_libraries(psmodern_items_field_tests PRIVATE psmodern_app)
  target_link_libraries(psmodern_items_story_tests PRIVATE psmodern_app)
  target_link_libraries(psmodern_party_helpers_tests PRIVATE psmodern_app)
  target_link_libraries(psmodern_battle_enemy_magic_tests PRIVATE psmodern_app)
  add_test(NAME battle_turn_unit COMMAND psmodern_battle_turn_tests)
  add_test(NAME battle_magic_unit COMMAND psmodern_battle_magic_tests)
  add_test(NAME battle_damage_unit COMMAND psmodern_battle_damage_tests)
  add_test(NAME battle_status_unit COMMAND psmodern_battle_status_tests)
  add_test(NAME field_magic_unit COMMAND psmodern_field_magic_tests)
  add_test(NAME battle_actor_unit COMMAND psmodern_battle_actor_tests)
  add_test(NAME battle_enemy_unit COMMAND psmodern_battle_enemy_tests)
  add_test(NAME battle_outcomes_unit COMMAND psmodern_battle_outcomes_tests)
  add_test(NAME items_field_unit COMMAND psmodern_items_field_tests)
  add_test(NAME items_story_unit COMMAND psmodern_items_story_tests)
  add_test(NAME party_helpers_unit COMMAND psmodern_party_helpers_tests)
  add_test(NAME battle_enemy_magic_unit COMMAND psmodern_battle_enemy_magic_tests)
  set_tests_properties(battle_turn_unit PROPERTIES LABELS fast)
  set_tests_properties(battle_magic_unit PROPERTIES LABELS fast)
  set_tests_properties(battle_damage_unit PROPERTIES LABELS fast)
  set_tests_properties(battle_status_unit PROPERTIES LABELS fast)
  set_tests_properties(field_magic_unit PROPERTIES LABELS fast)
  set_tests_properties(battle_actor_unit PROPERTIES LABELS fast)
  set_tests_properties(battle_enemy_unit PROPERTIES LABELS fast)
  set_tests_properties(battle_outcomes_unit PROPERTIES LABELS fast)
  set_tests_properties(items_field_unit PROPERTIES LABELS fast)
  set_tests_properties(items_story_unit PROPERTIES LABELS fast)
  set_tests_properties(party_helpers_unit PROPERTIES LABELS fast)
  set_tests_properties(battle_enemy_magic_unit PROPERTIES LABELS fast)
  target_link_libraries(psmodern_battle_commands_tests PRIVATE psmodern_app)
  add_test(NAME battle_commands_unit COMMAND psmodern_battle_commands_tests)
  set_tests_properties(battle_commands_unit PROPERTIES LABELS fast)
  target_link_libraries(psmodern_recovery_tests PRIVATE psmodern_app)
  add_test(NAME recovery_unit COMMAND psmodern_recovery_tests)
  set_tests_properties(recovery_unit PROPERTIES LABELS fast)
  add_executable(psmodern_dispatch_tests tests/dispatch_tests.cpp)
  add_executable(psmodern_arithmetic_tests tests/arithmetic_tests.cpp)
  add_executable(psmodern_block_transfer_tests tests/block_transfer_tests.cpp)
  target_link_libraries(psmodern_block_transfer_tests PRIVATE psmodern_replay)
  add_executable(psmodern_dungeon_layout_tests tests/dungeon_layout_tests.cpp)
  add_executable(psmodern_video_transfer_tests tests/video_transfer_tests.cpp)
  add_executable(psmodern_scenes_tests tests/scenes_tests.cpp)
  target_link_libraries(psmodern_scenes_tests PRIVATE psmodern_replay)
  target_link_libraries(psmodern_dungeon_layout_tests PRIVATE psmodern_replay)
  target_link_libraries(psmodern_video_transfer_tests PRIVATE psmodern_replay)
  add_test(NAME block_transfer_observer COMMAND psmodern_block_transfer_tests)
  set_tests_properties(block_transfer_observer PROPERTIES LABELS fast)
  target_link_libraries(psmodern_dispatch_tests PRIVATE psmodern_replay)
  target_link_libraries(psmodern_arithmetic_tests PRIVATE psmodern_replay)
  target_link_libraries(psmodern_sound_tests PRIVATE psmodern_replay)
  add_executable(psmodern_game_routine_tests tests/game_routine_tests.cpp)
  add_executable(psmodern_text_tests tests/text_tests.cpp)
  add_executable(psmodern_text_recording_tests tests/text_recording_tests.cpp)
  target_link_libraries(psmodern_text_recording_tests PRIVATE psmodern_replay)
  target_link_libraries(psmodern_text_tests PRIVATE psmodern_replay)
  add_test(NAME text_catalog COMMAND psmodern_text_tests)
  set_tests_properties(text_catalog PROPERTIES LABELS fast)
  target_link_libraries(psmodern_game_routine_tests PRIVATE psmodern_game)
  add_test(NAME game_routine_catalog COMMAND psmodern_game_routine_tests)
  set_tests_properties(game_routine_catalog PROPERTIES LABELS fast)
  # State probes of the milestone 4 routines (tests/probe.h). Without arguments
  # each runs its ROM-free checks; the ROM runs are declared below.
  foreach(system random encounter experience)
    add_executable(psmodern_${system}_tests tests/${system}_tests.cpp)
    target_link_libraries(psmodern_${system}_tests PRIVATE psmodern_replay)
  endforeach()
  add_executable(psmodern_interrupt_sweep_tests tests/interrupt_sweep_tests.cpp)
  target_link_libraries(psmodern_interrupt_sweep_tests PRIVATE psmodern_replay)
  add_executable(psmodern_money_tests tests/money_tests.cpp)
  add_executable(psmodern_joins_tests tests/joins_tests.cpp)
  target_link_libraries(psmodern_joins_tests PRIVATE psmodern_replay)
  add_executable(psmodern_static_walk_tests tests/static_walk_tests.cpp)
  target_link_libraries(psmodern_static_walk_tests PRIVATE psmodern_replay)
  # Milestone 19: the re-verified stop sweep (guards, positive control) and the prepared-state routes.
  add_executable(psmodern_stop_sweep_tests tests/stop_sweep_tests.cpp)
  target_link_libraries(psmodern_stop_sweep_tests PRIVATE psmodern_replay)
  target_link_libraries(psmodern_money_tests PRIVATE psmodern_replay)
  add_executable(psmodern_money_display tests/money_display_tests.cpp)
  target_link_libraries(psmodern_money_display PRIVATE psmodern_replay)
  # Five-digit rewards through the original text code, per version (needs the
  # deep-dungeon recording and its initial cartridge RAM image).
  add_executable(psmodern_experience_display tests/experience_display_tests.cpp)
  target_link_libraries(psmodern_experience_display PRIVATE psmodern_replay)
  foreach(system encounter experience)
    add_test(NAME ${system}_catalog COMMAND psmodern_${system}_tests)
    set_tests_properties(${system}_catalog PROPERTIES LABELS fast)
  endforeach()
  # Milestone 7 (dungeon routines and automap). Without arguments each runs its
  # ROM-free checks; the ROM runs are declared in psmodern_rom_test below.
  foreach(system dungeon_cells dungeon_movement dungeon_objects)
    add_executable(psmodern_${system}_tests tests/${system}_tests.cpp)
    target_link_libraries(psmodern_${system}_tests PRIVATE psmodern_replay)
    add_test(NAME ${system}_catalog COMMAND psmodern_${system}_tests)
    set_tests_properties(${system}_catalog PROPERTIES LABELS fast)
  endforeach()
  # Milestone 24: the object probes also run on randomizer seeds' images.
  target_link_libraries(psmodern_dungeon_objects_tests PRIVATE psmodern_rando)
  # Milestone 11 (world map and towns). The map kit against the core (no ROM);
  # the base checks of every part's registration (no arguments) and the
  # host-observed events with routines on and off (ROM runs, declared in
  # psmodern_rom_test); one executable per part, each with its ROM-free
  # registration catalog (no arguments) and its probes on a ROM.
  add_executable(psmodern_map_kit_tests tests/map_kit_tests.cpp)
  target_link_libraries(psmodern_map_kit_tests PRIVATE psmodern_replay)
  add_test(NAME map_kit_unit COMMAND psmodern_map_kit_tests)
  add_executable(psmodern_map_base_tests tests/map_base_tests.cpp)
  target_link_libraries(psmodern_map_base_tests PRIVATE psmodern_app)
  add_test(NAME map_base_unit COMMAND psmodern_map_base_tests)
  set_tests_properties(map_kit_unit map_base_unit PROPERTIES LABELS fast)
  foreach(part video scroll objects terrain entrances modes)
    add_executable(psmodern_map_${part}_tests tests/map_${part}_tests.cpp)
    target_link_libraries(psmodern_map_${part}_tests PRIVATE psmodern_replay)
    add_test(NAME map_${part}_unit COMMAND psmodern_map_${part}_tests)
    set_tests_properties(map_${part}_unit PROPERTIES LABELS fast)
  endforeach()
  add_executable(psmodern_automap_tests tests/automap_tests.cpp)
  target_link_libraries(psmodern_automap_tests PRIVATE psmodern_game)
  add_test(NAME automap_unit COMMAND psmodern_automap_tests)
  # Milestone 24: the randomizer. The unit part needs no ROM; with a cartridge
  # it checks the catalog, the logic on the original placement and many seeds.
  add_executable(psmodern_rando_tests tests/rando_tests.cpp)
  target_link_libraries(psmodern_rando_tests PRIVATE psmodern_rando)
  add_test(NAME rando_unit COMMAND psmodern_rando_tests)
  set_tests_properties(rando_unit PROPERTIES LABELS fast)
  if(PSMODERN_ROM_TESTS)
    foreach(region US BR)
      if(PSMODERN_ROM_${region})
        add_test(NAME rom_${region}_rando COMMAND psmodern_rando_tests "${PSMODERN_ROM_${region}}")
        set_tests_properties(rom_${region}_rando PROPERTIES SKIP_RETURN_CODE 77 LABELS "rom;fast")
      endif()
    endforeach()
    if(PSMODERN_ROM_US AND PSMODERN_ROM_BR)
      add_test(NAME rom_rando_both COMMAND psmodern_rando_tests "${PSMODERN_ROM_US}" "${PSMODERN_ROM_BR}")
      set_tests_properties(rom_rando_both PROPERTIES LABELS "rom;fast")
    endif()
  endif()
  # Menu cursor (an Options switch) in the real frame driver (each cartridge's first-dungeon recording).
  add_executable(psmodern_menu_cursor_session tests/menu_cursor_session.cpp)
  target_link_libraries(psmodern_menu_cursor_session PRIVATE psmodern_app psmodern_replay)
  if(PSMODERN_ROM_TESTS)
    foreach(region US BR)
      if(PSMODERN_ROM_${region})
        string(TOLOWER "${region}" _cursor_dir)
        add_test(NAME rom_${region}_menu_cursor_session COMMAND psmodern_menu_cursor_session "${PSMODERN_ROM_${region}}"
                 "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${_cursor_dir}" "${CMAKE_CURRENT_BINARY_DIR}/menu-cursor-${_cursor_dir}")
        set_tests_properties(rom_${region}_menu_cursor_session PROPERTIES SKIP_RETURN_CODE 77 LABELS "rom;fast")
      endif()
    endforeach()
  endif()
  # Door keys (an Options switch) in the real frame driver (each cartridge's first-dungeon recording).
  add_executable(psmodern_door_keys_session tests/door_keys_session.cpp)
  target_link_libraries(psmodern_door_keys_session PRIVATE psmodern_app psmodern_replay)
  if(PSMODERN_ROM_TESTS)
    foreach(region US BR)
      if(PSMODERN_ROM_${region})
        string(TOLOWER "${region}" _door_dir)
        add_test(NAME rom_${region}_door_keys_session COMMAND psmodern_door_keys_session "${PSMODERN_ROM_${region}}"
                 "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${_door_dir}" "${CMAKE_CURRENT_BINARY_DIR}/door-keys-${_door_dir}")
        set_tests_properties(rom_${region}_door_keys_session PROPERTIES SKIP_RETURN_CODE 77 LABELS "rom;fast")
      endif()
    endforeach()
  endif()
  # Hover button (an Options switch) in the real frame driver (each cartridge's first-dungeon recording).
  add_executable(psmodern_hover_button_session tests/hover_button_session.cpp)
  target_link_libraries(psmodern_hover_button_session PRIVATE psmodern_app psmodern_replay)
  if(PSMODERN_ROM_TESTS)
    foreach(region US BR)
      if(PSMODERN_ROM_${region})
        string(TOLOWER "${region}" _hover_dir)
        add_test(NAME rom_${region}_hover_button_session COMMAND psmodern_hover_button_session "${PSMODERN_ROM_${region}}"
                 "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${_hover_dir}" "${CMAKE_CURRENT_BINARY_DIR}/hover-button-${_hover_dir}")
        set_tests_properties(rom_${region}_hover_button_session PROPERTIES SKIP_RETURN_CODE 77 LABELS "rom;fast")
      endif()
    endforeach()
  endif()
  # The session's deliveries in the real frame driver (each cartridge's first-dungeon recording).
  add_executable(psmodern_rando_session_tests tests/rando_session_tests.cpp)
  target_link_libraries(psmodern_rando_session_tests PRIVATE psmodern_app psmodern_replay psmodern_rando)
  if(PSMODERN_ROM_TESTS)
    foreach(region US BR)
      if(PSMODERN_ROM_${region})
        string(TOLOWER "${region}" _rando_dir)
        add_test(NAME rom_${region}_rando_session COMMAND psmodern_rando_session_tests "${PSMODERN_ROM_${region}}"
                 "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${_rando_dir}" "${CMAKE_CURRENT_BINARY_DIR}/rando-${_rando_dir}")
        set_tests_properties(rom_${region}_rando_session PROPERTIES SKIP_RETURN_CODE 77 LABELS "rom;fast")
      endif()
    endforeach()
  endif()
  add_executable(psmodern_rando_tool src/rando/tool.cpp)
  target_link_libraries(psmodern_rando_tool PRIVATE psmodern_rando)
  set_target_properties(psmodern_rando_tool PROPERTIES OUTPUT_NAME psmodern_rando)
  add_executable(psmodern_automap_store_tests tests/automap_store_tests.cpp)
  target_link_libraries(psmodern_automap_store_tests PRIVATE psmodern_app)
  add_test(NAME automap_store_unit COMMAND psmodern_automap_store_tests)
  set_tests_properties(automap_unit automap_store_unit PROPERTIES LABELS fast)
  add_executable(psmodern_automap_view_tests tests/automap_view_tests.cpp)
  target_link_libraries(psmodern_automap_view_tests PRIVATE psmodern_replay)
  add_executable(psmodern_automap_session tests/automap_session.cpp src/app/sdl_host.cpp)
  target_link_libraries(psmodern_automap_session PRIVATE psmodern_app SDL2::SDL2)
  # Milestone 10: the widescreen view; the ROM parts are declared in psmodern_rom_test.
  add_executable(psmodern_retro_screen_tests tests/retro_screen_tests.cpp)
  target_link_libraries(psmodern_retro_screen_tests PRIVATE psmodern_app)
  add_executable(psmodern_retro_gameplay_tests tests/retro_gameplay_tests.cpp)
  target_link_libraries(psmodern_retro_gameplay_tests PRIVATE psmodern_app)
  add_executable(psmodern_retro_cartridge_tests tests/retro_cartridge_tests.cpp)
  target_link_libraries(psmodern_retro_cartridge_tests PRIVATE psmodern_app)
  add_executable(psmodern_retro_text_tests tests/retro_text_tests.cpp)
  target_link_libraries(psmodern_retro_text_tests PRIVATE psmodern_app)
  add_executable(psmodern_clean_background_tests tests/clean_background_tests.cpp)
  target_link_libraries(psmodern_clean_background_tests PRIVATE psmodern_app)
  add_executable(psmodern_wide_view_tests tests/wide_view_tests.cpp)
  target_link_libraries(psmodern_wide_view_tests PRIVATE psmodern_app)
  add_test(NAME wide_view_unit COMMAND psmodern_wide_view_tests unit)
  set_tests_properties(wide_view_unit PROPERTIES LABELS fast)
  add_test(NAME translation_zip_bounds COMMAND ${Python3_EXECUTABLE} -B
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/translation_archive_checks.py $<TARGET_FILE:psmodern_translation_tests>)
  set_tests_properties(translation_zip_bounds PROPERTIES LABELS fast)
  add_test(NAME routine_coverage_tools COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/coverage_tests.py)
  set_tests_properties(routine_coverage_tools PROPERTIES LABELS fast)
  add_executable(psmodern_replay_tests tests/replay_tests.cpp)
  target_link_libraries(psmodern_replay_tests PRIVATE psmodern_replay)
  add_test(NAME replay_unit COMMAND psmodern_replay_tests)
  add_executable(psmodern_checkpoint_tests tests/checkpoint_tests.cpp)
  target_link_libraries(psmodern_checkpoint_tests PRIVATE psmodern_replay)
  target_compile_definitions(psmodern_checkpoint_tests PRIVATE PSMODERN_REFERENCE_SHA256="${PSMODERN_REFERENCE_SHA256}")
  add_test(NAME replay_tools COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/replay_tools_tests.py $<TARGET_FILE:psmodern_replay_runner> $<TARGET_FILE:psmodern_checkpoint_tests> $<TARGET_FILE:psmodern_vdp_conformance> "${PSMODERN_REFERENCE_SHA256}")
  set_tests_properties(replay_unit replay_tools PROPERTIES LABELS fast)
  add_test(NAME reference_driver COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/reference_driver_tests.py
    $<TARGET_FILE:psmodern_replay_runner> "${PSMODERN_REFERENCE_EXECUTABLE}")
  # Runs alone under ctest -j because the idle HALT check uses a wall-clock deadline.
  set_tests_properties(reference_driver PROPERTIES SKIP_RETURN_CODE 77 LABELS conformance RUN_SERIAL TRUE)
  add_executable(psmodern_app_tests tests/app_tests.cpp)
  target_link_libraries(psmodern_app_tests PRIVATE psmodern_app)
  add_test(NAME app_unit COMMAND psmodern_app_tests)
  set_tests_properties(app_unit PROPERTIES LABELS fast)
  add_executable(psmodern_launcher_tests tests/launcher_tests.cpp)
  target_link_libraries(psmodern_launcher_tests PRIVATE psmodern_app)
  add_test(NAME launcher_unit COMMAND psmodern_launcher_tests)
  set_tests_properties(launcher_unit PROPERTIES LABELS fast)
  # Milestone 14: the shipped program must contain neither the Z80 core nor the
  # test oracle. The link closure of psmodern is computed here; the script
  # also inspects the symbols of the program and of the game libraries.
  function(psmodern_link_closure result)
    set(_pending ${ARGN})
    set(_seen)
    while(_pending)
      list(POP_FRONT _pending _item)
      if(_item IN_LIST _seen OR NOT TARGET ${_item})
        continue()
      endif()
      list(APPEND _seen ${_item})
      get_target_property(_type ${_item} TYPE)
      if(_type STREQUAL "INTERFACE_LIBRARY")
        set(_props INTERFACE_LINK_LIBRARIES)
      else()
        set(_props LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
      endif()
      foreach(_prop ${_props})
        get_target_property(_deps ${_item} ${_prop})
        if(_deps)
          list(APPEND _pending ${_deps})
        endif()
      endforeach()
    endwhile()
    set(${result} "${_seen}" PARENT_SCOPE)
  endfunction()
  psmodern_link_closure(_program_closure psmodern)
  string(REPLACE ";" "," _program_closure_text "${_program_closure}")
  # Review R3 L7: every static library of the program's own targets in the closure is scanned.
  set(_program_archives)
  foreach(_target IN LISTS _program_closure)
    get_target_property(_type ${_target} TYPE)
    get_target_property(_imported ${_target} IMPORTED)
    if(_type STREQUAL "STATIC_LIBRARY" AND NOT _imported)
      list(APPEND _program_archives "$<TARGET_FILE:${_target}>")
    endif()
  endforeach()
  add_test(NAME program_link_closure COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/link_tests.py
    $<TARGET_FILE:psmodern> "${CMAKE_NM}" "${_program_closure_text}" ${_program_archives})
  set_tests_properties(program_link_closure PROPERTIES LABELS fast)
  add_test(NAME version_process COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/version_process_tests.py $<TARGET_FILE:psmodern>)
  set_tests_properties(version_process PROPERTIES LABELS fast)
  add_executable(psmodern_sdl_input_tests tests/sdl_input_tests.cpp)
  target_link_libraries(psmodern_sdl_input_tests PRIVATE psmodern_app SDL2::SDL2)
  add_test(NAME sdl_input COMMAND psmodern_sdl_input_tests)
  set_tests_properties(sdl_input PROPERTIES LABELS fast)
  add_executable(psmodern_canvas_tests tests/canvas_tests.cpp)
  target_link_libraries(psmodern_canvas_tests PRIVATE psmodern_app SDL2::SDL2)
  add_test(NAME sdl_canvas COMMAND psmodern_canvas_tests)
  set_tests_properties(sdl_canvas PROPERTIES LABELS fast)
  add_executable(psmodern_z80_conformance tests/z80_conformance.cpp)
  target_link_libraries(psmodern_z80_conformance PRIVATE redcode_z80)
  if(PSMODERN_Z80_TEST_DIR)
    set(_z80_test_prefix "${PSMODERN_Z80_TEST_DIR}/")
  else()
    set(_z80_test_prefix "")
  endif()
  foreach(suite zexdoc zexall)
    if(_z80_test_prefix)
      set(_z80_test_file "${_z80_test_prefix}${suite}.com")
    else()
      set(_z80_test_file "")
    endif()
    add_test(NAME ${suite} COMMAND psmodern_z80_conformance "${_z80_test_file}" cpm)
    # Both exhaustive runs occupy a core for tens of seconds. Start them
    # early even when isolated measurements have lowered their learned cost.
    set_tests_properties(${suite} PROPERTIES SKIP_RETURN_CODE 77 LABELS conformance COST 40)
  endforeach()
  foreach(suite z80flags z80memptr z80ccf)
    if(_z80_test_prefix)
      set(_z80_test_file "${_z80_test_prefix}${suite}.tap")
    else()
      set(_z80_test_file "")
    endif()
    add_test(NAME ${suite} COMMAND psmodern_z80_conformance "${_z80_test_file}" rak)
    set_tests_properties(${suite} PROPERTIES SKIP_RETURN_CODE 77 LABELS conformance)
  endforeach()
  if(_z80_test_prefix)
    set(_woodmass_file "${_z80_test_prefix}woodmass.tap")
    set(_spectrum_file "${_z80_test_prefix}spectrum48.rom")
  else()
    set(_woodmass_file "")
    set(_spectrum_file "")
  endif()
  foreach(suite wood-flags wood-memptr)
    add_test(NAME ${suite} COMMAND psmodern_z80_conformance "${_woodmass_file}" ${suite} "${_spectrum_file}")
    set_tests_properties(${suite} PROPERTIES SKIP_RETURN_CODE 77 LABELS conformance)
  endforeach()
  add_executable(psmodern_machine_tests tests/machine_tests.cpp)
  add_executable(psmodern_routine_tests tests/routine_tests.cpp)
  target_link_libraries(psmodern_routine_tests PRIVATE psmodern_hw)
  add_test(NAME routine_unit COMMAND psmodern_routine_tests)
  add_test(NAME routine_irq_query COMMAND psmodern_routine_tests irq_query)
  set_tests_properties(routine_unit routine_irq_query PROPERTIES LABELS fast)
  # Mechanism tests of the engine on authored programs, run against the pinned
  # core through oracle::Lockstep (milestone 14 Part T: they replaced the
  # per-call verifier's own tests). The fault cases damage one field of an
  # exact body; the others are described in tests/lockstep_tests.cpp.
  add_executable(psmodern_lockstep_tests tests/lockstep_tests.cpp)
  target_link_libraries(psmodern_lockstep_tests PRIVATE psmodern_replay psmodern_oracle)
  foreach(case cycle r fetches flag memptr q ram vdp_late psg_late extra_port_read latch open_bus iff1 iff2 im i sp alternates request scheduled_nmi pad bound dispatch clean windows fields nmi_reject)
    if(case STREQUAL "clean" AND PSMODERN_ROM_TESTS AND PSMODERN_ROM_US AND PSMODERN_ROM_BR)
      add_test(NAME lockstep_clean COMMAND psmodern_lockstep_tests clean "${PSMODERN_ROM_US}" "${PSMODERN_ROM_BR}")
      set_tests_properties(lockstep_clean PROPERTIES LABELS "fast;rom")
    else()
      add_test(NAME "lockstep_${case}" COMMAND psmodern_lockstep_tests "${case}")
      set_tests_properties("lockstep_${case}" PROPERTIES LABELS fast)
    endif()
  endforeach()
  # Milestone 14 Part 0a: instruction boundaries inside bodies, under strict lockstep.
  add_executable(psmodern_core_boundary_tests tests/core_boundary_tests.cpp)
  target_link_libraries(psmodern_core_boundary_tests PRIVATE psmodern_game psmodern_oracle)
  foreach(case sweep pairs ld_a_r ei vdp abandon observers hooks)
    add_test(NAME "core_boundary_${case}" COMMAND psmodern_core_boundary_tests "${case}")
    set_tests_properties("core_boundary_${case}" PROPERTIES LABELS fast)
  endforeach()
  # Milestone 14 tooling: the registry as TSV (sheets, per-file census).
  add_executable(psmodern_registry_dump tests/registry_dump.cpp)
  target_link_libraries(psmodern_registry_dump PRIVATE psmodern_game psmodern_rom)
  # Milestone 14 Part 0b: the kits' final renderers against the oracle.
  add_executable(psmodern_kit_final_tests tests/kit_final_tests.cpp)
  target_link_libraries(psmodern_kit_final_tests PRIVATE psmodern_game psmodern_oracle)
  foreach(case transfers returns interrupts plain slices check judge lifted)
    add_test(NAME "kit_final_${case}" COMMAND psmodern_kit_final_tests "${case}")
    set_tests_properties("kit_final_${case}" PROPERTIES LABELS fast)
  endforeach()
  add_executable(psmodern_psg_tests tests/psg_tests.cpp)
  target_link_libraries(psmodern_psg_tests PRIVATE psmodern_hw)
  add_test(NAME psg_unit COMMAND psmodern_psg_tests)
  set_tests_properties(psg_unit PROPERTIES LABELS fast)
  target_link_libraries(psmodern_machine_tests PRIVATE psmodern_hw)
  add_test(NAME machine_unit COMMAND psmodern_machine_tests)
  set_tests_properties(machine_unit PROPERTIES LABELS fast)
  add_executable(psmodern_vdp_conformance tests/vdp_conformance.cpp)
  target_link_libraries(psmodern_vdp_conformance PRIVATE psmodern_hw psmodern_rom)
  add_test(NAME vdp_conformance COMMAND psmodern_vdp_conformance "${PSMODERN_VDP_TEST_DIR}")
  set_tests_properties(vdp_conformance PROPERTIES SKIP_RETURN_CODE 77 LABELS conformance)
  add_executable(psmodern_vdp_picture_tests tests/vdp_picture_tests.cpp)
  target_link_libraries(psmodern_vdp_picture_tests PRIVATE psmodern_hw)
  add_test(NAME vdp_picture COMMAND psmodern_vdp_picture_tests)
  set_tests_properties(vdp_picture PROPERTIES LABELS fast)
  add_executable(psmodern_vdp_access_tests tests/vdp_access_tests.cpp)
  target_link_libraries(psmodern_vdp_access_tests PRIVATE psmodern_hw)
  add_test(NAME vdp_access COMMAND psmodern_vdp_access_tests)
  set_tests_properties(vdp_access PROPERTIES LABELS fast)
  add_executable(psmodern_memory_tests tests/memory_tests.cpp)
  target_link_libraries(psmodern_memory_tests PRIVATE psmodern_hw)
  add_test(NAME memory_unit COMMAND psmodern_memory_tests)
  set_tests_properties(memory_unit PROPERTIES LABELS fast)
  # ROM identification and digest unit tests on authored files; needs no game ROM.
  add_executable(psmodern_unit_tests tests/rom_tests.cpp)
  target_link_libraries(psmodern_unit_tests PRIVATE psmodern_rom)
  add_test(NAME rom_unit COMMAND psmodern_unit_tests "${CMAKE_CURRENT_BINARY_DIR}/rom-unit")
  set_tests_properties(rom_unit PROPERTIES LABELS fast)
  if(WIN32)
    add_test(NAME rom_unit_cleanup COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/rom_cleanup_tests.py $<TARGET_FILE:psmodern_unit_tests>)
    # Runs alone under ctest -j: its lock is released 0.1 s before the child's
    # ~0.2 s cleanup retries end, a margin a loaded machine can eat.
    set_tests_properties(rom_unit_cleanup PROPERTIES LABELS fast SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
  endif()

  # Each ROM test executable receives a path and returns 77 when it is absent.
  # Every test that needs a game ROM carries the label rom beside its own.
  # psmodern_add_test(<name> <command>...) is add_test keeping every argument,
  # empty ones included; a quoted list argument counts as its elements. An
  # unquoted list (${ARGN}, or a variable holding a command) drops its empty
  # elements: an unconfigured ROM path or reference folder disappeared, every
  # later argument moved up one place, and the test failed instead of skipping.
  function(psmodern_add_test name)
    set(_arguments "")
    foreach(_argument IN LISTS ARGN)
      string(APPEND _arguments " [==[${_argument}]==]")
    endforeach()
    cmake_language(EVAL CODE "add_test(NAME [==[${name}]==] COMMAND${_arguments})")
  endfunction()
  # A test with interrupt sweeps (probe::Harness::sweep_interrupts); with
  # PSMODERN_FULL_SWEEP_TESTS also its full-sweep twin (see the option).
  function(psmodern_sweep_test name)
    psmodern_add_test("${name}" "${ARGN}")
    if(PSMODERN_FULL_SWEEP_TESTS)
      psmodern_add_test("${name}_full_sweep" "${ARGN}")
      set_tests_properties("${name}_full_sweep" PROPERTIES LABELS full_sweep SKIP_RETURN_CODE 77
        ENVIRONMENT PSMODERN_FULL_SWEEPS=1)
    endif()
  endfunction()
  function(psmodern_rom_test name path version)
    if(PSMODERN_ROM_TESTS)
      psmodern_sweep_test("${name}_block_transfer" psmodern_block_transfer_tests "${path}" "${version}")
      psmodern_sweep_test("${name}_battle_turn" psmodern_battle_turn_tests "${path}" "${version}")
      psmodern_sweep_test("${name}_battle_magic" psmodern_battle_magic_tests "${path}" "${version}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}")
      psmodern_sweep_test("${name}_battle_damage" psmodern_battle_damage_tests "${path}" "${version}")
      psmodern_sweep_test("${name}_battle_status" psmodern_battle_status_tests "${path}" "${version}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}")
      psmodern_sweep_test("${name}_field_magic" psmodern_field_magic_tests "${path}" "${version}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}")
      psmodern_sweep_test("${name}_battle_actor" psmodern_battle_actor_tests "${path}" "${version}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}")
      psmodern_sweep_test("${name}_battle_enemy" psmodern_battle_enemy_tests "${path}" "${version}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}")
      psmodern_sweep_test("${name}_menu_remainder" psmodern_menu_remainder_tests "${path}" "${version}")
      set_tests_properties("${name}_menu_remainder" PROPERTIES LABELS "rom;menu" SKIP_RETURN_CODE 77)
      psmodern_sweep_test("${name}_battle_outcomes" psmodern_battle_outcomes_tests "${path}" "${version}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}")
      add_test(NAME "${name}_battle_option_victory" COMMAND psmodern_battle_option_victory_tests "${path}" "${version}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}")
      psmodern_sweep_test("${name}_items_field" psmodern_items_field_tests "${path}" "${version}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}")
      psmodern_sweep_test("${name}_items_story" psmodern_items_story_tests "${path}" "${version}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}")
      psmodern_sweep_test("${name}_party_helpers" psmodern_party_helpers_tests "${path}" "${version}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}")
      psmodern_sweep_test("${name}_battle_enemy_magic" psmodern_battle_enemy_magic_tests "${path}" "${version}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}")
      set_tests_properties("${name}_battle_turn" PROPERTIES LABELS "rom;battle" SKIP_RETURN_CODE 77)
      set_tests_properties("${name}_battle_magic" PROPERTIES LABELS "rom;battle" SKIP_RETURN_CODE 77)
      set_tests_properties("${name}_battle_damage" PROPERTIES LABELS "rom;battle" SKIP_RETURN_CODE 77)
      set_tests_properties("${name}_battle_status" PROPERTIES LABELS "rom;battle" SKIP_RETURN_CODE 77)
      set_tests_properties("${name}_field_magic" PROPERTIES LABELS "rom;battle" SKIP_RETURN_CODE 77)
      set_tests_properties("${name}_battle_actor" PROPERTIES LABELS "rom;battle" SKIP_RETURN_CODE 77)
      set_tests_properties("${name}_battle_enemy" PROPERTIES LABELS "rom;battle" SKIP_RETURN_CODE 77)
      set_tests_properties("${name}_battle_outcomes" PROPERTIES LABELS "rom;battle" SKIP_RETURN_CODE 77)
      set_tests_properties("${name}_battle_option_victory" PROPERTIES LABELS "rom;battle" SKIP_RETURN_CODE 77)
      set_tests_properties("${name}_items_field" PROPERTIES LABELS "rom;battle" SKIP_RETURN_CODE 77)
      set_tests_properties("${name}_items_story" PROPERTIES LABELS "rom;battle" SKIP_RETURN_CODE 77)
      set_tests_properties("${name}_party_helpers" PROPERTIES LABELS "rom;battle" SKIP_RETURN_CODE 77)
      set_tests_properties("${name}_battle_enemy_magic" PROPERTIES LABELS "rom;battle" SKIP_RETURN_CODE 77)
      psmodern_sweep_test("${name}_battle_commands" psmodern_battle_commands_tests "${path}" "${version}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}")
      set_tests_properties("${name}_battle_commands" PROPERTIES LABELS "rom;battle" SKIP_RETURN_CODE 77)
      set_tests_properties("${name}_block_transfer" PROPERTIES LABELS rom SKIP_RETURN_CODE 77)
      psmodern_sweep_test("${name}_dungeon_layout" psmodern_dungeon_layout_tests "${path}" "${version}")
      psmodern_sweep_test("${name}_video_transfer" psmodern_video_transfer_tests "${path}" "${version}")
      psmodern_sweep_test("${name}_scenes" psmodern_scenes_tests "${path}" "${version}")
      set_tests_properties("${name}_scenes" PROPERTIES LABELS rom SKIP_RETURN_CODE 77)
      set_tests_properties("${name}_dungeon_layout" PROPERTIES LABELS rom SKIP_RETURN_CODE 77)
      set_tests_properties("${name}_video_transfer" PROPERTIES LABELS rom SKIP_RETURN_CODE 77)
      psmodern_sweep_test("${name}_recovery" psmodern_recovery_tests "${path}" "${version}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}")
      set_tests_properties("${name}_recovery" PROPERTIES LABELS "rom;recovery" SKIP_RETURN_CODE 77)
      psmodern_sweep_test("${name}_dispatch" psmodern_dispatch_tests "${path}" "${version}")
      psmodern_sweep_test("${name}_arithmetic" psmodern_arithmetic_tests "${path}" "${version}")
      set_tests_properties("${name}_dispatch" PROPERTIES LABELS rom SKIP_RETURN_CODE 77)
      set_tests_properties("${name}_arithmetic" PROPERTIES LABELS rom SKIP_RETURN_CODE 77)
      psmodern_sweep_test("${name}_interaction_messages" psmodern_interaction_messages_tests "${path}" "${version}")
      psmodern_sweep_test("${name}_battle_sprites" psmodern_battle_sprites_tests "${path}" "${version}")
      set_tests_properties("${name}_interaction_messages" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      set_tests_properties("${name}_battle_sprites" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      psmodern_sweep_test("${name}_common" psmodern_common_tests "${path}" "${version}")
      set_tests_properties("${name}_common" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      psmodern_sweep_test("${name}_sound" psmodern_sound_tests "${path}" "${version}")
      psmodern_sweep_test("${name}_joins" psmodern_joins_tests "${path}" "${version}")
      set_tests_properties("${name}_joins" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      add_test(NAME "${name}_static_walk" COMMAND psmodern_static_walk_tests "${path}" "${version}")
      set_tests_properties("${name}_static_walk" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      # Milestone 19 (plan decision 6): both sides of every explicit entry guard, and the
      # positive control (the route through 01:5538 that stopped 1.0.0 to 1.3.0).
      add_test(NAME "${name}_stop_guards" COMMAND psmodern_stop_sweep_tests "${path}" "${version}" guards)
      add_test(NAME "${name}_stop_control" COMMAND psmodern_stop_sweep_tests "${path}" "${version}" control
        "${CMAKE_CURRENT_SOURCE_DIR}/recordings")
      set_tests_properties("${name}_stop_guards" "${name}_stop_control" PROPERTIES SKIP_RETURN_CODE 77 LABELS rom)
      set_tests_properties("${name}_sound" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      psmodern_sweep_test("${name}_text" psmodern_text_tests "${path}" "${version}")
      set_tests_properties("${name}_text" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      if(version STREQUAL "br")
        add_test(NAME "${name}_text_dialogue" COMMAND psmodern_text_recording_tests "${path}" "${version}"
          "${CMAKE_CURRENT_SOURCE_DIR}/recordings/br/text-dialogue.psrec")
        set_tests_properties("${name}_text_dialogue" PROPERTIES SKIP_RETURN_CODE 77 LABELS rom)
      endif()
      add_test(NAME "${name}_controller" COMMAND psmodern_game_routine_tests "${path}" "${version}")
      set_tests_properties("${name}_controller" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      foreach(system random encounter experience money)
        psmodern_sweep_test("${name}_${system}" psmodern_${system}_tests "${path}" "${version}")
        set_tests_properties("${name}_${system}" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      endforeach()
      # Milestone 14: an IRQ and an NMI at every cycle of one segment per kit family.
      psmodern_sweep_test("${name}_interrupt_sweep" psmodern_interrupt_sweep_tests "${path}" "${version}")
      set_tests_properties("${name}_interrupt_sweep" PROPERTIES SKIP_RETURN_CODE 77 LABELS rom)
      # Milestone 14 Part 0b (review B3): private wrappers, special bodies, worked examples.
      foreach(_sweep wrappers special examples reset)
        psmodern_sweep_test("${name}_interrupt_sweep_${_sweep}" psmodern_interrupt_sweep_tests "${path}" "${version}" ${_sweep})
        set_tests_properties("${name}_interrupt_sweep_${_sweep}" PROPERTIES SKIP_RETURN_CODE 77 LABELS rom)
      endforeach()
      set(display_cart "")
      if(PSMODERN_REFERENCE_DIR)
        set(display_cart "${PSMODERN_REFERENCE_DIR}/${version}/deep-dungeon/cart-ram.bin")
      endif()
      add_test(NAME "${name}_experience_display" COMMAND psmodern_experience_display "${path}" "${version}"
        "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}/deep-dungeon.psrec" "${display_cart}")
      set_tests_properties("${name}_experience_display" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      add_test(NAME "${name}_money_display" COMMAND psmodern_money_display "${path}" "${version}"
        "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}/deep-dungeon.psrec" "${display_cart}")
      set_tests_properties("${name}_money_display" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      add_test(NAME "${name}_record" COMMAND psmodern_record_session "${path}" "${CMAKE_CURRENT_BINARY_DIR}/record-${version}" "${version}" "${PSMODERN_ROM_JP}")
      set_tests_properties("${name}_record" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      add_test(NAME "${name}_replay" COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/replay_rom_tests.py $<TARGET_FILE:psmodern_replay_runner> "${path}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}/short.psrec")
      set_tests_properties("${name}_replay" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      if(WIN32)
        # Removing the full dump tree can hit ERROR_DIR_NOT_EMPTY under parallel I/O.
        set_tests_properties("${name}_replay" PROPERTIES RUN_SERIAL TRUE)
      endif()
      # Milestone 7 added three US dungeon recordings (a walk in two parts and a
      # Continue that leaves the dungeon).
      set(checkpoints opening first-battle first-dungeon later-town boss deep-dungeon)
      if(version STREQUAL "us")
        list(APPEND checkpoints dungeon-walk-1 dungeon-walk-2 dungeon-continue road vehicles ice ${menu_new_recordings} ending sound-flute pause-gameplay pause-walk pause-phase-sweep party-defeat)
        add_test(NAME "${name}_sound_flute_census" COMMAND ${Python3_EXECUTABLE} -B
          "${CMAKE_CURRENT_SOURCE_DIR}/tests/sound_flute_census.py"
          "${CMAKE_CURRENT_BINARY_DIR}/routine-census/us/sound-flute.tsv")
        set_tests_properties("${name}_sound_flute_census" PROPERTIES SKIP_RETURN_CODE 77 LABELS "rom;checkpoint" DEPENDS "${name}_sound-flute")
        add_test(NAME "${name}_pause_walk_census" COMMAND ${Python3_EXECUTABLE} -B
          "${CMAKE_CURRENT_SOURCE_DIR}/tests/pause_walk_census.py"
          "${CMAKE_CURRENT_BINARY_DIR}/routine-census/us/pause-walk.tsv")
        set_tests_properties("${name}_pause_walk_census" PROPERTIES SKIP_RETURN_CODE 77 LABELS "rom;checkpoint" DEPENDS "${name}_pause-walk")
        add_test(NAME "${name}_pause_sweep_census" COMMAND ${Python3_EXECUTABLE} -B
          "${CMAKE_CURRENT_SOURCE_DIR}/tests/pause_walk_census.py"
          "${CMAKE_CURRENT_BINARY_DIR}/routine-census/us/pause-phase-sweep.tsv" 48)
        set_tests_properties("${name}_pause_sweep_census" PROPERTIES SKIP_RETURN_CODE 77 LABELS "rom;checkpoint" DEPENDS "${name}_pause-phase-sweep")
        add_test(NAME "${name}_pause_gameplay_census" COMMAND ${Python3_EXECUTABLE} -B
          "${CMAKE_CURRENT_SOURCE_DIR}/tests/pause_gameplay_census.py"
          "${CMAKE_CURRENT_BINARY_DIR}/routine-census/us/pause-gameplay.tsv")
        set_tests_properties("${name}_pause_gameplay_census" PROPERTIES SKIP_RETURN_CODE 77 LABELS "rom;checkpoint" DEPENDS "${name}_pause-gameplay")
      else()
        list(APPEND checkpoints save-name)
        add_test(NAME "${name}_save_name_census" COMMAND ${Python3_EXECUTABLE} -B
          "${CMAKE_CURRENT_SOURCE_DIR}/tests/save_name_census.py"
          "${CMAKE_CURRENT_BINARY_DIR}/routine-census/br/save-name.tsv")
        set_tests_properties("${name}_save_name_census" PROPERTIES SKIP_RETURN_CODE 77 LABELS "rom;checkpoint" DEPENDS "${name}_save-name")
      endif()
      foreach(checkpoint IN LISTS checkpoints)
        set(manifest "")
        if(PSMODERN_REFERENCE_DIR)
          set(manifest "${PSMODERN_REFERENCE_DIR}/${version}/${checkpoint}/manifest.txt")
        endif()
        add_test(NAME "${name}_${checkpoint}" COMMAND psmodern_checkpoint_tests
          "${path}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}/${checkpoint}.psrec" "${manifest}"
          "${CMAKE_CURRENT_BINARY_DIR}/routine-census/${version}/${checkpoint}.tsv")
        set_tests_properties("${name}_${checkpoint}" PROPERTIES SKIP_RETURN_CODE 77 LABELS "checkpoint;rom")
        # Both flags at 100 play the original; with the options on the play diverges and only the census is read.
        set(option_image "")
        if(PSMODERN_REFERENCE_DIR)
          set(option_image "${PSMODERN_REFERENCE_DIR}/${version}/${checkpoint}")
        endif()
        add_test(NAME "${name}_${checkpoint}_options" COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/replay_rom_tests.py
          $<TARGET_FILE:psmodern_replay_runner> "${path}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}/${checkpoint}.psrec" options "${option_image}" full
          "${CMAKE_CURRENT_BINARY_DIR}/option-fights/${version}/${checkpoint}.txt")
        # Each test runs its five replays side by side, so ctest -j counts it as five processors.
        set_tests_properties("${name}_${checkpoint}_options" PROPERTIES SKIP_RETURN_CODE 77 LABELS "checkpoint;rom" FIXTURES_SETUP "options_${version}"
          PROCESSORS 5)
      endforeach()
      # At least one recording of the version starts a random fight in original mode, so that the rate-0
      # check of the options tests is known to be able to fail.
      add_test(NAME "${name}_options_fights" COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/replay_rom_tests.py
        fights "${CMAKE_CURRENT_BINARY_DIR}/option-fights/${version}")
      set_tests_properties("${name}_options_fights" PROPERTIES SKIP_RETURN_CODE 77 LABELS "checkpoint;rom" FIXTURES_REQUIRED "options_${version}")
      # Milestone 7: cell-reader probes, table facts (compared with the other
      # version's tables when its ROM is configured), the movement and object
      # probes, the automap view and the automap session (its own work folder).
      if(version STREQUAL "us")
        set(other_rom "${PSMODERN_ROM_BR}")
      else()
        set(other_rom "${PSMODERN_ROM_US}")
      endif()
      add_test(NAME "${name}_dungeon_cells" COMMAND psmodern_dungeon_cells_tests "${path}" "${version}" cells)
      add_test(NAME "${name}_dungeon_tables" COMMAND psmodern_dungeon_cells_tests "${path}" "${version}" tables "${other_rom}")
      psmodern_sweep_test("${name}_dungeon_movement" psmodern_dungeon_movement_tests "${path}" "${version}")
      psmodern_sweep_test("${name}_dungeon_objects" psmodern_dungeon_objects_tests "${path}" "${version}")
      # The view test runs in three parts: the table checks and two halves of
      # the mutation of the original view drawing (states 0-199 and 200-399).
      add_test(NAME "${name}_automap_view" COMMAND psmodern_automap_view_tests "${path}" "${version}" tables)
      add_test(NAME "${name}_automap_mutation_0" COMMAND psmodern_automap_view_tests "${path}" "${version}" mutation-0)
      add_test(NAME "${name}_automap_mutation_1" COMMAND psmodern_automap_view_tests "${path}" "${version}" mutation-1)
      set_tests_properties("${name}_dungeon_cells" "${name}_dungeon_tables" "${name}_dungeon_movement" "${name}_dungeon_objects"
        "${name}_automap_view" "${name}_automap_mutation_0" "${name}_automap_mutation_1" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      # Each part has its own subfolder of the work folder. The session runs two
      # drivers on two threads and each passivity test four on four, so ctest -j
      # counts them as two and four processors.
      set(automap_session psmodern_automap_session "${path}" "${version}" "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}"
        "${PSMODERN_REFERENCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/automap-session-${version}")
      psmodern_add_test("${name}_automap_session" "${automap_session}" session)
      set_tests_properties("${name}_automap_session" PROPERTIES SKIP_RETURN_CODE 77 LABELS rom PROCESSORS 2)
      # Brazilian boss (19,550 frames) is left out: alone it takes about 45 s.
      set(passivity_recordings first-dungeon deep-dungeon)
      if(version STREQUAL "us")
        # Milestone 12's field-menu recording plays in a dungeon; places plays in a
        # town, which the automap passivity check (it needs the dungeon wait) refuses.
        list(APPEND passivity_recordings boss dungeon-walk-1 dungeon-walk-2 dungeon-continue field-menu)
        # The wrong-map paths: a new game and Continues after exploring, in
        # one driver, from the walk recordings.
        psmodern_add_test("${name}_automap_wrong_map" "${automap_session}" wrong-map)
        set_tests_properties("${name}_automap_wrong_map" PROPERTIES SKIP_RETURN_CODE 77 LABELS rom)
        # The walk chain plays the three walk recordings in one save folder,
        # one link each, in order: each Continue finds the previous save's map.
        foreach(link 1 2 3)
          psmodern_add_test("${name}_automap_chain_${link}" "${automap_session}" chain ${link})
          set_tests_properties("${name}_automap_chain_${link}" PROPERTIES SKIP_RETURN_CODE 77 LABELS rom FIXTURES_SETUP "automap_chain_${link}")
          if(link GREATER 1)
            math(EXPR previous "${link} - 1")
            set_tests_properties("${name}_automap_chain_${link}" PROPERTIES FIXTURES_REQUIRED "automap_chain_${previous}")
          endif()
        endforeach()
      endif()
      foreach(recording IN LISTS passivity_recordings)
        psmodern_add_test("${name}_automap_passivity_${recording}" "${automap_session}" passivity ${recording})
        set_tests_properties("${name}_automap_passivity_${recording}" PROPERTIES SKIP_RETURN_CODE 77 LABELS rom PROCESSORS 4)
      endforeach()
      # Milestone 11: each part's probes (state probes from a power-on machine,
      # scenario probes from the reference start images when configured), and
      # the host-observed events with routines on and off on later-town and
      # first-battle.
      foreach(part video scroll objects terrain entrances modes)
        psmodern_sweep_test("${name}_map_${part}" psmodern_map_${part}_tests "${path}" "${version}"
          "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}")
        # terrain (about 90 s alone) and modes (about 250 s alone) are too long for fast.
        if(part STREQUAL "terrain" OR part STREQUAL "modes")
          set_tests_properties("${name}_map_${part}" PROPERTIES SKIP_RETURN_CODE 77 LABELS rom)
        else()
          set_tests_properties("${name}_map_${part}" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
        endif()
      endforeach()
      add_test(NAME "${name}_map_observed" COMMAND psmodern_map_base_tests "${path}" "${version}"
        "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}")
      set_tests_properties("${name}_map_observed" PROPERTIES SKIP_RETURN_CODE 77 LABELS rom PROCESSORS 2)
      # Milestone 10: the map reader and state probes, the driver probes and
      # every recording with the widescreen option off and on. Each recording
      # test runs two drivers on two threads, so ctest -j counts it as two.
      psmodern_add_test("${name}_retro_screens" psmodern_retro_screen_tests "${path}" "${version}")
      set_tests_properties("${name}_retro_screens" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      psmodern_add_test("${name}_retro_cartridge" psmodern_retro_cartridge_tests "${path}" "${version}")
      set_tests_properties("${name}_retro_cartridge" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      psmodern_add_test("${name}_retro_text" psmodern_retro_text_tests "${path}" "${version}")
      set_tests_properties("${name}_retro_text" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      add_test(NAME "${name}_clean_background" COMMAND psmodern_clean_background_tests "${path}" "${version}" "${CMAKE_CURRENT_BINARY_DIR}/clean-background-${version}")
      set_tests_properties("${name}_clean_background" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      add_test(NAME "${name}_wide_view_reader" COMMAND psmodern_wide_view_tests rom "${path}" "${version}")
      set_tests_properties("${name}_wide_view_reader" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      add_test(NAME "${name}_wide_view_probes" COMMAND psmodern_wide_view_tests probes "${path}" "${version}"
        "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/wide-view-${version}/probes" "${other_rom}")
      set_tests_properties("${name}_wide_view_probes" PROPERTIES SKIP_RETURN_CODE 77 LABELS rom)
      # The space flight from later-town's start image: routes 81h-84h with the
      # option switched on mid-flight and a skipped flight, then 85h-88h.
      add_test(NAME "${name}_wide_view_ship" COMMAND psmodern_wide_view_tests ship "${path}" "${version}"
        "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/wide-view-${version}/ship" "81,82,83,84,extra")
      add_test(NAME "${name}_wide_view_ship_routes" COMMAND psmodern_wide_view_tests ship "${path}" "${version}"
        "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/wide-view-${version}/ship-routes" "85,86,87,88")
      set_tests_properties("${name}_wide_view_ship" "${name}_wide_view_ship_routes" PROPERTIES SKIP_RETURN_CODE 77 LABELS rom)
      set(wide_recordings opening first-battle first-dungeon later-town boss deep-dungeon short)
      if(version STREQUAL "us")
        list(APPEND wide_recordings dungeon-walk-1 dungeon-walk-2 dungeon-continue road vehicles ice ${menu_new_recordings})
      else()
        list(APPEND wide_recordings text-dialogue)
      endif()
      foreach(recording IN LISTS wide_recordings)
        add_test(NAME "${name}_wide_view_${recording}" COMMAND psmodern_wide_view_tests recording "${path}" "${version}"
          "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${version}" "${PSMODERN_REFERENCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/wide-view-${version}/${recording}" "${recording}")
        set_tests_properties("${name}_wide_view_${recording}" PROPERTIES SKIP_RETURN_CODE 77 LABELS rom PROCESSORS 2)
      endforeach()
      add_test(NAME "${name}" COMMAND psmodern_rom_tests "${path}" "${version}")
      set_tests_properties("${name}" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      if(version STREQUAL "us")
      add_test(NAME "${name}_save_process" COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/save_process_tests.py $<TARGET_FILE:psmodern> "${path}")
      # Runs alone under ctest -j: it gives real game processes 1 to 5 s of wall-clock time.
      set_tests_properties("${name}_save_process" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom" RUN_SERIAL TRUE)
      endif()
      add_test(NAME "${name}_app" COMMAND psmodern_app_rom_tests "${path}" "${version}")
      set_tests_properties("${name}_app" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      add_test(NAME "${name}_start_screen" COMMAND psmodern_launcher_tests "${path}" "${version}")
      set_tests_properties("${name}_start_screen" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
      if(version STREQUAL "us")
      add_test(NAME "${name}_unicode_process" COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/unicode_process_tests.py $<TARGET_FILE:psmodern> "${path}")
      # Runs alone under ctest -j: it gives a real game process 1 s of wall-clock time.
      set_tests_properties("${name}_unicode_process" PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom" RUN_SERIAL TRUE)
      endif()
    endif()
  endfunction()
  # ---- Milestone 12 (menus and windows): every target and test of the six
  # parts, in this one block, so that no part edits this file. The menu kit
  # against the core and the base checks (no ROM); per ROM, the host-observed
  # events and the host hold with routines on and off (menu_observed); one
  # executable per part with its ROM-free registration catalog (no arguments)
  # and its probes on a ROM. The part probes carry the labels rom and menu,
  # never fast (they grow with the part); every menu test carries menu.
  # The new US recordings of the milestone (the field menu in a dungeon; the
  # shops, hospital and church) join the checkpoints and their _options
  # variants and the widescreen recording tests through menu_new_recordings
  # (field-menu also joins the automap passivity tests, above).
  set(menu_new_recordings field-menu places)
  set(menu_parts engine windows select field places fades)
  add_executable(psmodern_menu_kit_tests tests/menu_kit_tests.cpp)
  target_link_libraries(psmodern_menu_kit_tests PRIVATE psmodern_replay)
  add_test(NAME menu_kit_unit COMMAND psmodern_menu_kit_tests)
  add_executable(psmodern_menu_base_tests tests/menu_base_tests.cpp)
  target_link_libraries(psmodern_menu_base_tests PRIVATE psmodern_app)
  add_test(NAME menu_base_unit COMMAND psmodern_menu_base_tests)
  set_tests_properties(menu_kit_unit menu_base_unit PROPERTIES LABELS "fast;menu")
  foreach(part IN LISTS menu_parts)
    add_executable(psmodern_menu_${part}_tests tests/menu_${part}_tests.cpp)
    target_link_libraries(psmodern_menu_${part}_tests PRIVATE psmodern_app)
    add_test(NAME menu_${part}_unit COMMAND psmodern_menu_${part}_tests)
    set_tests_properties(menu_${part}_unit PROPERTIES LABELS "fast;menu")
  endforeach()
  if(PSMODERN_ROM_TESTS)
    foreach(_menu_region us br)
      if(_menu_region STREQUAL us)
        set(_menu_rom "${PSMODERN_ROM_US}")
      else()
        set(_menu_rom "${PSMODERN_ROM_BR}")
      endif()
      set(_menu_inputs "${_menu_rom}" ${_menu_region} "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${_menu_region}" "${PSMODERN_REFERENCE_DIR}")
      foreach(part IN LISTS menu_parts)
        psmodern_sweep_test(rom_${_menu_region}_menu_${part} psmodern_menu_${part}_tests "${_menu_inputs}"
          "${CMAKE_CURRENT_BINARY_DIR}/menu-${_menu_region}/${part}")
        set_tests_properties(rom_${_menu_region}_menu_${part} PROPERTIES SKIP_RETURN_CODE 77 LABELS "rom;menu")
      endforeach()
      # Four recordings (five with the US field-menu one) on two threads each, then two holds with two drivers.
      psmodern_add_test(rom_${_menu_region}_menu_observed psmodern_menu_base_tests "${_menu_inputs}"
        "${CMAKE_CURRENT_BINARY_DIR}/menu-${_menu_region}/hold")
      set_tests_properties(rom_${_menu_region}_menu_observed PROPERTIES SKIP_RETURN_CODE 77 LABELS "rom;menu" PROCESSORS 2 COST 30)
    endforeach()
  endif()
  # ---- End of the milestone 12 block.
  if(PSMODERN_ROM_TESTS)
    add_executable(psmodern_record_session tests/record_session.cpp src/app/sdl_host.cpp)
    target_link_libraries(psmodern_record_session PRIVATE psmodern_platform)
    # Headless 1200-frame determinism run of the real game ROM (tests rom_us, rom_br).
    add_executable(psmodern_rom_tests tests/real_rom_tests.cpp)
    target_link_libraries(psmodern_rom_tests PRIVATE psmodern_rom psmodern_hw)
    add_executable(psmodern_app_rom_tests tests/app_rom_tests.cpp)
    target_link_libraries(psmodern_app_rom_tests PRIVATE psmodern_app)
  endif()
  psmodern_rom_test(rom_us "${PSMODERN_ROM_US}" us)
  psmodern_rom_test(rom_br "${PSMODERN_ROM_BR}" br)
  # ---- Milestone 19: the playthrough group (label playthrough). The chain test, the
  # developer tool that writes each link's start image and the plain run share one
  # executable (tests/playthrough_tests.cpp); it is always built, the tests are
  # registered only with PSMODERN_PLAYTHROUGH_TESTS. Every link found under
  # recordings/<us|br>/playthrough/ (and every part 3 recording under its extra/)
  # runs as a checkpoint (strict lockstep whatever PSMODERN_LOCKSTEP_STRICT says, the
  # seven components at every frame, no refused call, its census under
  # playthrough-census/) and once as the program plays it (its save folder under
  # playthrough-work/, made and reused by the run, never one it did not make). The group never
  # skips: a missing ROM, manifest or start image fails. It runs at milestone
  # closure (tools/AGENTS.md).
  add_executable(psmodern_playthrough_tests tests/playthrough_tests.cpp)
  target_link_libraries(psmodern_playthrough_tests PRIVATE psmodern_app)
  target_compile_definitions(psmodern_playthrough_tests PRIVATE PSMODERN_REFERENCE_SHA256="${PSMODERN_REFERENCE_SHA256}")
  # The rules' own test (normal suite, seconds): each chain rule, the experience
  # rule and the plain runner's folder ownership and final flush, shown refusing
  # their negative cases on synthetic images and one-frame links (review
  # 2026-11-25). It skips without the ROM like the other ROM tests.
  foreach(_region us br)
    string(TOUPPER "${_region}" _region_upper)
    add_test(NAME rom_${_region}_playthrough_rules COMMAND psmodern_playthrough_tests rules
      "${PSMODERN_ROM_${_region_upper}}" "${CMAKE_CURRENT_BINARY_DIR}/playthrough-rules/${_region}")
    set_tests_properties(rom_${_region}_playthrough_rules PROPERTIES SKIP_RETURN_CODE 77 LABELS "fast;rom")
  endforeach()
  # The start file's form and the start-image test's checks (normal suite, no ROM): each
  # refusing its negative case on a synthetic chain, nothing replayed.
  add_test(NAME playthrough_start_rules COMMAND psmodern_playthrough_tests start-rules
    "${CMAKE_CURRENT_BINARY_DIR}/playthrough-start-rules")
  set_tests_properties(playthrough_start_rules PROPERTIES LABELS "fast")
  if(PSMODERN_PLAYTHROUGH_TESTS)
    # The committed inventory: the links, part 3's recordings and the routes found
    # must be exactly those listed (a removed pair or chain suffix fails).
    add_test(NAME playthrough_inventory COMMAND psmodern_playthrough_tests inventory
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/playthrough_inventory.txt" "${CMAKE_CURRENT_SOURCE_DIR}/recordings"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/playthrough_routes.txt")
    set_tests_properties(playthrough_inventory PROPERTIES LABELS "playthrough")
    file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/tests/playthrough_routes.txt" _playthrough_routes REGEX "^[^#]")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/playthrough_routes.txt")
    foreach(_region us br)
      string(TOUPPER "${_region}" _region_upper)
      set(_rom "${PSMODERN_ROM_${_region_upper}}")
      set(_links_dir "${CMAKE_CURRENT_SOURCE_DIR}/recordings/${_region}/playthrough")
      set(_reference "${PSMODERN_REFERENCE_DIR}/${_region}/playthrough")
      add_test(NAME rom_${_region}_playthrough_chain COMMAND psmodern_playthrough_tests chain "${_rom}" "${_links_dir}" "${_reference}")
      # Reserve the four slots for each long chain at the start. An isolated
      # chain run can otherwise leave its CTest cost below a single link's.
      set_tests_properties(rom_${_region}_playthrough_chain PROPERTIES LABELS "playthrough;rom" PROCESSORS 4 COST 1000)
      file(GLOB _links CONFIGURE_DEPENDS "${_links_dir}/link-*.psrec")
      foreach(_link IN LISTS _links)
        get_filename_component(_stem "${_link}" NAME_WE)
        add_test(NAME rom_${_region}_playthrough_${_stem} COMMAND psmodern_checkpoint_tests --link
          "${_rom}" "${_link}" "${_reference}/${_stem}/manifest.txt"
          "${CMAKE_CURRENT_BINARY_DIR}/playthrough-census/${_region}/${_stem}.tsv")
        add_test(NAME rom_${_region}_playthrough_${_stem}_plain COMMAND psmodern_playthrough_tests plain
          "${_rom}" "${_link}" "${_reference}/${_stem}" "${CMAKE_CURRENT_BINARY_DIR}/playthrough-work/${_region}/${_stem}")
        # Run strict links before the shorter plain replays even after an
        # isolated timing has reset CTest's learned cost for one link.
        set_tests_properties(rom_${_region}_playthrough_${_stem} PROPERTIES COST 500)
        # A 40,000-frame link under strict lockstep takes several minutes.
        set_tests_properties(rom_${_region}_playthrough_${_stem} rom_${_region}_playthrough_${_stem}_plain PROPERTIES
          LABELS "playthrough;rom" TIMEOUT 7200)
      endforeach()
      # Part 3's recordings (extra/<name>.psrec, not part of the chain) start from a link's
      # end with the bytes their <name>.start file lists. Each runs as a link does (strict
      # lockstep, plain run; its census under playthrough-census/<region>/extra/) and its
      # start image is checked against its header (_start): link NN's end rebuilt from the
      # reference start images (replayed only when that is not possible) and authenticated
      # against the last frame of link NN's reference manifest before use, then the bytes set.
      file(GLOB _extras CONFIGURE_DEPENDS "${_links_dir}/extra/*.psrec")
      foreach(_extra IN LISTS _extras)
        get_filename_component(_stem "${_extra}" NAME_WE)
        set(_test rom_${_region}_playthrough_extra_${_stem})
        add_test(NAME ${_test} COMMAND psmodern_checkpoint_tests --link
          "${_rom}" "${_extra}" "${_reference}/extra/${_stem}/manifest.txt"
          "${CMAKE_CURRENT_BINARY_DIR}/playthrough-census/${_region}/extra/${_stem}.tsv")
        add_test(NAME ${_test}_plain COMMAND psmodern_playthrough_tests plain
          "${_rom}" "${_extra}" "${_reference}/extra/${_stem}" "${CMAKE_CURRENT_BINARY_DIR}/playthrough-work/${_region}/extra/${_stem}")
        add_test(NAME ${_test}_start COMMAND psmodern_playthrough_tests start "${_rom}" "${_extra}" "${_reference}")
        set_tests_properties(${_test} ${_test}_plain ${_test}_start PROPERTIES LABELS "playthrough;rom" TIMEOUT 7200)
      endforeach()
      foreach(_route IN LISTS _playthrough_routes)
        string(REGEX REPLACE "[ \t]+" ";" _route "${_route}")
        list(POP_FRONT _route _route_region _route_name)
        if(_route_region STREQUAL _region)
          add_test(NAME rom_${_region}_playthrough_route_${_route_name} COMMAND psmodern_stop_sweep_tests
            "${_rom}" ${_region} route "${CMAKE_CURRENT_SOURCE_DIR}/recordings"
            "${CMAKE_CURRENT_BINARY_DIR}/route-census/${_region}/${_route_name}.tsv" ${_route})
          set_tests_properties(rom_${_region}_playthrough_route_${_route_name} PROPERTIES LABELS "playthrough;rom")
        endif()
      endforeach()
    endforeach()
  endif()
endif()
