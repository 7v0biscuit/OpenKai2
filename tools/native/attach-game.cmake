enable_testing()
include("${CMAKE_CURRENT_LIST_DIR}/rcheevos.cmake")
set(CUSTOMIZE_BUILD ON CACHE BOOL "" FORCE)
set(SUPPORT_SCREEN_CAPTURE OFF CACHE BOOL "" FORCE)
set(SUPPORT_GIF_RECORDING OFF CACHE BOOL "" FORCE)

function(openkai2_attach_generated_sources)
    option(OPENKAI2_RUNTIME_TESTS_ONLY "Build runtime integration tests without translated game code" OFF)
    if(NOT TARGET ps2EntryRunner)
        message(FATAL_ERROR "PS2Recomp runtime runner target is unavailable")
    endif()
    set(openkai2_game "$ENV{OPENKAI2_GAME}")
    if(NOT openkai2_game)
        set(openkai2_game "budokai2")
    endif()
    if(NOT openkai2_game MATCHES "^budokai[123]$")
        message(FATAL_ERROR "OPENKAI2_GAME must be budokai1, budokai2 or budokai3, not ${openkai2_game}")
    endif()
    set(generated_dir "$ENV{OPENKAI2_WORK_DIR}/${openkai2_game}-native/output")
    get_target_property(runner_sources ps2EntryRunner SOURCES)
    if(NOT OPENKAI2_RUNTIME_TESTS_ONLY)
        list(FILTER runner_sources EXCLUDE REGEX "src/runner/register_functions\\.cpp$")
    endif()
    list(FILTER runner_sources EXCLUDE REGEX "/(runner/)?main\\.cpp$")
    set_property(TARGET ps2EntryRunner PROPERTY SOURCES "${runner_sources}")
    file(GLOB generated_sources CONFIGURE_DEPENDS "${generated_dir}/*.cpp")
    if(OPENKAI2_RUNTIME_TESTS_ONLY)
        set(generated_sources "")
    elseif(NOT generated_sources)
        message(FATAL_ERROR "No generated ${openkai2_game} sources in ${generated_dir}; run ps2_recomp first")
    endif()
    get_filename_component(project_root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../.." ABSOLUTE)
    include("${project_root}/tools/native/discord.cmake")
    openkai2_add_discord("${project_root}" TRUE)
    target_link_libraries(ps2EntryRunner PRIVATE openkai2_discord_presence)
    execute_process(COMMAND git -C "${project_root}" rev-parse HEAD
        OUTPUT_VARIABLE runtime_revision OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(NOT runtime_revision)
        set(runtime_revision "unknown")
    endif()
    file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/openkai2_build_revision.h"
        CONTENT "#define OPENKAI2_SOURCE_REVISION \"@runtime_revision@\"\n" @ONLY)
    set_property(SOURCE "${project_root}/src/main.cpp" "${project_root}/src/companion_game.cpp" TARGET_DIRECTORY ps2EntryRunner
        APPEND PROPERTY INCLUDE_DIRECTORIES "${CMAKE_BINARY_DIR}")
    add_library(openkai2_disc STATIC "${project_root}/src/disc_image.cpp" "${project_root}/src/mods/afs.cpp"
        "${project_root}/src/mods/disc_overlay.cpp" "${project_root}/src/mods/mod_library.cpp" "${project_root}/src/mods/mod_package.cpp"
        "${project_root}/src/mods/importer.cpp" "${project_root}/src/mods/roster.cpp"
        "${project_root}/src/mods/select_alternates.cpp" "${project_root}/src/mods/select_screen.cpp" "${project_root}/src/mods/capsules.cpp"
        "${project_root}/src/mods/disc_identity.cpp" "${project_root}/src/mods/budokai3.cpp" "${project_root}/src/mods/stages.cpp"
        "${project_root}/src/cpu_difficulty.cpp" "${project_root}/src/randomizer.cpp" "${project_root}/src/speedrun_rules.cpp")
    target_include_directories(openkai2_disc PUBLIC "${project_root}/src")
    target_compile_features(openkai2_disc PUBLIC cxx_std_17)
    if(WIN32)
        target_link_libraries(openkai2_disc PUBLIC bcrypt)
    endif()
    add_library(openkai2_speedrun STATIC "${project_root}/src/speedrun.cpp" "${project_root}/src/speedrun_host.cpp" "${project_root}/src/achievements.cpp")
    target_link_libraries(openkai2_speedrun PUBLIC openkai2_disc)
    if(WIN32)
        target_link_libraries(openkai2_speedrun PUBLIC ws2_32)
    endif()
    target_link_libraries(ps2EntryRunner PRIVATE openkai2_speedrun)
    openkai2_add_rcheevos("${project_root}")
    add_library(openkai2_retro STATIC "${project_root}/src/retroachievements.cpp")
    target_include_directories(openkai2_retro PUBLIC "${project_root}/src")
    target_link_libraries(openkai2_retro PUBLIC openkai2_rcheevos openkai2_disc)
    if(WIN32)
        target_link_libraries(openkai2_retro PUBLIC winhttp)
    endif()
    target_link_libraries(ps2EntryRunner PRIVATE openkai2_retro)
    add_library(openkai2_launcher_model STATIC "${project_root}/src/launcher/settings.cpp" "${project_root}/src/launcher/home_music.cpp" "${project_root}/src/launcher/game_soundtrack.cpp" "${project_root}/src/speedrun_images.cpp"
        "${project_root}/src/launcher/saves.cpp" "${project_root}/src/launcher/content_unlock.cpp" "${project_root}/src/launcher/session.cpp" "${project_root}/src/launcher/update.cpp" "${project_root}/src/launcher/speedrun_session.cpp")
    target_link_libraries(openkai2_launcher_model PUBLIC openkai2_disc)
    target_compile_features(openkai2_launcher_model PUBLIC cxx_std_17)
    if(WIN32)
        target_link_libraries(openkai2_launcher_model PUBLIC windowscodecs ole32 uuid)
    endif()
    if(MSVC)
        target_compile_options(openkai2_launcher_model PRIVATE /utf-8)
    endif()
    target_link_libraries(ps2EntryRunner PRIVATE openkai2_launcher_model)
    if(WIN32)
        # The first icon labels the executable; GLFW gives its game window GLFW_ICON.
        set(icon "${project_root}/packaging/windows/openkai2.ico")
        file(WRITE "${CMAKE_BINARY_DIR}/openkai2_icon.rc" "1 ICON \"${icon}\"\nGLFW_ICON ICON \"${icon}\"\n")
        target_sources(ps2EntryRunner PRIVATE "${CMAKE_BINARY_DIR}/openkai2_icon.rc")
    endif()
    include("${project_root}/tools/native/launcher-ui.cmake")
    openkai2_add_launcher_ui("${project_root}" TRUE)
    if(WIN32)
        target_link_libraries(ps2EntryRunner PRIVATE openkai2_launcher_ui)
    endif()
    add_executable(openkai2_launcher_tests "${project_root}/tests/launcher_model_tests.cpp")
    add_executable(openkai2_split_image_tests "${project_root}/tests/split_image_tests.cpp")
    target_link_libraries(openkai2_split_image_tests PRIVATE openkai2_launcher_model)
    add_test(NAME speedrun_split_images COMMAND openkai2_split_image_tests)
    target_link_libraries(openkai2_launcher_tests PRIVATE openkai2_launcher_model)
    if(MSVC)
        target_compile_options(openkai2_launcher_tests PRIVATE /utf-8)
    endif()
    add_test(NAME launcher_settings_saves COMMAND openkai2_launcher_tests)
    add_executable(openkai2_content_unlock_tests "${project_root}/tests/content_unlock_tests.cpp")
    target_link_libraries(openkai2_content_unlock_tests PRIVATE openkai2_launcher_model)
    add_test(NAME content_unlock_saves COMMAND openkai2_content_unlock_tests)
    add_executable(openkai2_speedrun_rules_tests "${project_root}/tests/speedrun_rules_tests.cpp")
    target_link_libraries(openkai2_speedrun_rules_tests PRIVATE openkai2_launcher_model)
    add_test(NAME speedrun_category_setup COMMAND openkai2_speedrun_rules_tests)
    find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
    find_package(Threads REQUIRED)
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${project_root}/tools/native/translation-entries.py"
        --emit-check-header "${CMAKE_BINARY_DIR}/openkai2_translation_entries.h"
        COMMAND_ERROR_IS_FATAL ANY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${project_root}/tools/native/translation-entries.py")
    if(NOT OPENKAI2_RUNTIME_TESTS_ONLY)
        if(openkai2_game STREQUAL "budokai2")
            execute_process(COMMAND "${Python3_EXECUTABLE}"
                "${project_root}/tools/native/translation-entries.py"
                --verify-generated "${generated_dir}"
                COMMAND_ERROR_IS_FATAL ANY)
            set(generated_patchers delay-slots projection vector-macros select-screen capsules ee-branches tail-jumps fpu-sqrt field-reads)
        else()
            set(generated_patchers delay-slots vector-macros ee-branches fpu-sqrt)
            if(openkai2_game STREQUAL "budokai1")
                list(APPEND generated_patchers projection music-stream)
            elseif(openkai2_game STREQUAL "budokai3")
                list(APPEND generated_patchers projection)
            endif()
        endif()
        foreach(patcher IN LISTS generated_patchers)
            set(patcher_arguments "")
            if(patcher STREQUAL "projection")
                set(patcher_arguments --game "${openkai2_game}")
            endif()
            execute_process(COMMAND "${Python3_EXECUTABLE}"
                "${project_root}/tools/native/patch-${patcher}.py"
                --directory "${generated_dir}" ${patcher_arguments}
                COMMAND_ERROR_IS_FATAL ANY)
        endforeach()
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
            "${project_root}/tools/native/translation-entries.py")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${project_root}/tools/native/patch-delay-slots.py"
        "${project_root}/tools/native/patch-projection.py"
        "${project_root}/tools/native/patch-music-stream.py"
        "${project_root}/tools/native/patch-vector-macros.py"
        "${project_root}/tools/native/patch-select-screen.py"
        "${project_root}/tools/native/patch-capsules.py"
        "${project_root}/tools/native/patch-ee-branches.py"
        "${project_root}/tools/native/patch-tail-jumps.py"
        "${project_root}/tools/native/patch-fpu-sqrt.py"
        "${project_root}/tools/native/patch-field-reads.py")
    set(overlay_dir "${CMAKE_BINARY_DIR}/openkai2-overlays")
    include("${project_root}/tools/native/vector-core.cmake")
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${project_root}/tools/native/prepare-overlays.py"
        --upstream "${CMAKE_SOURCE_DIR}" --output "${overlay_dir}"
        COMMAND_ERROR_IS_FATAL ANY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${project_root}/tools/native/patches/launcher-display.patch"
        "${project_root}/tools/native/patches/window-redraw-pacing.patch"
        "${project_root}/tools/native/patches/disc-timing.patch"
        "${project_root}/tools/native/patches/disc-timing-tests.patch"
        "${project_root}/tools/native/patches/fpu-conversion.patch"
        "${project_root}/tools/native/patches/soft-double-math.patch"
        "${project_root}/tools/native/patches/vector-data-memory.patch"
        "${project_root}/tools/native/patches/gif-path-timings.patch"
        "${project_root}/tools/native/patches/spu2-mirror.patch"
        "${project_root}/tools/native/patches/vif-unpack-lanes.patch"
        "${project_root}/tools/native/patches/iop-unaligned-loads.patch"
        "${project_root}/tools/native/patches/gs-worker-thread.patch"
        "${project_root}/tools/native/patches/gs-image-queue.patch"
        "${project_root}/tools/native/patches/field-requests.patch"
        "${project_root}/tools/native/patches/field-pipeline.patch"
        "${project_root}/tools/native/patches/integer-depth.patch"
        "${project_root}/tools/native/patches/dma-worker.patch"
        "${project_root}/tools/native/patches/io-registers.patch"
        "${project_root}/tools/native/patches/vif-fill-writes.patch"
        "${project_root}/tools/native/patches/spu2-dma-progress.patch"
        "${project_root}/tools/native/patches/guest-varargs.patch"
        "${project_root}/tools/native/patches/mod-disc-overlay.patch"
        "${project_root}/tools/native/patches/simulation-pacing.patch"
        "${project_root}/tools/native/patches/vector-native-backend.patch"
        "${project_root}/tools/native/patches/guest-timing.patch"
        "${project_root}/tools/native/patches/vu-context.patch"
        "${project_root}/tools/native/patches/draw-history-sampling.patch"
        "${project_root}/tools/native/patches/texture-cache-binding.patch"
        "${project_root}/tools/native/patches/tested-pixel-writer.patch"
        "${project_root}/tools/native/patches/host-audio-device.patch"
        "${project_root}/tools/native/patches/vector-throughput.patch"
        "${project_root}/tools/native/patches/vector-scheduling.patch"
        "${project_root}/tools/native/patches/vector-arithmetic.patch"
        "${project_root}/tools/native/patches/vif-unpack.patch"
        "${project_root}/tools/native/patches/raster-shading.patch"
        "${project_root}/tools/native/patches/vector-product-flags.patch"
        "${project_root}/tools/native/patches/vector-transfers.patch"
        "${project_root}/tools/native/patches/vector-operands.patch"
        "${project_root}/tools/native/patches/vector-flag-batches.patch"
        "${project_root}/tools/native/patches/vector-fetch-validation.patch"
        "${project_root}/tools/native/patches/vector-constant-register.patch"
        "${project_root}/tools/native/patches/vector-fmac-kernel.patch"
        "${project_root}/tools/native/patches/gpu-rendering.patch"
        "${project_root}/tools/native/patches/flat-depth.patch"
        "${project_root}/tools/native/patches/display-pacing.patch"
        "${project_root}/tools/native/patches/gif-vertex-state.patch"
        "${project_root}/tools/native/patches/gif-tag-format.patch"
        "${project_root}/tools/native/patches/vector-code-diagnostics.patch"
        "${project_root}/tools/native/patches/work-timings.patch"
        "${project_root}/tools/native/patches/disc-layout.patch"
        "${project_root}/tools/native/patches/iop-startup.patch"
        "${project_root}/tools/native/patches/dma-receive.patch"
        "${project_root}/tools/native/patches/startup-diagnostics.patch"
        "${project_root}/tools/native/patches/callback-stacks.patch"
        "${project_root}/tools/native/patches/thread-bootstrap.patch"
        "${project_root}/tools/native/patches/thread-wakeup.patch"
        "${project_root}/tools/native/patches/thread-priority.patch"
        "${project_root}/tools/native/patches/graphics-diagnostics.patch"
        "${project_root}/tools/native/patches/interlaced-display.patch"
        "${project_root}/tools/native/patches/sprite-coordinates.patch"
        "${project_root}/tools/native/patches/field-presentation.patch"
        "${project_root}/tools/native/patches/mpeg-ipu-input.patch"
        "${project_root}/tools/native/patches/mpeg-native-scheduling.patch"
        "${project_root}/tools/native/patches/movie-performance-diagnostics.patch"
        "${project_root}/tools/native/patches/sprite-sampling.patch"
        "${project_root}/tools/native/patches/sprite-throughput.patch"
        "${project_root}/tools/native/patches/host-input.patch"
        "${project_root}/tools/native/patches/asynchronous-presentation.patch"
        "${project_root}/tools/native/patches/input-observation.patch"
        "${project_root}/tools/native/patches/texture-pages.patch"
        "${project_root}/tools/native/patches/empty-dma-completion.patch"
        "${project_root}/tools/native/patches/parallel-sprites.patch"
        "${project_root}/tools/native/patches/guest-progress.patch"
        "${project_root}/tools/native/patches/interrupt-critical-sections.patch"
        "${project_root}/tools/native/patches/sprite-formats.patch"
        "${project_root}/tools/native/patches/pixel-blending.patch"
        "${project_root}/tools/native/patches/spu2-pcm-output.patch"
        "${project_root}/tools/native/patches/iop-import-cache.patch"
        "${project_root}/tools/native/patches/small-triangles.patch"
        "${project_root}/tools/native/patches/iop-execution.patch"
        "${project_root}/tools/native/patches/ct32-pixels.patch"
        "${project_root}/tools/native/patches/early-depth.patch"
        "${project_root}/tools/native/patches/prepared-clut.patch"
        "${project_root}/tools/native/patches/draw-clut-sampling.patch"
        "${project_root}/tools/native/patches/gs-queue-overlap.patch"
        "${project_root}/tools/native/patches/frame-reuse.patch"
        "${project_root}/tools/native/patches/mpeg-sdk-layout.patch"
        "${project_root}/tools/native/patches/vblank-rate.patch"
        "${project_root}/tools/native/patches/kernel-interrupts.patch"
        "${project_root}/tools/native/patches/triangle-offsets.patch"
        "${project_root}/tools/native/patches/iop-critical-sections.patch"
        "${project_root}/tools/native/patches/iop-native-modules.patch"
        "${project_root}/tools/native/patches/gpu-shutdown-order.patch"
        "${project_root}/tools/native/patches/shared-fight-screen.patch"
        "${project_root}/tools/native/prepare-overlays.py")
    get_target_property(iop_sources ps2_iop SOURCES)
    set(overlay_iop_sources "")
    foreach(source IN LISTS iop_sources)
        set(relative "${source}")
        if(IS_ABSOLUTE "${source}")
            file(RELATIVE_PATH relative "${CMAKE_SOURCE_DIR}/ps2xIOP" "${source}")
        endif()
        if(relative MATCHES "^src/emulator/(.+)$")
            set(source "${overlay_dir}/emulator/${CMAKE_MATCH_1}")
        endif()
        list(APPEND overlay_iop_sources "${source}")
    endforeach()
    set_property(TARGET ps2_iop PROPERTY SOURCES "${overlay_iop_sources}")
    target_compile_definitions(ps2_iop PRIVATE OPENKAI2_SPU2_PCM=1)
    target_sources(ps2_iop PRIVATE "${project_root}/src/cdvd_rpc.cpp")
    target_include_directories(ps2_iop BEFORE PRIVATE "${overlay_dir}")
    set(iop_native_dir "${CMAKE_BINARY_DIR}/openkai2-iop-native")
    set(iop_native_arguments --output "${iop_native_dir}")
    if(OPENKAI2_GAME_DISC)
        list(APPEND iop_native_arguments --disc "${OPENKAI2_GAME_DISC}")
    endif()
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${project_root}/tools/native/iop-native-modules.py" ${iop_native_arguments}
        COMMAND_ERROR_IS_FATAL ANY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${project_root}/tools/native/iop-native-modules.py")
    file(GLOB iop_native_sources "${iop_native_dir}/*.cpp")
    target_sources(ps2_iop PRIVATE "${overlay_dir}/emulator/core/iop_native_modules.cpp" ${iop_native_sources})
    set_source_files_properties(${iop_native_sources} PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
    foreach(test IN ITEMS ps2_iop_emulator_tests ps2_iop_import_tests
            ps2_iop_compatibility_tests ps2_iop_import_version_tests)
        if(TARGET ${test})
            target_include_directories(${test} BEFORE PRIVATE "${overlay_dir}" "${project_root}/src")
        endif()
    endforeach()
    if(TARGET ps2_iop_emulator_tests)
        get_target_property(iop_test_sources ps2_iop_emulator_tests SOURCES)
        list(FILTER iop_test_sources EXCLUDE REGEX "(^|/)iop_emulator_tests\\.cpp$")
        set_property(TARGET ps2_iop_emulator_tests PROPERTY SOURCES "${iop_test_sources}")
        target_sources(ps2_iop_emulator_tests PRIVATE "${overlay_dir}/tests/iop_emulator_tests.cpp")
    endif()
    include("${project_root}/tools/native/spu2-core.cmake")
    target_link_libraries(ps2_iop PRIVATE openkai2_disc openkai2_spu2)
    add_library(openkai2_guest_checks STATIC "${project_root}/src/sound_checks.cpp"
        "${project_root}/src/iop_checks.cpp" "${project_root}/src/iop_wait_checks.cpp")
    target_compile_definitions(openkai2_guest_checks PRIVATE OPENKAI2_SPU2_PCM=1)
    target_include_directories(openkai2_guest_checks PUBLIC "${project_root}/src"
        PRIVATE "${CMAKE_SOURCE_DIR}/ps2xIOP/src")
    target_include_directories(openkai2_guest_checks BEFORE PRIVATE "${overlay_dir}")
    target_link_libraries(openkai2_guest_checks PUBLIC ps2_iop)
    add_executable(openkai2_spu2_tests "${project_root}/tests/spu2_mirror_tests.cpp")
    target_link_libraries(openkai2_spu2_tests PRIVATE openkai2_spu2)
    add_test(NAME spu2_mirror COMMAND openkai2_spu2_tests)
    add_executable(openkai2_sound_tests "${project_root}/tests/sound_register_tests.cpp")
    target_link_libraries(openkai2_sound_tests PRIVATE openkai2_guest_checks)
    add_test(NAME sound_registers COMMAND openkai2_sound_tests)
    add_executable(openkai2_iop_pipeline_tests "${project_root}/tests/iop_pipeline_tests.cpp")
    target_link_libraries(openkai2_iop_pipeline_tests PRIVATE openkai2_guest_checks)
    add_test(NAME iop_import_pipeline COMMAND openkai2_iop_pipeline_tests)
    add_executable(openkai2_iop_native_tests "${project_root}/tests/iop_native_tests.cpp")
    target_include_directories(openkai2_iop_native_tests PRIVATE "${overlay_dir}" "${project_root}/src")
    target_link_libraries(openkai2_iop_native_tests PRIVATE ps2_iop)
    add_test(NAME iop_native_modules COMMAND openkai2_iop_native_tests)
    add_executable(openkai2_iop_wait_tests "${project_root}/tests/iop_wait_tests.cpp")
    target_link_libraries(openkai2_iop_wait_tests PRIVATE openkai2_guest_checks)
    add_test(NAME iop_wait_diagnostics COMMAND openkai2_iop_wait_tests)
    get_target_property(runtime_sources ps2_runtime SOURCES)
    set(overlay_runtime_sources "")
    set(thread_overlay_count 0)
    foreach(source IN LISTS runtime_sources)
        if(source MATCHES "(^|/)src/lib/gs/ps2_gs_memory\\.cpp$")
            continue()
        endif()
        if(source MATCHES "(^|/)src/lib/gs/gs_cpu_backend\\.cpp$")
            set(source "${project_root}/tools/native/raster-unit.cpp")
            set_property(SOURCE "${source}" TARGET_DIRECTORY ps2_runtime APPEND PROPERTY
                INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/ps2xRuntime/src/lib/gs")
        endif()
        if(source MATCHES "(^|/)src/lib/vu/ps2_vu1_(upper|lower)\\.cpp$")
            continue()
        endif()
        if(source MATCHES "(^|/)src/lib/vu/ps2_vu1_core\\.cpp$")
            set(source "${project_root}/tools/native/vector-unit.cpp")
            set_property(SOURCE "${source}" TARGET_DIRECTORY ps2_runtime APPEND PROPERTY
                INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/ps2xRuntime/src/lib/vu")
        endif()
        if(source MATCHES "(^|/)src/lib/ps2_audio\\.cpp$")
            set(source "${project_root}/src/silent_audio_backend.cpp")
        endif()
        if(source MATCHES "(^|/)src/lib/Kernel/EeScheduler\\.cpp$")
            set(source "${overlay_dir}/Kernel/EeScheduler.cpp")
        endif()
        if(source MATCHES "(^|/)src/lib/(ps2_memory|ps2_runtime|ps2_pad|ps2_iop_host|ps2_vif1_interpreter)\\.cpp$")
            get_filename_component(runtime_file "${source}" NAME)
            set(source "${overlay_dir}/runtime/${runtime_file}")
        endif()
        if(source MATCHES "(^|/)src/lib/gs/(gs_cpu_backend|gs_frontend)\\.cpp$")
            get_filename_component(graphics_file "${source}" NAME)
            set(source "${overlay_dir}/runtime/gs/${graphics_file}")
        endif()
        string(REPLACE "${CMAKE_SOURCE_DIR}/ps2xRuntime/src/lib/Kernel/Stubs/"
            "${overlay_dir}/Kernel/Stubs/" source "${source}")
        string(REPLACE "\\" "/" normalized_source "${source}")
        if(normalized_source MATCHES "(^|/)src/lib/Kernel/Syscalls/Thread\\.cpp$")
            set(source "${overlay_dir}/Kernel/Syscalls/Thread.cpp")
            math(EXPR thread_overlay_count "${thread_overlay_count}+1")
            message(STATUS "EE thread implementation: ${source}")
        endif()
        if(source MATCHES "/gs/(gs_cpu_backend|gs_frontend|ps2_gs_memory)\\.cpp$")
            set_property(SOURCE "${source}" TARGET_DIRECTORY ps2_runtime APPEND PROPERTY
                INCLUDE_DIRECTORIES "${overlay_dir}/include")
        endif()
        list(APPEND overlay_runtime_sources "${source}")
    endforeach()
    if(NOT thread_overlay_count EQUAL 1)
        message(FATAL_ERROR "Expected exactly one patched EE thread implementation; found ${thread_overlay_count}")
    endif()
    set_property(TARGET ps2_runtime PROPERTY SOURCES "${overlay_runtime_sources}")
    target_sources(ps2_runtime PRIVATE "${project_root}/src/vector/backend.cpp")
    target_link_libraries(ps2_runtime PRIVATE openkai2_vector_core)
    include("${project_root}/tools/native/soundtouch.cmake")
    openkai2_add_soundtouch("${project_root}")
    target_link_libraries(ps2_runtime PRIVATE openkai2_soundtouch)
    target_sources(ps2_runtime PRIVATE "${project_root}/src/runtime_layout.cpp" "${project_root}/src/host_audio.cpp" "${project_root}/src/audio_device.cpp" "${project_root}/src/work_timings.cpp" "${project_root}/src/precise_wait.cpp"
        "${project_root}/src/graphics_settings.cpp" "${project_root}/src/render/presentation_filter.cpp")
    file(READ "${project_root}/src/render/gs_compute.comp" openkai2_gpu_shader)
    file(READ "${project_root}/src/render/gs_transfer.comp" openkai2_gpu_transfer_shader)
    foreach(shader openkai2_gpu_shader openkai2_gpu_transfer_shader)
        set(${shader}_parts "")
        string(LENGTH "${${shader}}" length)
        set(offset 0)
        while(offset LESS length)
            string(SUBSTRING "${${shader}}" ${offset} 12000 part)
            string(APPEND ${shader}_parts "R\"OKGPU(${part})OKGPU\"\n")
            math(EXPR offset "${offset}+12000")
        endwhile()
    endforeach()
    configure_file("${project_root}/src/render/shader_source.h.in"
        "${CMAKE_CURRENT_BINARY_DIR}/openkai2_gpu_shader.h" @ONLY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${project_root}/src/render/gs_compute.comp"
        "${project_root}/src/render/gs_transfer.comp")
    # Keep individual literals below MSVC's string-literal limit. The original
    # AMD headers remain byte-for-byte intact in the source tree.
    set(openkai2_fsr_parts "")
    foreach(header ffx_a.h ffx_fsr1.h)
        set(path "${project_root}/third_party/fidelityfx-fsr/${header}")
        file(READ "${path}" contents)
        string(LENGTH "${contents}" length)
        set(offset 0)
        while(offset LESS length)
            string(SUBSTRING "${contents}" ${offset} 12000 part)
            string(APPEND openkai2_fsr_parts "R\"OKFSR(${part})OKFSR\",\n")
            math(EXPR offset "${offset}+12000")
        endwhile()
        string(APPEND openkai2_fsr_parts "\"\\n\",\n")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
    endforeach()
    configure_file("${project_root}/src/render/fsr_source.h.in"
        "${CMAKE_CURRENT_BINARY_DIR}/openkai2_fsr_shader.h" @ONLY)
    target_sources(ps2_runtime PRIVATE "${project_root}/src/render/gpu_device.cpp"
        "${project_root}/src/render/gpu_backend.cpp" "${project_root}/src/render/async_backend.cpp" "${project_root}/src/render/hd_textures.cpp" "${project_root}/src/render/gpu_window.cpp"
        "${project_root}/src/render/gpu_compute_vk.cpp"
        "${project_root}/src/render/gpu_compute_d3d12.cpp")
    find_program(OPENKAI2_GLSLANG glslangValidator)
    if(WIN32)
        find_program(OPENKAI2_SPIRV_CROSS spirv-cross)
        find_program(OPENKAI2_DXC dxc HINTS "$ENV{OPENKAI2_DXC_DIR}")
    endif()
    set(openkai2_dxil_parts "")
    set(openkai2_d3d12 FALSE)
    if(OPENKAI2_SPIRV_CROSS AND OPENKAI2_DXC)
        set(openkai2_d3d12 TRUE)
        file(READ "${project_root}/src/render/gs_compute_prelude.hlsl" openkai2_hlsl_prelude)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${project_root}/src/render/gs_compute_prelude.hlsl")
    endif()
    if(OPENKAI2_GLSLANG)
        set(openkai2_spirv_header "${CMAKE_CURRENT_BINARY_DIR}/openkai2_gpu_spirv.h")
        set(openkai2_spirv_parts "")
        foreach(stage raster transfer hires seed resolve)
            set(stage_define "")
            if(stage STREQUAL "transfer")
                set(stage_source "${project_root}/src/render/gs_transfer.comp")
            else()
                set(stage_source "${project_root}/src/render/gs_compute.comp")
            endif()
            if(stage STREQUAL "hires")
                set(stage_define "-DHIRES")
            elseif(stage STREQUAL "seed")
                set(stage_define "-DSEED")
            elseif(stage STREQUAL "resolve")
                set(stage_define "-DRESOLVE")
            endif()
            set(stage_header "${CMAKE_CURRENT_BINARY_DIR}/openkai2_gpu_spirv_${stage}.h")
            execute_process(COMMAND "${OPENKAI2_GLSLANG}" -V --target-env vulkan1.0 -S comp ${stage_define} "${stage_source}"
                --vn "openkai2_${stage}_spirv" -o "${stage_header}" RESULT_VARIABLE stage_result OUTPUT_QUIET)
            if(NOT stage_result EQUAL 0)
                message(FATAL_ERROR "Cannot compile ${stage_source} to SPIR-V")
            endif()
            file(READ "${stage_header}" stage_contents)
            string(REPLACE "#pragma once" "" stage_contents "${stage_contents}")
            string(APPEND openkai2_spirv_parts "${stage_contents}\n")
            if(openkai2_d3d12)
                set(stage_binary "${CMAKE_CURRENT_BINARY_DIR}/openkai2_gpu_${stage}.spv")
                execute_process(COMMAND "${OPENKAI2_GLSLANG}" -V --target-env vulkan1.0 -S comp ${stage_define} "${stage_source}"
                    -o "${stage_binary}" RESULT_VARIABLE stage_result OUTPUT_QUIET)
                if(NOT stage_result EQUAL 0)
                    message(FATAL_ERROR "Cannot compile ${stage_source} to SPIR-V")
                endif()
                execute_process(COMMAND "${OPENKAI2_SPIRV_CROSS}" --hlsl --shader-model 60 --hlsl-force-storage-buffer-as-uav
                    "${stage_binary}" OUTPUT_VARIABLE stage_hlsl RESULT_VARIABLE stage_result)
                if(NOT stage_result EQUAL 0)
                    message(FATAL_ERROR "Cannot convert ${stage_source} to HLSL")
                endif()
                set(stage_hlsl_file "${CMAKE_CURRENT_BINARY_DIR}/openkai2_gpu_${stage}.hlsl")
                file(WRITE "${stage_hlsl_file}" "${openkai2_hlsl_prelude}${stage_hlsl}")
                set(stage_dxil_header "${CMAKE_CURRENT_BINARY_DIR}/openkai2_gpu_dxil_${stage}.h")
                execute_process(COMMAND "${OPENKAI2_DXC}" -nologo -T cs_6_0 -E main -O3 -Vn "openkai2_${stage}_dxil"
                    -Fh "${stage_dxil_header}" "${stage_hlsl_file}" RESULT_VARIABLE stage_result ERROR_VARIABLE stage_error OUTPUT_QUIET)
                if(NOT stage_result EQUAL 0)
                    message(FATAL_ERROR "Cannot compile ${stage_hlsl_file} to DXIL: ${stage_error}")
                endif()
                file(READ "${stage_dxil_header}" stage_contents)
                string(REPLACE "const unsigned char" "inline constexpr unsigned char" stage_contents "${stage_contents}")
                string(APPEND openkai2_dxil_parts "${stage_contents}\n")
            endif()
        endforeach()
        file(WRITE "${openkai2_spirv_header}.new" "#pragma once\n#include <cstdint>\n${openkai2_spirv_parts}")
        file(COPY_FILE "${openkai2_spirv_header}.new" "${openkai2_spirv_header}" ONLY_IF_DIFFERENT)
        target_include_directories(ps2_runtime PRIVATE "${project_root}/third_party/vulkan-headers/include")
        message(STATUS "Vulkan renderer: enabled (${OPENKAI2_GLSLANG})")
        if(WIN32 AND openkai2_d3d12)
            file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/openkai2_gpu_dxil.h.new" "#pragma once\n${openkai2_dxil_parts}")
            file(COPY_FILE "${CMAKE_CURRENT_BINARY_DIR}/openkai2_gpu_dxil.h.new" "${CMAKE_CURRENT_BINARY_DIR}/openkai2_gpu_dxil.h" ONLY_IF_DIFFERENT)
            message(STATUS "Direct3D 12 renderer: enabled (${OPENKAI2_DXC})")
        elseif(WIN32)
            target_compile_definitions(ps2_runtime PRIVATE OPENKAI2_NO_D3D12)
            message(STATUS "Direct3D 12 renderer: disabled (spirv-cross or dxc not found)")
        endif()
    else()
        target_compile_definitions(ps2_runtime PRIVATE OPENKAI2_NO_VULKAN OPENKAI2_NO_D3D12)
        message(STATUS "Vulkan renderer: disabled (glslangValidator not found)")
    endif()
    find_path(OPENKAI2_GLFW_INCLUDE_DIR GLFW/glfw3.h HINTS
        "${raylib_SOURCE_DIR}/external/glfw/include" "${raylib_SOURCE_DIR}/src/external/glfw/include" REQUIRED)
    target_include_directories(ps2_runtime PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${OPENKAI2_GLFW_INCLUDE_DIR}")
    target_link_libraries(ps2_runtime PRIVATE ${CMAKE_DL_LIBS})
    add_executable(openkai2_display_tests
        "${project_root}/tests/display_filter_tests.cpp"
        "${project_root}/src/render/presentation_filter.cpp"
        "${project_root}/src/graphics_settings.cpp")
    target_compile_features(openkai2_display_tests PRIVATE cxx_std_17)
    target_include_directories(openkai2_display_tests PRIVATE
        "${project_root}/src" "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(openkai2_display_tests PRIVATE raylib)

    target_include_directories(ps2_runtime BEFORE PUBLIC "${overlay_dir}/include")
    target_include_directories(ps2_runtime BEFORE PRIVATE "${overlay_dir}" "${overlay_dir}/runtime")
    target_include_directories(ps2_runtime PRIVATE "${CMAKE_SOURCE_DIR}/ps2xRuntime/src/lib/Kernel/Stubs")
    target_link_libraries(ps2_runtime PRIVATE openkai2_disc)
    target_sources(ps2_runtime PRIVATE "${project_root}/src/input_bindings.cpp" "${project_root}/src/fight_screen.cpp" "${project_root}/src/fight_screen_region.cpp")
    if(UNIX AND NOT APPLE)
        target_link_libraries(ps2_runtime PRIVATE rt)
    endif()
    add_library(openkai2_thread_checks STATIC "${project_root}/src/thread_checks.cpp")
    target_sources(openkai2_thread_checks PRIVATE "${project_root}/src/save_checks.cpp"
        "${project_root}/src/host_input_checks.cpp" "${project_root}/src/frame_presenter_checks.cpp"
        "${project_root}/src/pad_checks.cpp")
    add_executable(openkai2_presenter_tests "${project_root}/tests/frame_presenter_tests.cpp"
        "${project_root}/src/frame_presenter.cpp" "${project_root}/src/frame_presenter_checks.cpp" "${project_root}/src/display_settings.cpp" "${project_root}/src/work_timings.cpp")
    target_include_directories(openkai2_presenter_tests PRIVATE "${project_root}/src")
    target_compile_features(openkai2_presenter_tests PRIVATE cxx_std_17)
    target_link_libraries(openkai2_presenter_tests PRIVATE Threads::Threads)
    add_test(NAME asynchronous_presentation COMMAND openkai2_presenter_tests)
    add_executable(openkai2_input_tests "${project_root}/tests/host_input_tests.cpp"
        "${project_root}/src/host_input_checks.cpp")
    target_include_directories(openkai2_input_tests PRIVATE "${project_root}/src")
    target_compile_features(openkai2_input_tests PRIVATE cxx_std_17)
    add_test(NAME host_input COMMAND openkai2_input_tests)
    target_include_directories(openkai2_thread_checks PUBLIC "${project_root}/src")
    target_link_libraries(openkai2_thread_checks PUBLIC ps2_runtime)
    add_executable(openkai2_thread_tests "${project_root}/tests/thread_bootstrap_tests.cpp"
        "${CMAKE_SOURCE_DIR}/ps2xRuntime/src/runner/register_functions.cpp")
    target_link_libraries(openkai2_thread_tests PRIVATE openkai2_thread_checks)
    if(MSVC)
        target_link_options(openkai2_thread_tests PRIVATE /FORCE:MULTIPLE)
    endif()
    ps2x_stage_ffmpeg_runtime_dlls(openkai2_thread_tests)
    add_test(NAME thread_bootstrap COMMAND openkai2_thread_tests)
    add_library(openkai2_callback_checks STATIC "${project_root}/src/callback_checks.cpp")
    target_include_directories(openkai2_callback_checks PUBLIC "${project_root}/src")
    target_link_libraries(openkai2_callback_checks PUBLIC ps2_runtime)
    add_executable(openkai2_callback_tests "${project_root}/tests/callback_stack_tests.cpp"
        "${CMAKE_SOURCE_DIR}/ps2xRuntime/src/runner/register_functions.cpp")
    target_link_libraries(openkai2_callback_tests PRIVATE openkai2_callback_checks)
    if(MSVC)
        target_link_options(openkai2_callback_tests PRIVATE /FORCE:MULTIPLE)
    endif()
    ps2x_stage_ffmpeg_runtime_dlls(openkai2_callback_tests)
    add_test(NAME callback_stacks COMMAND openkai2_callback_tests)
    target_sources(ps2_runtime PRIVATE "${project_root}/src/startup_diagnostics.cpp"
        "${project_root}/src/guest_timing.cpp"
        "${project_root}/src/raster_workers.cpp"
        "${project_root}/src/frame_presenter.cpp" "${project_root}/src/display_settings.cpp")
    target_include_directories(ps2_runtime PRIVATE "${project_root}/src"
        "${CMAKE_SOURCE_DIR}/ps2xRuntime/src/lib")
    add_executable(openkai2_guest_timing_tests "${project_root}/tests/guest_timing_tests.cpp"
        "${project_root}/src/guest_timing.cpp")
    target_include_directories(openkai2_guest_timing_tests PRIVATE "${project_root}/src")
    target_compile_features(openkai2_guest_timing_tests PRIVATE cxx_std_17)
    target_link_libraries(openkai2_guest_timing_tests PRIVATE Threads::Threads)
    add_test(NAME guest_timing COMMAND openkai2_guest_timing_tests)
    add_library(openkai2_startup_checks STATIC "${project_root}/src/startup_checks.cpp")
    target_include_directories(openkai2_startup_checks PUBLIC "${project_root}/src")
    target_link_libraries(openkai2_startup_checks PUBLIC ps2_runtime)
    add_executable(openkai2_startup_tests "${project_root}/tests/startup_diagnostics_tests.cpp"
        "${CMAKE_SOURCE_DIR}/ps2xRuntime/src/runner/register_functions.cpp")
    target_link_libraries(openkai2_startup_tests PRIVATE openkai2_startup_checks)
    if(MSVC)
        target_link_options(openkai2_startup_tests PRIVATE /FORCE:MULTIPLE)
    endif()
    ps2x_stage_ffmpeg_runtime_dlls(openkai2_startup_tests)
    add_test(NAME startup_diagnostics COMMAND openkai2_startup_tests)
    add_library(openkai2_graphics_checks STATIC "${project_root}/src/gif_vertex_checks.cpp" "${project_root}/src/graphics_checks.cpp" "${project_root}/src/raster_shading_checks.cpp")
    target_include_directories(openkai2_graphics_checks PUBLIC "${project_root}/src")
    target_include_directories(openkai2_graphics_checks BEFORE PRIVATE "${overlay_dir}/include")
    target_link_libraries(openkai2_graphics_checks PUBLIC ps2_runtime)
    add_executable(openkai2_graphics_tests "${project_root}/tests/graphics_presentation_tests.cpp")
    target_link_libraries(openkai2_graphics_tests PRIVATE openkai2_graphics_checks)
    ps2x_stage_ffmpeg_runtime_dlls(openkai2_graphics_tests)
    add_test(NAME interlaced_presentation COMMAND openkai2_graphics_tests)
    add_library(openkai2_gpu_checks STATIC "${project_root}/src/render/gpu_checks.cpp")
    target_include_directories(openkai2_gpu_checks PUBLIC "${project_root}/src")
    target_link_libraries(openkai2_gpu_checks PUBLIC ps2_runtime openkai2_vector_checks)
    add_executable(openkai2_gpu_tests "${project_root}/tests/gpu_renderer_tests.cpp"
        "${CMAKE_SOURCE_DIR}/ps2xRuntime/src/runner/register_functions.cpp")
    target_link_libraries(openkai2_gpu_tests PRIVATE openkai2_gpu_checks)
    ps2x_stage_ffmpeg_runtime_dlls(openkai2_gpu_tests)
    add_executable(openkai2_gpu_bench EXCLUDE_FROM_ALL "${project_root}/tools/benchmarks/gpu_raster.cpp"
        "${CMAKE_SOURCE_DIR}/ps2xRuntime/src/runner/register_functions.cpp")
    target_link_libraries(openkai2_gpu_bench PRIVATE openkai2_gpu_checks)
    ps2x_stage_ffmpeg_runtime_dlls(openkai2_gpu_bench)
    foreach(gpu_tool openkai2_gpu_tests openkai2_gpu_bench)
        if(MSVC)
            target_link_options(${gpu_tool} PRIVATE /STACK:8388608 /FORCE:MULTIPLE)
        elseif(MINGW)
            target_link_options(${gpu_tool} PRIVATE "-Wl,--stack,8388608")
        endif()
    endforeach()
    add_test(NAME gpu_renderer COMMAND openkai2_gpu_tests)
    set_tests_properties(gpu_renderer PROPERTIES SKIP_RETURN_CODE 77
        ENVIRONMENT "MESA_SHADER_CACHE_DIR=${CMAKE_CURRENT_BINARY_DIR}/gpu-shader-cache;LIBGL_ALWAYS_SOFTWARE=1")

    add_executable(openkai2_vector_tests "${project_root}/tests/vector_pipeline_tests.cpp"
        "${CMAKE_SOURCE_DIR}/ps2xTest/src/ps2_vu1_tests.cpp"
        "${CMAKE_SOURCE_DIR}/ps2xRuntime/src/runner/register_functions.cpp")
    target_include_directories(openkai2_vector_tests PRIVATE "${CMAKE_SOURCE_DIR}/ps2xTest/include")
    target_link_libraries(openkai2_vector_tests PRIVATE openkai2_vector_checks)
    if(MSVC)
        target_link_options(openkai2_vector_tests PRIVATE /STACK:8388608 /FORCE:MULTIPLE)
    elseif(MINGW)
        target_link_options(openkai2_vector_tests PRIVATE "-Wl,--stack,8388608")
    endif()
    ps2x_stage_ffmpeg_runtime_dlls(openkai2_vector_tests)
    add_test(NAME vector_pipelines COMMAND openkai2_vector_tests)
    # These snapshots intentionally preserve the original interpreter's pipeline
    # cycle accounting. The PCSX2 backend has separate ISA and geometry checks.
    set_tests_properties(vector_pipelines PROPERTIES ENVIRONMENT "OPENKAI2_VECTOR_BACKEND=legacy")
    add_library(openkai2_vector_backend_checks STATIC "${project_root}/src/vector/backend_checks.cpp")
    target_compile_features(openkai2_vector_backend_checks PRIVATE cxx_std_20)
    target_include_directories(openkai2_vector_backend_checks PRIVATE "${project_root}/src" "${overlay_dir}/include")
    target_link_libraries(openkai2_vector_backend_checks PUBLIC openkai2_vector_core)
    target_link_libraries(ps2EntryRunner PRIVATE openkai2_vector_backend_checks)
    add_executable(openkai2_vector_backend_tests "${project_root}/tests/vector_backend_tests.cpp")
    target_compile_features(openkai2_vector_backend_tests PRIVATE cxx_std_20)
    target_include_directories(openkai2_vector_backend_tests PRIVATE "${project_root}/src" "${overlay_dir}/include")
    target_link_libraries(openkai2_vector_backend_tests PRIVATE openkai2_vector_backend_checks)
    add_test(NAME vector_native_backend COMMAND openkai2_vector_backend_tests)
    add_executable(openkai2_vu_native_tests "${project_root}/tests/vu_native_tests.cpp")
    target_compile_features(openkai2_vu_native_tests PRIVATE cxx_std_20)
    target_include_directories(openkai2_vu_native_tests PRIVATE "${project_root}/src" "${overlay_dir}/include"
        "${CMAKE_BINARY_DIR}/openkai2-vu-native")
    target_link_libraries(openkai2_vu_native_tests PRIVATE openkai2_vector_backend_checks)
    add_test(NAME vu_native_programs COMMAND openkai2_vu_native_tests)
    add_library(openkai2_vector_checks STATIC "${project_root}/src/vector_checks.cpp" "${project_root}/src/vector_pipeline_checks.cpp" "${project_root}/src/vector_transfer_checks.cpp" "${project_root}/src/vector_runtime_checks.cpp" "${project_root}/src/vector_hotpath_checks.cpp")
    target_include_directories(openkai2_vector_checks PUBLIC "${project_root}/src")
    target_link_libraries(openkai2_vector_checks PUBLIC ps2_runtime)
    add_executable(openkai2_vector_bench EXCLUDE_FROM_ALL "${project_root}/tools/benchmarks/vector_execution.cpp"
        "${CMAKE_SOURCE_DIR}/ps2xRuntime/src/runner/register_functions.cpp")
    target_link_libraries(openkai2_vector_bench PRIVATE openkai2_vector_checks)
    if(MSVC)
        target_link_options(openkai2_vector_bench PRIVATE /STACK:8388608 /FORCE:MULTIPLE)
    elseif(MINGW)
        target_link_options(openkai2_vector_bench PRIVATE "-Wl,--stack,8388608")
    endif()
    ps2x_stage_ffmpeg_runtime_dlls(openkai2_vector_bench)
    add_executable(openkai2_shading_bench EXCLUDE_FROM_ALL "${project_root}/tools/benchmarks/raster_shading.cpp")
    target_link_libraries(openkai2_shading_bench PRIVATE openkai2_graphics_checks)
    ps2x_stage_ffmpeg_runtime_dlls(openkai2_shading_bench)
    add_executable(openkai2_submission_bench EXCLUDE_FROM_ALL "${project_root}/tools/benchmarks/draw_submission.cpp")
    target_include_directories(openkai2_submission_bench PRIVATE "${project_root}/src")
    target_link_libraries(openkai2_submission_bench PRIVATE ps2_runtime)
    ps2x_stage_ffmpeg_runtime_dlls(openkai2_submission_bench)
    add_executable(openkai2_depth_bench EXCLUDE_FROM_ALL "${project_root}/tools/benchmarks/depth_raster.cpp")
    target_include_directories(openkai2_depth_bench PRIVATE "${project_root}/src")
    target_link_libraries(openkai2_depth_bench PRIVATE ps2_runtime)
    ps2x_stage_ffmpeg_runtime_dlls(openkai2_depth_bench)
    add_executable(openkai2_tested_pixels_bench EXCLUDE_FROM_ALL "${project_root}/tools/benchmarks/tested_pixels.cpp")
    target_include_directories(openkai2_tested_pixels_bench PRIVATE "${project_root}/src")
    target_link_libraries(openkai2_tested_pixels_bench PRIVATE ps2_runtime)
    ps2x_stage_ffmpeg_runtime_dlls(openkai2_tested_pixels_bench)
    add_executable(openkai2_texture_cache_bench EXCLUDE_FROM_ALL "${project_root}/tools/benchmarks/texture_cache.cpp")
    target_include_directories(openkai2_texture_cache_bench PRIVATE "${project_root}/src")
    target_link_libraries(openkai2_texture_cache_bench PRIVATE ps2_runtime)
    ps2x_stage_ffmpeg_runtime_dlls(openkai2_texture_cache_bench)
    add_executable(openkai2_palette_bench EXCLUDE_FROM_ALL "${project_root}/tools/benchmarks/palette_raster.cpp")
    target_include_directories(openkai2_palette_bench PRIVATE "${project_root}/src")
    target_link_libraries(openkai2_palette_bench PRIVATE ps2_runtime)
    ps2x_stage_ffmpeg_runtime_dlls(openkai2_palette_bench)
    add_library(openkai2_dma_checks STATIC "${project_root}/src/dma_checks.cpp")
    target_include_directories(openkai2_dma_checks PUBLIC "${project_root}/src")
    target_link_libraries(openkai2_dma_checks PUBLIC ps2_runtime)
    add_executable(openkai2_dma_tests "${project_root}/tests/dma_receive_tests.cpp"
        "${CMAKE_SOURCE_DIR}/ps2xRuntime/src/runner/register_functions.cpp")
    target_link_libraries(openkai2_dma_tests PRIVATE openkai2_dma_checks)
    if(MSVC)
        target_link_options(openkai2_dma_tests PRIVATE /FORCE:MULTIPLE)
    endif()
    ps2x_stage_ffmpeg_runtime_dlls(openkai2_dma_tests)
    add_test(NAME scratchpad_dma_receive COMMAND openkai2_dma_tests)
    target_link_libraries(ps2EntryRunner PRIVATE openkai2_disc openkai2_guest_checks)
    target_link_libraries(ps2EntryRunner PRIVATE openkai2_dma_checks)
    target_link_libraries(ps2EntryRunner PRIVATE openkai2_startup_checks)
    target_link_libraries(ps2EntryRunner PRIVATE openkai2_graphics_checks)
    target_link_libraries(ps2EntryRunner PRIVATE openkai2_callback_checks openkai2_thread_checks)
    if(WIN32)
        target_link_libraries(ps2EntryRunner PRIVATE comdlg32)
        if(MSVC)
            target_link_options(ps2EntryRunner PRIVATE /STACK:8388608)
        else()
            target_link_options(ps2EntryRunner PRIVATE "-Wl,--stack,8388608")
        endif()
    endif()
    target_link_libraries(ps2EntryRunner PRIVATE openkai2_vector_checks openkai2_gpu_checks)
    if(openkai2_game STREQUAL "budokai2")
        target_sources(ps2EntryRunner PRIVATE ${generated_sources} "${project_root}/src/main.cpp" "${project_root}/src/speedrun_overlay.cpp" "${project_root}/src/machine_state.cpp" "${project_root}/src/netplay_game.cpp"
            "${project_root}/src/fight_link.cpp" "${project_root}/src/fight_bridge.cpp" "${project_root}/src/fight_bridge_rules.cpp" "${project_root}/src/fight_bridge_window.cpp" "${project_root}/src/story_host.cpp" "${project_root}/src/story_host_rules.cpp" "${project_root}/src/runtime_checks.cpp" "${project_root}/src/content_unlock_checks.cpp" "${project_root}/src/ee_branch_checks.cpp" "${project_root}/src/stream_checks.cpp"
            "${project_root}/src/sound_transfer_checks.cpp" "${project_root}/src/asset_checks.cpp"
            "${project_root}/src/draw_setup_checks.cpp" "${project_root}/src/battle_command_checks.cpp" "${project_root}/src/battle_update_checks.cpp" "${project_root}/src/fight_state_checks.cpp" "${project_root}/src/attack_effect_checks.cpp" "${project_root}/src/impact_effect_checks.cpp" "${project_root}/src/actor_command_checks.cpp" "${project_root}/src/pause_menu_checks.cpp" "${project_root}/src/select_screen_checks.cpp" "${project_root}/src/story_checks.cpp" "${project_root}/src/animation_checks.cpp" "${project_root}/src/aura_checks.cpp" "${project_root}/src/fade_checks.cpp" "${project_root}/src/movie_checks.cpp" "${project_root}/src/mpeg_checks.cpp"
            "${project_root}/src/mpeg_decode_checks.cpp")
        # Keep the newly exposed IPU sync routine separate so adding its source
        # preserves the existing translation batches during incremental builds.
        set_source_files_properties("${generated_dir}/entry_109390_0x1093f8.cpp"
            TARGET_DIRECTORY ps2EntryRunner PROPERTIES SKIP_UNITY_BUILD_INCLUSION TRUE)
        set_source_files_properties("${project_root}/src/main.cpp" "${project_root}/src/speedrun_overlay.cpp" "${project_root}/src/machine_state.cpp" "${project_root}/src/netplay_game.cpp" "${project_root}/src/fight_link.cpp" "${project_root}/src/fight_bridge.cpp" "${project_root}/src/fight_bridge_rules.cpp" "${project_root}/src/fight_bridge_window.cpp" "${project_root}/src/story_host.cpp" "${project_root}/src/story_host_rules.cpp" "${project_root}/src/runtime_checks.cpp" "${project_root}/src/content_unlock_checks.cpp" "${project_root}/src/ee_branch_checks.cpp"
            "${project_root}/src/stream_checks.cpp" "${project_root}/src/sound_transfer_checks.cpp" "${project_root}/src/asset_checks.cpp"
            "${project_root}/src/draw_setup_checks.cpp" "${project_root}/src/battle_command_checks.cpp" "${project_root}/src/battle_update_checks.cpp" "${project_root}/src/fight_state_checks.cpp" "${project_root}/src/attack_effect_checks.cpp" "${project_root}/src/impact_effect_checks.cpp" "${project_root}/src/actor_command_checks.cpp" "${project_root}/src/pause_menu_checks.cpp" "${project_root}/src/select_screen_checks.cpp" "${project_root}/src/story_checks.cpp" "${project_root}/src/animation_checks.cpp" "${project_root}/src/aura_checks.cpp" "${project_root}/src/fade_checks.cpp" "${project_root}/src/movie_checks.cpp" "${project_root}/src/mpeg_checks.cpp"
            "${project_root}/src/mpeg_decode_checks.cpp"
            TARGET_DIRECTORY ps2EntryRunner PROPERTIES SKIP_UNITY_BUILD_INCLUSION TRUE)
        set_property(SOURCE "${project_root}/src/runtime_checks.cpp" "${project_root}/src/content_unlock_checks.cpp" "${project_root}/src/ee_branch_checks.cpp" "${project_root}/src/stream_checks.cpp" "${project_root}/src/asset_checks.cpp"
            "${project_root}/src/draw_setup_checks.cpp" "${project_root}/src/battle_command_checks.cpp" "${project_root}/src/battle_update_checks.cpp" "${project_root}/src/fight_state_checks.cpp" "${project_root}/src/attack_effect_checks.cpp" "${project_root}/src/impact_effect_checks.cpp" "${project_root}/src/actor_command_checks.cpp" "${project_root}/src/pause_menu_checks.cpp" "${project_root}/src/select_screen_checks.cpp" "${project_root}/src/story_checks.cpp" "${project_root}/src/animation_checks.cpp" "${project_root}/src/aura_checks.cpp" "${project_root}/src/fade_checks.cpp" "${project_root}/src/movie_checks.cpp"
            TARGET_DIRECTORY ps2EntryRunner APPEND PROPERTY
            INCLUDE_DIRECTORIES "${CMAKE_BINARY_DIR}")
    else()
        target_sources(ps2EntryRunner PRIVATE ${generated_sources} "${project_root}/src/${openkai2_game}_main.cpp"
            "${project_root}/src/companion_game.cpp" "${project_root}/src/ed25519.cpp" "${project_root}/src/machine_state.cpp" "${project_root}/src/fight_link.cpp" "${project_root}/src/story_host_rules.cpp")
        set_source_files_properties("${project_root}/src/${openkai2_game}_main.cpp" "${project_root}/src/companion_game.cpp" "${project_root}/src/ed25519.cpp" "${project_root}/src/machine_state.cpp" "${project_root}/src/fight_link.cpp" "${project_root}/src/story_host_rules.cpp"
            TARGET_DIRECTORY ps2EntryRunner
            PROPERTIES SKIP_UNITY_BUILD_INCLUSION TRUE)
        if(openkai2_game STREQUAL "budokai1")
            target_sources(ps2EntryRunner PRIVATE "${project_root}/src/fight_bridge.cpp" "${project_root}/src/fight_bridge_rules.cpp" "${project_root}/src/fight_bridge_window.cpp")
            set_source_files_properties("${project_root}/src/fight_bridge.cpp" "${project_root}/src/fight_bridge_rules.cpp" "${project_root}/src/fight_bridge_window.cpp"
                TARGET_DIRECTORY ps2EntryRunner PROPERTIES SKIP_UNITY_BUILD_INCLUSION TRUE)
        endif()
    endif()
    target_sources(ps2EntryRunner PRIVATE "${project_root}/src/screenshot_folder.cpp" "${project_root}/src/clip_recorder.cpp" "${project_root}/src/replay_camera.cpp")
    set_source_files_properties("${project_root}/src/screenshot_folder.cpp" "${project_root}/src/clip_recorder.cpp" "${project_root}/src/replay_camera.cpp" TARGET_DIRECTORY ps2EntryRunner
        PROPERTIES SKIP_UNITY_BUILD_INCLUSION TRUE)
    if(WIN32)
        target_link_libraries(ps2EntryRunner PRIVATE shell32 ole32)
    endif()
    if(NOT WIN32)
        if(openkai2_game STREQUAL "budokai2")
            target_sources(ps2EntryRunner PRIVATE "${project_root}/src/ed25519.cpp")
            set_source_files_properties("${project_root}/src/ed25519.cpp" TARGET_DIRECTORY ps2EntryRunner PROPERTIES SKIP_UNITY_BUILD_INCLUSION TRUE)
        endif()
        target_sources(ps2EntryRunner PRIVATE "${project_root}/src/netplay.cpp" "${project_root}/src/room.cpp" "${project_root}/src/relay.cpp"
            "${project_root}/src/net_socket.cpp" "${project_root}/src/mqtt.cpp" "${project_root}/src/online.cpp" "${project_root}/src/nat.cpp"
            "${project_root}/src/dev_identity.cpp" "${project_root}/src/private_messages.cpp" "${project_root}/third_party/monocypher/monocypher.c")
        set_source_files_properties("${project_root}/third_party/monocypher/monocypher.c" TARGET_DIRECTORY ps2EntryRunner
            PROPERTIES SKIP_PRECOMPILE_HEADERS TRUE SKIP_UNITY_BUILD_INCLUSION TRUE)
    endif()
    target_sources(ps2EntryRunner PRIVATE "${project_root}/src/host_session.cpp" "${project_root}/src/high_frame_rate.cpp")
    set_source_files_properties("${project_root}/src/host_session.cpp" "${project_root}/src/high_frame_rate.cpp" TARGET_DIRECTORY ps2EntryRunner
        PROPERTIES SKIP_UNITY_BUILD_INCLUSION TRUE)
    target_include_directories(ps2EntryRunner BEFORE PRIVATE
        "${overlay_dir}/include"
        "${generated_dir}")
    # Optimize translated game code in development packages as well as release
    # builds. Keep the oversized translation separate to bound compiler
    # memory use; ordinary game and SDK routines retain full optimization.
    if(openkai2_game STREQUAL "budokai2")
        set(large_translation "${generated_dir}/sub_002C2824_0x2c2824.cpp")
        set(large_translation_level "-O0")
    elseif(openkai2_game STREQUAL "budokai1")
        set(large_translation "${generated_dir}/sub_00275830_0x275830.cpp" "${generated_dir}/sub_002C2824_0x2c2824.cpp")
        set(large_translation_level "-O1")
        if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
            set(large_translation_level "-O0")
        endif()
    else()
        set(large_translation "${generated_dir}/sub_00310900_0x310900.cpp" "${generated_dir}/sub_00383038_0x383038.cpp"
            "${generated_dir}/sub_00400480_0x400480.cpp" "${generated_dir}/sub_003ED520_0x3ed520.cpp"
            "${generated_dir}/sub_0044009C_0x44009c.cpp")
        set(large_translation_level "-O1")
        if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
            set(large_translation_level "-O0")
        endif()
    endif()
    if(MSVC)
        target_compile_options(ps2EntryRunner PRIVATE /O2 /bigobj)
        if(large_translation)
            set_source_files_properties(${large_translation} TARGET_DIRECTORY ps2EntryRunner
                PROPERTIES COMPILE_OPTIONS /Od SKIP_UNITY_BUILD_INCLUSION TRUE)
        endif()
    else()
        target_compile_options(ps2EntryRunner PRIVATE -O2 -g0 -fno-strict-aliasing -fwrapv)
        set(portability_header "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/gcc-portability.h")
        if(large_translation)
            set_source_files_properties(${large_translation} TARGET_DIRECTORY ps2EntryRunner
                PROPERTIES COMPILE_OPTIONS "${large_translation_level};-include;${portability_header}"
                SKIP_UNITY_BUILD_INCLUSION TRUE SKIP_PRECOMPILE_HEADERS TRUE)
        endif()
        if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND openkai2_game STREQUAL "budokai2")
            # This generated dispatch also takes substantially longer with Clang's optimized Windows build.
            set_source_files_properties("${generated_dir}/sub_0033E030_0x33e030.cpp"
                TARGET_DIRECTORY ps2EntryRunner
                PROPERTIES COMPILE_OPTIONS "-O1;-include;${portability_header}"
                SKIP_UNITY_BUILD_INCLUSION TRUE SKIP_PRECOMPILE_HEADERS TRUE)
        endif()
        if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND openkai2_game STREQUAL "budokai1")
            set_source_files_properties("${generated_dir}/sub_00314520_0x314520.cpp"
                "${generated_dir}/sub_00337230_0x337230.cpp" "${generated_dir}/sub_00354A40_0x354a40.cpp"
                "${generated_dir}/sub_00350050_0x350050.cpp" "${generated_dir}/sub_00331E60_0x331e60.cpp"
                "${generated_dir}/sub_0034AD90_0x34ad90.cpp"
                TARGET_DIRECTORY ps2EntryRunner
                PROPERTIES COMPILE_OPTIONS "-O1;-include;${portability_header}"
                SKIP_UNITY_BUILD_INCLUSION TRUE SKIP_PRECOMPILE_HEADERS TRUE)
        endif()
    endif()
    file(GLOB_RECURSE runtime_public_headers CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/ps2xRuntime/include/*")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${runtime_public_headers})
    get_target_property(runner_pch ps2EntryRunner PRECOMPILE_HEADERS)
    if(NOT runner_pch)
        set(runner_pch "")
    endif()
    # Upstream precompiled headers use absolute paths. Include-directory
    # precedence alone cannot redirect them to the reviewed public headers.
    string(REPLACE "${CMAKE_SOURCE_DIR}/ps2xRuntime/include/" "${overlay_dir}/include/"
        runner_pch "${runner_pch}")
    set_property(TARGET ps2EntryRunner PROPERTY PRECOMPILE_HEADERS
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/gcc-portability.h;${runner_pch}")
    list(LENGTH generated_sources generated_count)
    message(STATUS "Attached ${generated_count} generated ${openkai2_game} sources")
    add_executable(openkai2_cdvd_tests "${project_root}/tests/cdvd_iso_tests.cpp"
        "${CMAKE_SOURCE_DIR}/ps2xRuntime/src/runner/register_functions.cpp")
    target_include_directories(openkai2_cdvd_tests PRIVATE "${overlay_dir}" "${CMAKE_SOURCE_DIR}/ps2xIOP/src")
    target_compile_definitions(openkai2_cdvd_tests PRIVATE OPENKAI2_SPU2_PCM=1)
    target_link_libraries(openkai2_cdvd_tests PRIVATE ps2_runtime openkai2_disc)
    if(MSVC)
        target_link_options(openkai2_cdvd_tests PRIVATE /FORCE:MULTIPLE)
    endif()
    ps2x_stage_ffmpeg_runtime_dlls(openkai2_cdvd_tests)
    add_test(NAME cdvd_iso_layout COMMAND openkai2_cdvd_tests)
    add_executable(openkai2_fpu_tests "${project_root}/tests/fpu_conversion_tests.cpp")
    target_include_directories(openkai2_fpu_tests BEFORE PRIVATE "${overlay_dir}/include")
    target_link_libraries(openkai2_fpu_tests PRIVATE ps2_runtime)
    add_test(NAME fpu_conversion COMMAND openkai2_fpu_tests)
    add_executable(openkai2_soft_double_tests "${project_root}/tests/soft_double_tests.cpp"
        "${CMAKE_SOURCE_DIR}/ps2xRuntime/src/runner/register_functions.cpp")
    target_link_libraries(openkai2_soft_double_tests PRIVATE ps2_runtime)
    if(MSVC)
        target_link_options(openkai2_soft_double_tests PRIVATE /FORCE:MULTIPLE)
    endif()
    add_test(NAME soft_double_math COMMAND openkai2_soft_double_tests)
    add_executable(openkai2_guest_varargs_tests "${project_root}/tests/guest_varargs_tests.cpp"
        "${CMAKE_SOURCE_DIR}/ps2xRuntime/src/runner/register_functions.cpp")
    target_link_libraries(openkai2_guest_varargs_tests PRIVATE ps2_runtime)
    if(MSVC)
        target_link_options(openkai2_guest_varargs_tests PRIVATE /FORCE:MULTIPLE)
    endif()
    add_test(NAME guest_varargs COMMAND openkai2_guest_varargs_tests)
    if(OPENKAI2_RUNTIME_TESTS_ONLY)
        add_test(NAME launcher_help COMMAND ps2EntryRunner --help)
        set_tests_properties(launcher_help PROPERTIES
            PASS_REGULAR_EXPRESSION "The original game ISO is required")
    endif()
    # Dependency files cannot detect a newly shadowing header in an existing
    # include directory. Invalidate cached objects whenever the public header
    # surface changes, including additions and precompiled-header redirects.
    file(GLOB_RECURSE mirrored_headers "${overlay_dir}/include/*")
    set(header_fingerprints "")
    foreach(header IN LISTS mirrored_headers)
        file(SHA256 "${header}" fingerprint)
        file(RELATIVE_PATH relative "${overlay_dir}/include" "${header}")
        string(APPEND header_fingerprints "${relative}:${fingerprint}\n")
    endforeach()
    string(SHA256 runtime_header_signature "${header_fingerprints}")
    target_compile_definitions(ps2_runtime PUBLIC
        OPENKAI2_RUNTIME_HEADER_SIGNATURE="${runtime_header_signature}")
    # Direct include paths on consumers can precede transitive PUBLIC paths.
    # Mirror all public headers and consistently prefer them on every check.
    get_property(project_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    foreach(target IN LISTS project_targets)
        if(target MATCHES "^openkai2_")
            target_include_directories(${target} BEFORE PRIVATE "${overlay_dir}/include")
            target_compile_definitions(${target} PRIVATE
                OPENKAI2_RUNTIME_HEADER_SIGNATURE="${runtime_header_signature}")
        endif()
    endforeach()

endfunction()
cmake_language(DEFER CALL openkai2_attach_generated_sources)
