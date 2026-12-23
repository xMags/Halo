# Applies PATCH with GIT to the source tree this runs in, unless it is applied
# already: FetchContent runs its patch step again at every configure.
#   cmake -DGIT=<git> -DPATCH=<file> -P ApplyPatch.cmake
execute_process(
    COMMAND "${GIT}" apply --reverse --check --ignore-whitespace "${PATCH}"
    RESULT_VARIABLE not_applied
    OUTPUT_QUIET ERROR_QUIET
)
if(not_applied)
    execute_process(
        COMMAND "${GIT}" apply --ignore-whitespace "${PATCH}"
        COMMAND_ERROR_IS_FATAL ANY
    )
endif()
