# SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
# SPDX-License-Identifier: GPL-3.0-or-later

# SPDX-License-Identifier: GPL-2.0-or-later

add_executable(tests
    video_core/vulkan_overlay_filter.cpp
    video_core/unswizzle_workers.cpp
    video_core/block_linear_swizzle.cpp
    video_core/instance_fold.cpp
    video_core/nx2_grid_taint.cpp
    video_core/nx2_list_dispatch.cpp
    video_core/nx2_list_draw.cpp
    video_core/aftermath_dump.cpp
    video_core/gpu_timestamp.cpp
    core/ng_word.cpp
    core/bcat_suspend_delivery.cpp
    core/nx2_streamplay.cpp
    core/nx2_video_ready.cpp
    core/kernel_finish_termination.cpp
    core/nx2_thread_stats.cpp
    core/nx2_debug_server.cpp
    core/nx2_present_pacer.cpp
    common/dkb_cpu_trace.cpp
    common/dkb_frame_trace.cpp
    audio_core/nx2_sysmix.cpp
    audio_core/nx2_input_service.cpp
    audio_core/audio_in.cpp
    audio_core/mix_buffer_index.cpp
    audio_core/sysmix_sink.cpp
    audio_core/sysmix_test_context.h
    video_core/ampere_starfox_test10.cpp
    video_core/ampere_yoshi_title.cpp
    video_core/ampere_yoshi_compute.cpp
    video_core/texture_rect_descriptor.cpp
    video_core/join_whole_copy.cpp
    audio_core/batch_decoder.cpp
    audio_core/microphone.cpp
    audio_core/hardware_audio_codec.cpp
    core/gpu_dirty_memory.cpp
    core/memory_acquire.cpp
    core/builtin_patches.cpp
    core/guest_service_stop.cpp
    core/system_test_context.h
    video_core/ampere_branch_modifiers.cpp
    video_core/ampere_fast_fusion_logged.cpp
    video_core/fast_fusion_surface_store.cpp
    video_core/fast_fusion_byte_store.cpp
    video_core/vk_byte_addressed_shadow.cpp
    video_core/canonical_native_key.cpp
    video_core/nx2_predict.cpp
    video_core/padded_targets.cpp
    video_core/global_memory_coherence.cpp
    video_core/storage_buffer_pointer_tracking.cpp
    video_core/storage_write_extent.cpp
    video_core/storage_buffer_control_flow.cpp
    video_core/storage_buffer_shared_tracking.cpp
    core/nup_validation.cpp
    core/nx_archive.cpp
    frontend_common/nx_archive.cpp
    ../frontend_common/nx_archive.cpp
    input_common/calibration_lifetime.cpp
    input_common/tas_input.cpp
    video_core/ampere_logged_numeric.cpp
    video_core/ampere_logged_textures.cpp
    video_core/oot_visual_workaround.cpp
    video_core/native_texture_header_index.cpp
    video_core/texture_handles.cpp
    video_core/ampere_selevet_modes.cpp
    video_core/ampere_selevet_spills.cpp
    video_core/blit_dither.cpp
    video_core/maxwell_numeric.cpp
    video_core/maxwell_permute_lod.cpp
    video_core/submission_policy.cpp
    video_core/framebuffer_clear_layers.cpp
    video_core/framebuffer_limits.cpp
    video_core/attachment_pools.cpp
    video_core/unbacked_fallback.cpp
    video_core/host_memory_limit.cpp
    video_core/fire_emblem_upscale.cpp
    video_core/dlss_contract.cpp
    video_core/dlss_mode.cpp
    video_core/ampere_fast_fusion.cpp
    video_core/ampere_async_copy.cpp
    video_core/ampere_trap_guards.cpp
    video_core/async_draw_policy.cpp
    video_core/async_shader_emission.cpp
    video_core/pipeline_build.cpp
    video_core/oot_network.cpp
    video_core/page_filter.cpp
    video_core/pipeline_cache_policy.cpp
    video_core/spirv_storage_alignment.cpp
    video_core/query_flush_race.cpp
    video_core/front_sleep.cpp
    video_core/pending_target.cpp
    video_core/nx2_mapping_trim.cpp
    video_core/pipeline_optimization.cpp
    video_core/spirv_atomic_retry.cpp
    video_core/spirv_fragment_shuffle.cpp
    video_core/mesh_fallback.cpp
    video_core/mesh_list_pass.cpp
    video_core/multi_range_refresh.cpp
    video_core/command_fetch_order.cpp
    video_core/async_report_wait.cpp
    video_core/command_snapshot_suspensions.cpp
    video_core/pending_maps.cpp
    video_core/maxwell_fast_method.cpp
    video_core/split_write_tracker.cpp
    video_core/fragment_barrier.cpp
    video_core/pass_prelude.cpp
    video_core/pass_times.cpp
    video_core/unmapped_writer.cpp
    hid_core/sensor_info.cpp
    common/paged_scalar.cpp
    common/queue_lifetime.cpp
    common/queue_timed_wait.cpp
    common/range_set_move.cpp
    common/range_set_subtract.cpp
    video_core/uniform_cache_history.cpp
    video_core/x8d24_conversion.cpp
    video_core/vk_scale_draw.cpp
    video_core/vulkan_rescale_depth_stencil.cpp
    video_core/vulkan_depth_stencil_download.cpp
    video_core/ampere_ported_half_compare.cpp
    video_core/ampere_geometry_capture.cpp
    video_core/ampere_geometry_exit.cpp
    video_core/ampere_geometry_lowering.cpp
    video_core/ampere_ported_conversions.cpp
    video_core/ampere_ported_uniform_vote.cpp
    video_core/ampere_ported_textures.cpp
    video_core/ampere_tennis_i2f.cpp
    video_core/ampere_tennis_tessellation.cpp
    video_core/pipeline_cache_files.cpp
    video_core/evicted_pointer_slots.cpp
    video_core/vk_depth_stencil_transfer.cpp
    video_core/vk_depth_reinterpret.cpp
    video_core/shader_object_pool.cpp
    video_core/storage_binding_capacity.cpp
    video_core/native_indirect_reset.cpp
    video_core/native_qmd.cpp
    video_core/gpu_command_safety.cpp
    video_core/syncpoint_actions.cpp
    video_core/nx2_video_render.cpp
    video_core/ampere_matrix.cpp
    video_core/spirv_software_matrix.cpp
    video_core/spirv_builtin_capabilities.cpp
    video_core/spirv_nan_safe_min_max.cpp
    video_core/spirv_scalar_constants.cpp
    video_core/ssa_fixed_variables.cpp
    video_core/virtual_range_cache.cpp
    video_core/ocarina_known_depths.cpp
    video_core/ocarina_upscale.cpp
    video_core/fsr4_support.cpp
    common/bit_field.cpp
    common/bit_util.cpp
    common/cityhash.cpp
    common/container_hash.cpp
    common/data_directories.cpp
    common/event.cpp
    common/fibers.cpp
    common/frizti_settings.cpp
    common/game_presets.cpp
    common/host_memory.cpp
    common/multi_level_page_table.cpp
    common/page_table.cpp
    common/param_package.cpp
    common/poll_window.cpp
    common/range_map.cpp
    common/ring_buffer.cpp
    common/scratch_buffer.cpp
    common/slot_vector.cpp
    common/sparse_large_vector.cpp
    common/thread_boost.cpp
    common/thread_pinning.cpp
    common/undefined_fix.cpp
    common/unique_function.cpp
    common/zstd_compression.cpp
    core/core_timing.cpp
    core/device_memory_trim.cpp
    core/thread_startup_policy.cpp
    core/nup_writer.cpp
    core/nup_metadata.cpp
    core/nx2_image_layout.cpp
    core/nx2_video_input_queue.cpp
    core/ldn.cpp
    core/internal_network/socket_proxy.cpp
    core/priority_queue.cpp
    core/internal_network/network.cpp
    video_core/memory_tracker.cpp
    video_core/invalidation_accumulator.cpp
    video_core/memory_manager_runs.cpp
    video_core/nx2_perf_draw_binds.cpp
    video_core/nx2_perf_texture_writes.cpp
    video_core/h264_packet.cpp
    video_core/nx2_gpu_mapping.cpp
    video_core/semaphore_waiters.cpp
    video_core/vertex_repack.cpp
    video_core/ampere_lowering.cpp
    video_core/ampere_geometry.cpp
    video_core/ampere_i2f.cpp
    video_core/ampere_returns.cpp
    video_core/ampere_guarded_ulea.cpp
    video_core/ampere_compute_lowering.cpp
    video_core/ampere_uniform_immediate_shift.cpp
    video_core/ampere_bindless_surfaces.cpp
    video_core/native_macro_fifo.cpp
    video_core/uniform_stream_reuse.cpp
    video_core/usage_tracker.cpp
    video_core/shader_invalidation.cpp
    video_core/descriptor_table.cpp
    video_core/draw_template.cpp
    video_core/descriptor_payload_growth.cpp
    video_core/global_address_tracking.cpp
    video_core/nvn_storage_descriptor.cpp
    video_core/ampere_f2i.cpp
    video_core/ampere_ldc.cpp
    video_core/ampere_vote.cpp
    video_core/shader_attributes.cpp
    video_core/indirect_reset.cpp
    video_core/present_recovery.cpp
    input_common/calibration_configuration_job.cpp
    hid_core/capture_button.cpp
    hid_core/emulated_controller_config.cpp
    hid_core/emulated_controller_devices.cpp
    hid_core/emulated_controller_overlay.cpp
    hid_core/gesture_sampling.cpp
    hid_core/jcms.cpp
    hid_core/joycon2_pair.cpp
    hid_core/joycon2_single.cpp
    hid_core/joycon2link_reconnect_replay.cpp
    hid_core/nmouse.cpp
    hid_core/npad_assignment.cpp
    hid_core/npad_system_ext_style.cpp
    hid_core/second_button_binding.cpp
    input_common/amiibo_files.cpp
    input_common/joycon2link_direct_senders.cpp
    input_common/keyboard_bound_key.cpp
    input_common/udp_release.cpp
    input_common/udp_rumble.cpp
)

if (ENABLE_LIBUSB)
    target_sources(tests PRIVATE input_common/gc_adapter.cpp)
endif()
if (NOT ANDROID)
    target_sources(tests PRIVATE input_common/dualsense_haptics.cpp
                                 input_common/joycon_subcommand_response.cpp
                                 input_common/rumble_mapping.cpp
                                 input_common/switch2_protocol.cpp)
    target_link_libraries(tests PRIVATE SDL3::SDL3)

    # Its own program, because it starts and stops SDL's joysticks.
    add_executable(two_controllers_tests
        input_common/two_controllers.cpp
        ../yuzu/util/controller_auto_assign.cpp)
    target_link_libraries(two_controllers_tests PRIVATE common core frontend_common hid_core
        input_common video_core SDL3::SDL3 Catch2::Catch2WithMain ${PLATFORM_LIBRARIES})
    if (NOT MSVC)
        # needed for vma
        target_compile_options(two_controllers_tests PRIVATE -Wno-conversion -Wno-unused-variable
            -Wno-unused-parameter -Wno-missing-field-initializers)
    endif()
    add_test(NAME two_controllers_tests COMMAND two_controllers_tests)

    # Its own program, because it stands in for SDL's hidapi.
    add_executable(joycon_driver_tests
        input_common/joycon_driver.cpp
        ../input_common/drivers/joycon.cpp
        ../input_common/helpers/joycon_driver.cpp
        ../input_common/helpers/joycon_protocol/calibration.cpp
        ../input_common/helpers/joycon_protocol/common_protocol.cpp
        ../input_common/helpers/joycon_protocol/generic_functions.cpp
        ../input_common/helpers/joycon_protocol/irs.cpp
        ../input_common/helpers/joycon_protocol/nfc.cpp
        ../input_common/helpers/joycon_protocol/poller.cpp
        ../input_common/helpers/joycon_protocol/ringcon.cpp
        ../input_common/helpers/joycon_protocol/rumble.cpp
        ../input_common/input_engine.cpp)
    target_include_directories(joycon_driver_tests PRIVATE
        $<TARGET_PROPERTY:SDL3::SDL3,INTERFACE_INCLUDE_DIRECTORIES>)
    target_link_libraries(joycon_driver_tests PRIVATE common Catch2::Catch2WithMain)
    add_test(NAME joycon_driver_tests COMMAND joycon_driver_tests)
endif()

if (MSVC AND TARGET usb)
    # Includes libusb's WinUSB backend to stand in for Windows' device lists.
    add_executable(libusb_windows_enumeration_tests input_common/libusb_windows_enumeration.c)
    target_include_directories(libusb_windows_enumeration_tests PRIVATE
        $<TARGET_PROPERTY:usb,INCLUDE_DIRECTORIES>)
    target_compile_options(libusb_windows_enumeration_tests PRIVATE /w)
    target_link_libraries(libusb_windows_enumeration_tests PRIVATE usb)
    add_test(NAME libusb_windows_enumeration_tests COMMAND libusb_windows_enumeration_tests)
endif()

create_target_directory_groups(tests)

# The generated shader headers (video_core/host_shaders/*_spv.h), made before the tests by video_core's dependency.
target_include_directories(tests PRIVATE ${PROJECT_BINARY_DIR}/src/video_core/host_shaders/include)

target_link_libraries(tests PRIVATE common core audio_core input_common video_core)
# The emulator's own stack size (src/yuzu/CMakeLists.txt): cases that build a whole Core::System or
# GpuSplit on the stack overflowed the linker's 1 MiB.
if (MSVC)
    # The emulator's own heap, too.
    target_sources(tests PRIVATE ${PROJECT_SOURCE_DIR}/dist/ember_heap.manifest common/process_heap.cpp)
    target_link_options(tests PRIVATE "/STACK:16777216")
elseif (MINGW)
    target_link_options(tests PRIVATE "LINKER:--stack,16777216")
endif()
target_link_libraries(tests PRIVATE ${PLATFORM_LIBRARIES} Catch2::Catch2WithMain Threads::Threads)

if (TARGET dynarmic::dynarmic)
    target_sources(tests PRIVATE core/window_trace.cpp)
    target_sources(tests PRIVATE core/jit_fdiv_2s.cpp core/jit_vector_forwarding.cpp)
    target_sources(tests PRIVATE core/jit_rsqrt_estimate.cpp)
    target_sources(tests PRIVATE core/jit_recip_estimate.cpp)
    target_sources(tests PRIVATE core/jit_round_int.cpp core/jit_long_block.cpp)
    target_sources(tests PRIVATE core/jit_codegen.cpp core/jit_fcma_half.cpp
                                 core/jit_vector_fp_arith.cpp)
    target_link_libraries(tests PRIVATE dynarmic::dynarmic)
endif()

target_compile_definitions(tests PRIVATE
    LICHII_NX_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/core/nx_fixtures")

add_test(NAME tests COMMAND tests)

add_executable(profile_migration_tests
    common/profile_migration.cpp)
target_link_libraries(profile_migration_tests PRIVATE common Catch2::Catch2WithMain)
add_test(NAME profile_migration_tests COMMAND profile_migration_tests)

# Ember Auto Setup, Adaptive Tuning, performance report and settings history: their logic, and what it rests on.
add_executable(ember_tests
    common/atomic_file.cpp
    common/frame_samples.cpp
    common/mouse_aim.cpp
    yuzu/ember_adrenalin.cpp
    yuzu/ember_history.cpp
    yuzu/ember_mouse.cpp
    yuzu/ember_plan.cpp
    yuzu/ember_report.cpp
    yuzu/ember_saves.cpp
    yuzu/ember_tuning.cpp
    ../hid_core/frontend/motion_input.cpp
    ../yuzu/fritchii/ember_adrenalin.cpp
    ../yuzu/fritchii/ember_history.cpp
    ../yuzu/fritchii/ember_mouse_layout.cpp
    ../yuzu/fritchii/ember_plan.cpp
    ../yuzu/fritchii/ember_play.cpp
    ../yuzu/fritchii/ember_report.cpp
    ../yuzu/fritchii/ember_saves.cpp
    ../yuzu/fritchii/ember_tuning.cpp)
target_link_libraries(ember_tests PRIVATE common Catch2::Catch2WithMain)
add_test(NAME ember_tests COMMAND ember_tests)

# Mouse and keyboard play on X11. Needs a server: xvfb-run -a ember_mouse_x11_tests (skipped without).
if (UNIX AND NOT APPLE AND NOT ANDROID)
    find_package(PkgConfig QUIET)
    if (PKG_CONFIG_FOUND)
        pkg_check_modules(EMBER_XCB_TEST IMPORTED_TARGET xcb xcb-xinput xcb-xtest)
    endif()
    if (EMBER_XCB_TEST_FOUND)
        add_executable(ember_mouse_x11_tests
            yuzu/ember_mouse_x11.cpp
            ../yuzu/fritchii/ember_mouse_desktop_x11.cpp)
        target_link_libraries(ember_mouse_x11_tests PRIVATE common Catch2::Catch2WithMain
                              PkgConfig::EMBER_XCB_TEST)
        add_test(NAME ember_mouse_x11_tests COMMAND ember_mouse_x11_tests)
        set_tests_properties(ember_mouse_x11_tests PROPERTIES SKIP_RETURN_CODE 4)
    endif()
endif()

if (WIN32)
    target_sources(tests PRIVATE video_core/vulkan_win32_surface.cpp)
endif()

if (WIN32 AND ARCHITECTURE_x86_64)
    add_executable(event_wait_probe ../../tools/nx2/event_wait_probe.cpp)
    target_link_libraries(event_wait_probe PRIVATE common)
endif()

add_executable(update_checker_tests
    common/update_checker.cpp
    common/update_installer.cpp
    ../frontend_common/update_checker.cpp
    ../frontend_common/update_installer.cpp)
target_link_libraries(update_checker_tests PRIVATE common Catch2::Catch2WithMain)
add_test(NAME update_checker_tests COMMAND update_checker_tests)

if (NOT ANDROID)
    add_executable(profile_import_tests
        frontend_common/profile_import.cpp
        ../frontend_common/profile_import.cpp)
    target_link_libraries(profile_import_tests PRIVATE common SimpleIni::SimpleIni
        Catch2::Catch2WithMain ${PLATFORM_LIBRARIES})
    add_test(NAME profile_import_tests COMMAND profile_import_tests)
endif()

# needed for vma
if (NOT MSVC)
    target_compile_options(tests PRIVATE
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wno-conversion>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wno-unused-variable>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wno-unused-parameter>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wno-missing-field-initializers>)
endif()
