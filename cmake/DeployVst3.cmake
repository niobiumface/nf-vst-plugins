# Copies a built .vst3 bundle into the given plugin folders (run as a post-build step, see nf_deploy_vst3 in the
# root CMakeLists). A folder that cannot be written (no rights, DLL locked by a running DAW) only warns.
#   cmake -DSRC=<bundle> -DNAME=<Name.vst3> "-DDESTS=<dir1>|<dir2>" -P DeployVst3.cmake
string (REPLACE "|" ";" dests "${DESTS}")
foreach (d IN LISTS dests)
    execute_process (COMMAND "${CMAKE_COMMAND}" -E make_directory "${d}" RESULT_VARIABLE rc0)
    execute_process (COMMAND "${CMAKE_COMMAND}" -E copy_directory "${SRC}" "${d}/${NAME}" RESULT_VARIABLE rc ERROR_QUIET)
    if (rc0 EQUAL 0 AND rc EQUAL 0)
        message (STATUS "deployed ${NAME} -> ${d}")
    else ()
        message (WARNING "could not deploy ${NAME} to ${d} (no write access or the plugin is loaded in a host)")
    endif ()
endforeach ()
