# Each project publishes its own executable inside its own build directory.
function(library_desktop_runtime target)
    if(NOT WIN32)
        return()
    endif()

    set(output "${CMAKE_CURRENT_SOURCE_DIR}/build/desktop")
    set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${output}>")

    # Keep Qt and its SQL plugins in the selected kit. Record the DLL search
    # paths beside each linked exe so the CMD launchers use the same kit.
    get_filename_component(compiler_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(paths "${CMAKE_CURRENT_BINARY_DIR}/${target}-$<CONFIG>.path")
    file(GENERATE OUTPUT "${paths}"
        CONTENT "$<SHELL_PATH:$<TARGET_FILE_DIR:Qt6::Core>>;$<SHELL_PATH:${compiler_bin}>\n")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${paths}" "$<TARGET_FILE_DIR:${target}>/${target}.path"
        VERBATIM)
endfunction()
