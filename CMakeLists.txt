cmake_minimum_required(VERSION 3.24)

project(ExcitebikePC LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_SDL_FRONTEND "Build the SDL desktop shell" ON)

if(BUILD_SDL_FRONTEND)
    find_package(SDL2 CONFIG REQUIRED)
    find_package(Threads REQUIRED)
endif()

add_library(recompiler_core
    src/recompiler/cpu.cpp
    src/recompiler/recompiler.cpp
)
target_include_directories(recompiler_core PUBLIC src)

add_library(game_core
    src/game/race.cpp
    src/game/track.cpp
)
target_include_directories(game_core PUBLIC src)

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
    )
    target_compile_features(nes_core PUBLIC cxx_std_20)
    target_link_libraries(nes_core PRIVATE Threads::Threads)
    if(WIN32)
        target_link_libraries(nes_core PRIVATE ole32 winmm)
    endif()

    set(excitebike_rom "${CMAKE_CURRENT_BINARY_DIR}/generated_rom/_excitebike.nes")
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
    add_custom_target(excitebike_rom_target DEPENDS "${excitebike_rom}")

    add_executable(excitebike_pc src/nes_main.cpp)
    add_dependencies(excitebike_pc excitebike_rom_target)
    target_link_libraries(excitebike_pc PRIVATE nes_core game_core SDL2::SDL2)
    if(MINGW)
        target_link_options(excitebike_pc PRIVATE -static-libgcc -static-libstdc++)
    endif()
    if(WIN32)
        target_link_libraries(excitebike_pc PRIVATE shell32)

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
    endif()
endif()

if(BUILD_TESTING)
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

    add_executable(recompiler_tests
        tests/recompiler_tests.cpp
        "${generated_fixture}"
        "${generated_branch_fixture}"
        "${generated_game_fixture}"
    )
    target_link_libraries(recompiler_tests PRIVATE recompiler_core)
    add_test(NAME recompiler_tests COMMAND recompiler_tests)
endif()
