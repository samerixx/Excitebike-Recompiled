cmake_minimum_required(VERSION 3.24)

project(ExcitebikePC LANGUAGES CXX)

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_SDL_FRONTEND "Build the SDL desktop shell" ON)
set(EXCITEBIKE_ROM "" CACHE FILEPATH "Original Excitebike .nes ROM used for recompilation")

if(BUILD_SDL_FRONTEND)
    find_package(SDL2 CONFIG REQUIRED)
    find_package(Threads REQUIRED)
endif()

add_library(recompiler_core
    src/recompiler/cpu.cpp
    src/recompiler/recompiler.cpp
)
target_include_directories(recompiler_core PUBLIC
    src
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mit-nes-core/Source"
)

add_library(game_core
    src/game/race.cpp
    src/game/track.cpp
)
target_include_directories(game_core PUBLIC src)

add_library(nes_track_file src/nes_track_file.cpp)
target_include_directories(nes_track_file PUBLIC src)

add_executable(nes_recompiler tools/recompiler_main.cpp)
target_link_libraries(nes_recompiler PRIVATE recompiler_core)

include(CTest)

if(BUILD_SDL_FRONTEND)
    file(GLOB_RECURSE nes_core_sources CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mit-nes-core/Source/Core/*.cpp"
    )
    add_library(nes_core STATIC ${nes_core_sources})
    target_include_directories(nes_core PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mit-nes-core/Source"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_compile_features(nes_core PUBLIC cxx_std_20)
    target_link_libraries(nes_core PUBLIC recompiler_core PRIVATE Threads::Threads)
    if(WIN32)
        target_link_libraries(nes_core PRIVATE ole32 winmm)
    endif()

    set(excitebike_rom "${CMAKE_CURRENT_BINARY_DIR}/generated_rom/_excitebike.nes")
    if(EXCITEBIKE_ROM)
        get_filename_component(excitebike_rom_input "${EXCITEBIKE_ROM}" ABSOLUTE)
        if(NOT EXISTS "${excitebike_rom_input}")
            message(FATAL_ERROR "EXCITEBIKE_ROM does not exist: ${excitebike_rom_input}")
        endif()
        add_custom_command(
            OUTPUT "${excitebike_rom}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "${CMAKE_CURRENT_BINARY_DIR}/generated_rom"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${excitebike_rom_input}"
                "${excitebike_rom}"
            DEPENDS "${excitebike_rom_input}"
            VERBATIM
            COMMENT "Preparing the supplied Excitebike ROM for recompilation"
        )
    else()
        file(GLOB_RECURSE excitebike_assembly_inputs CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/_misc/*"
        )
        add_custom_command(
            OUTPUT "${excitebike_rom}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "${CMAKE_CURRENT_BINARY_DIR}/generated_rom"
            COMMAND ${CMAKE_COMMAND} -E env
                EXCITEBIKE_NO_WAIT=1
                cmd /d /c "${CMAKE_CURRENT_SOURCE_DIR}/assemble.bat"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/_excitebike.nes"
                "${excitebike_rom}"
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/assemble.bat"
                "${CMAKE_CURRENT_SOURCE_DIR}/preparations.lua"
                "${CMAKE_CURRENT_SOURCE_DIR}/bank_FF.asm"
                "${CMAKE_CURRENT_SOURCE_DIR}/bank_ram.inc"
                "${CMAKE_CURRENT_SOURCE_DIR}/bank_val.inc"
                "${CMAKE_CURRENT_SOURCE_DIR}/ld65.cfg"
                "${CMAKE_CURRENT_SOURCE_DIR}/header.bin"
                "${CMAKE_CURRENT_SOURCE_DIR}/CHR_ROM.chr"
                "${CMAKE_CURRENT_SOURCE_DIR}/ca65.exe"
                "${CMAKE_CURRENT_SOURCE_DIR}/ld65.exe"
                "${CMAKE_CURRENT_SOURCE_DIR}/lua53.exe"
                "${CMAKE_CURRENT_SOURCE_DIR}/lua53.dll"
                ${excitebike_assembly_inputs}
            VERBATIM
            COMMENT "Assembling the original Excitebike ROM"
        )
    endif()
    add_custom_target(excitebike_rom_target DEPENDS "${excitebike_rom}")

    set(generated_excitebike_native_code
        "${CMAKE_CURRENT_BINARY_DIR}/generated_excitebike_native_code.cpp")
    add_custom_command(
        OUTPUT "${generated_excitebike_native_code}"
        COMMAND $<TARGET_FILE:nes_recompiler>
            --rom "${excitebike_rom}"
            --seed-asm "${CMAKE_CURRENT_SOURCE_DIR}/bank_FF.asm"
            --single-step
            --function run_excitebike_recompiled
            --output "${generated_excitebike_native_code}"
        DEPENDS
            nes_recompiler
            excitebike_rom_target
            "${CMAKE_CURRENT_SOURCE_DIR}/bank_FF.asm"
        VERBATIM
        COMMENT "Generating native C++ from the disassembled Excitebike ROM"
    )
    add_library(excitebike_native_code OBJECT EXCLUDE_FROM_ALL
        "${generated_excitebike_native_code}"
    )
    target_include_directories(excitebike_native_code PRIVATE src)
    add_dependencies(excitebike_native_code excitebike_rom_target)

    add_executable(excitebike_pc src/nes_main.cpp)
    add_dependencies(excitebike_pc excitebike_rom_target)
    target_sources(excitebike_pc PRIVATE $<TARGET_OBJECTS:excitebike_native_code>)
    add_dependencies(excitebike_pc excitebike_native_code)
    target_link_libraries(excitebike_pc PRIVATE nes_core nes_track_file SDL2::SDL2)
    if(MINGW)
        target_link_options(excitebike_pc PRIVATE -static-libgcc -static-libstdc++)
    endif()
    if(WIN32)
        target_link_libraries(excitebike_pc PRIVATE shell32 comdlg32 comctl32)

        set(runtime_dlls)
        if(MINGW)
            get_filename_component(mingw_bin_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
            foreach(runtime_name IN ITEMS libwinpthread-1.dll)
                set(runtime_dll "${mingw_bin_dir}/${runtime_name}")
                if(NOT EXISTS "${runtime_dll}")
                    message(FATAL_ERROR "Missing MinGW runtime DLL: ${runtime_dll}")
                endif()
                list(APPEND runtime_dlls "${runtime_dll}")
            endforeach()
        endif()

        get_target_property(sdl2_runtime_dll SDL2::SDL2 IMPORTED_LOCATION)
        if(NOT sdl2_runtime_dll)
            get_target_property(sdl2_configs SDL2::SDL2 IMPORTED_CONFIGURATIONS)
            foreach(config IN LISTS sdl2_configs)
                get_target_property(sdl2_runtime_dll SDL2::SDL2 "IMPORTED_LOCATION_${config}")
                if(sdl2_runtime_dll)
                    break()
                endif()
            endforeach()
        endif()
        if(sdl2_runtime_dll AND EXISTS "${sdl2_runtime_dll}")
            get_filename_component(sdl2_extension "${sdl2_runtime_dll}" EXT)
            string(TOLOWER "${sdl2_extension}" sdl2_extension)
            if(sdl2_extension STREQUAL ".dll")
                list(APPEND runtime_dlls "${sdl2_runtime_dll}")

                # SDL2 compatibility builds can load SDL3 and libiconv dynamically.
                get_filename_component(sdl_runtime_dir "${sdl2_runtime_dll}" DIRECTORY)
                set(sdl3_runtime_dll "${sdl_runtime_dir}/SDL3.dll")
                if(EXISTS "${sdl3_runtime_dll}")
                    list(APPEND runtime_dlls "${sdl3_runtime_dll}")
                    set(iconv_runtime_dll "${sdl_runtime_dir}/libiconv-2.dll")
                    if(EXISTS "${iconv_runtime_dll}")
                        list(APPEND runtime_dlls "${iconv_runtime_dll}")
                    endif()
                endif()
            endif()
        endif()

        foreach(runtime_dll IN LISTS runtime_dlls)
            add_custom_command(TARGET excitebike_pc POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${runtime_dll}"
                    "$<TARGET_FILE_DIR:excitebike_pc>"
                VERBATIM
            )
        endforeach()
        add_custom_command(TARGET excitebike_pc POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${excitebike_rom}"
                "$<TARGET_FILE_DIR:excitebike_pc>/_excitebike.nes"
            VERBATIM
        )
    endif()
    if(BUILD_TESTING)
        add_test(NAME original_rom_boot COMMAND excitebike_pc --smoke-test)
        add_executable(audio_mix_tests tests/audio_mix_tests.cpp)
        target_link_libraries(audio_mix_tests PRIVATE nes_core)
        add_test(NAME audio_mix_tests COMMAND audio_mix_tests)
    endif()
endif()

if(BUILD_TESTING)
    add_executable(nes_track_file_tests tests/nes_track_file_tests.cpp)
    target_link_libraries(nes_track_file_tests PRIVATE nes_track_file)
    add_test(NAME nes_track_file_tests COMMAND nes_track_file_tests)

    add_executable(game_tests tests/game_tests.cpp)
    target_link_libraries(game_tests PRIVATE game_core)
    add_test(NAME game_tests COMMAND game_tests)

    set(generated_fixture "${CMAKE_CURRENT_BINARY_DIR}/generated_fixture.cpp")
    add_custom_command(
        OUTPUT "${generated_fixture}"
        COMMAND $<TARGET_FILE:nes_recompiler>
            --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/branch_arithmetic.hex"
            --origin 0xC000
            --entry 0xC000
            --function run_recompiled
            --output "${generated_fixture}"
        DEPENDS
            nes_recompiler
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/branch_arithmetic.hex"
        VERBATIM
    )

    set(generated_single_step_fixture
        "${CMAKE_CURRENT_BINARY_DIR}/generated_single_step_fixture.cpp")
    add_custom_command(
        OUTPUT "${generated_single_step_fixture}"
        COMMAND $<TARGET_FILE:nes_recompiler>
            --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/branch_arithmetic.hex"
            --origin 0xC000
            --entry 0xC000
            --single-step
            --function run_single_step_recompiled
            --output "${generated_single_step_fixture}"
        DEPENDS
            nes_recompiler
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/branch_arithmetic.hex"
        VERBATIM
    )

    set(generated_branch_fixture "${CMAKE_CURRENT_BINARY_DIR}/generated_branch_fixture.cpp")
    add_custom_command(
        OUTPUT "${generated_branch_fixture}"
        COMMAND $<TARGET_FILE:nes_recompiler>
            --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/conditional_branch.hex"
            --origin 0xC000
            --entry 0xC000
            --function run_branch_recompiled
            --output "${generated_branch_fixture}"
        DEPENDS
            nes_recompiler
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/conditional_branch.hex"
        VERBATIM
    )

    set(generated_game_fixture "${CMAKE_CURRENT_BINARY_DIR}/generated_game_fixture.cpp")
    add_custom_command(
        OUTPUT "${generated_game_fixture}"
        COMMAND $<TARGET_FILE:nes_recompiler>
            --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/sub_C32F.hex"
            --origin 0xC32F
            --entry 0xC32F
            --function run_game_subroutine
            --output "${generated_game_fixture}"
        DEPENDS
            nes_recompiler
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/sub_C32F.hex"
        VERBATIM
    )

    set(generated_indexed_fixture "${CMAKE_CURRENT_BINARY_DIR}/generated_indexed_fixture.cpp")
    add_custom_command(
        OUTPUT "${generated_indexed_fixture}"
        COMMAND $<TARGET_FILE:nes_recompiler>
            --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/indexed_memory.hex"
            --origin 0xC000
            --entry 0xC000
            --function run_indexed_recompiled
            --output "${generated_indexed_fixture}"
        DEPENDS
            nes_recompiler
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/indexed_memory.hex"
        VERBATIM
    )

    set(generated_indirect_fixture "${CMAKE_CURRENT_BINARY_DIR}/generated_indirect_fixture.cpp")
    add_custom_command(
        OUTPUT "${generated_indirect_fixture}"
        COMMAND $<TARGET_FILE:nes_recompiler>
            --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/indirect_memory.hex"
            --origin 0xC000
            --entry 0xC000
            --function run_indirect_recompiled
            --output "${generated_indirect_fixture}"
        DEPENDS
            nes_recompiler
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/indirect_memory.hex"
        VERBATIM
    )

    set(generated_alu_fixture "${CMAKE_CURRENT_BINARY_DIR}/generated_alu_fixture.cpp")
    add_custom_command(
        OUTPUT "${generated_alu_fixture}"
        COMMAND $<TARGET_FILE:nes_recompiler>
            --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/alu_operations.hex"
            --origin 0xC000
            --entry 0xC000
            --function run_alu_recompiled
            --output "${generated_alu_fixture}"
        DEPENDS
            nes_recompiler
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/alu_operations.hex"
        VERBATIM
    )

    set(generated_register_fixture "${CMAKE_CURRENT_BINARY_DIR}/generated_register_fixture.cpp")
    add_custom_command(
        OUTPUT "${generated_register_fixture}"
        COMMAND $<TARGET_FILE:nes_recompiler>
            --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/register_memory.hex"
            --origin 0xC000
            --entry 0xC000
            --function run_register_recompiled
            --output "${generated_register_fixture}"
        DEPENDS
            nes_recompiler
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/register_memory.hex"
        VERBATIM
    )

    set(generated_calls_fixture "${CMAKE_CURRENT_BINARY_DIR}/generated_calls_fixture.cpp")
    add_custom_command(
        OUTPUT "${generated_calls_fixture}"
        COMMAND $<TARGET_FILE:nes_recompiler>
            --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/subroutine_calls.hex"
            --origin 0xC000
            --entry 0xC000
            --function run_calls_recompiled
            --output "${generated_calls_fixture}"
        DEPENDS
            nes_recompiler
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/subroutine_calls.hex"
        VERBATIM
    )

    set(generated_alu_memory_fixture "${CMAKE_CURRENT_BINARY_DIR}/generated_alu_memory_fixture.cpp")
    add_custom_command(
        OUTPUT "${generated_alu_memory_fixture}"
        COMMAND $<TARGET_FILE:nes_recompiler>
            --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/alu_memory.hex"
            --origin 0xC000
            --entry 0xC000
            --function run_alu_memory_recompiled
            --output "${generated_alu_memory_fixture}"
        DEPENDS
            nes_recompiler
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/alu_memory.hex"
        VERBATIM
    )

    set(generated_extended_ops_fixture "${CMAKE_CURRENT_BINARY_DIR}/generated_extended_ops_fixture.cpp")
    add_custom_command(
        OUTPUT "${generated_extended_ops_fixture}"
        COMMAND $<TARGET_FILE:nes_recompiler>
            --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/extended_ops.hex"
            --origin 0xC000
            --entry 0xC000
            --function run_extended_ops_recompiled
            --output "${generated_extended_ops_fixture}"
        DEPENDS
            nes_recompiler
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/extended_ops.hex"
        VERBATIM
    )

    set(generated_indirect_jump_fixture "${CMAKE_CURRENT_BINARY_DIR}/generated_indirect_jump_fixture.cpp")
    add_custom_command(
        OUTPUT "${generated_indirect_jump_fixture}"
        COMMAND $<TARGET_FILE:nes_recompiler>
            --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/indirect_jump.hex"
            --origin 0xC000
            --entry 0xC000
            --function run_indirect_jump_recompiled
            --output "${generated_indirect_jump_fixture}"
        DEPENDS
            nes_recompiler
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/indirect_jump.hex"
        VERBATIM
    )

    add_executable(recompiler_tests
        tests/recompiler_tests.cpp
        "${generated_fixture}"
        "${generated_single_step_fixture}"
        "${generated_branch_fixture}"
        "${generated_game_fixture}"
        "${generated_indexed_fixture}"
        "${generated_indirect_fixture}"
        "${generated_alu_fixture}"
        "${generated_register_fixture}"
        "${generated_calls_fixture}"
        "${generated_alu_memory_fixture}"
        "${generated_extended_ops_fixture}"
        "${generated_indirect_jump_fixture}"
    )
    target_link_libraries(recompiler_tests PRIVATE recompiler_core)
    add_test(NAME recompiler_tests COMMAND recompiler_tests)
endif()
