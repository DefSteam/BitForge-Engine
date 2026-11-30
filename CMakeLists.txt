cmake_minimum_required(VERSION 3.19)

# enable "codegen" target if supported by CMake
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.31)
    cmake_policy(SET CMP0171 NEW)
    set(codegen CODEGEN)
endif()

if (${CMAKE_SOURCE_DIR} STREQUAL ${CMAKE_BINARY_DIR})
    message(FATAL_ERROR
        "In-source builds are not supported!\n"
        "Run `git clean -d -f` to clean up the files CMake has created (stash "
        "your changes first, if you have made any), then run `cmake -B build "
        "<other_options>` followed by `cmake --build build --parallel`"
    )
endif()

# The project toolchain must be resolved before project() initializes compilers.
set(BITFORGE_PROJECT_FILE "" CACHE FILEPATH "BitForge project whose graphs should be compiled into a native game")
if(BITFORGE_PROJECT_FILE)
    get_filename_component(BITFORGE_PROJECT_FILE "${BITFORGE_PROJECT_FILE}" ABSOLUTE
        BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    if(NOT EXISTS "${BITFORGE_PROJECT_FILE}")
        message(FATAL_ERROR "BITFORGE_PROJECT_FILE does not exist: ${BITFORGE_PROJECT_FILE}")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${BITFORGE_PROJECT_FILE}")
    file(STRINGS "${BITFORGE_PROJECT_FILE}" bitforge_toolchain_records REGEX "^toolchain ")
    list(LENGTH bitforge_toolchain_records bitforge_toolchain_count)
    if(bitforge_toolchain_count GREATER 1)
        message(FATAL_ERROR "BitForge project repeats its toolchain record")
    elseif(bitforge_toolchain_count EQUAL 1)
        list(GET bitforge_toolchain_records 0 bitforge_toolchain_record)
        if(NOT bitforge_toolchain_record MATCHES "^toolchain[ \t]+\"([^\"]+)\"$")
            message(FATAL_ERROR "BitForge project has a malformed toolchain record")
        endif()
        get_filename_component(bitforge_project_root "${BITFORGE_PROJECT_FILE}" DIRECTORY)
        get_filename_component(bitforge_project_toolchain "${CMAKE_MATCH_1}" ABSOLUTE
            BASE_DIR "${bitforge_project_root}")
        if(NOT EXISTS "${bitforge_project_toolchain}")
            message(FATAL_ERROR "BitForge project toolchain does not exist: ${bitforge_project_toolchain}")
        endif()
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${bitforge_project_toolchain}")
        if(CMAKE_TOOLCHAIN_FILE)
            get_filename_component(bitforge_user_toolchain "${CMAKE_TOOLCHAIN_FILE}" ABSOLUTE
                BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
            if(NOT bitforge_user_toolchain STREQUAL bitforge_project_toolchain)
                message(FATAL_ERROR "CMAKE_TOOLCHAIN_FILE conflicts with the BitForge project toolchain")
            endif()
        else()
            set(CMAKE_TOOLCHAIN_FILE "${bitforge_project_toolchain}" CACHE FILEPATH
                "Toolchain selected by the BitForge project" FORCE)
        endif()
    endif()
endif()

project(BitForgeEngine LANGUAGES C CXX)

get_property(IS_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(IS_MULTI_CONFIG)
    if(RelWithDebInfo IN_LIST CMAKE_CONFIGURATION_TYPES)
        # VS/Xcode default to the first listed config, Ninja Multi-Config uses CMAKE_DEFAULT_BUILD_TYPE
        list(REMOVE_ITEM CMAKE_CONFIGURATION_TYPES RelWithDebInfo)
        list(PREPEND CMAKE_CONFIGURATION_TYPES RelWithDebInfo)
        if(CMAKE_GENERATOR STREQUAL "Ninja Multi-Config")
            set(CMAKE_DEFAULT_BUILD_TYPE RelWithDebInfo CACHE STRING "Default config for Ninja Multi-Config")
        endif()
    endif()
else()
    if(NOT CMAKE_BUILD_TYPE)
        message(STATUS "No build type specified, defaulting to RelWithDebInfo")
        set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
    endif()
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Debug Release RelWithDebInfo)
endif()

include(CheckIPOSupported)

set(WICKED_ROOT_DIR ${CMAKE_CURRENT_SOURCE_DIR})

option(WICKED_DYNAMIC_LIBRARY "Build BitForge Engine as a shared library" OFF)
if(WICKED_DYNAMIC_LIBRARY)
    set(WICKED_PIC_DEFAULT ON)
else()
    set(WICKED_PIC_DEFAULT OFF)
endif()
option(WICKED_PIC "Build BitForge Engine as position-independent code" ${WICKED_PIC_DEFAULT})
option(USE_LIBCXX "Link BitForge Engine to llvm libc++ library - only available with Clang" OFF)
option(WICKED_EDITOR "Build BitForge Editor" ON)
option(WICKED_TESTS "Build BitForge Engine tests" ON)
option(WICKED_IMGUI_EXAMPLE "Build ImGui examples" ON)
option(WICKED_ENABLE_IPO "Enable IPO/LTO in non-debug builds" NO)
option(WICKED_EMBED_SHADERS "Embed shaders into the library" NO)
option(WICKED_ENABLE_RTTI "Enable RTTI" NO)
if(UNIX)
    option(WICKED_ENABLE_ASAN "Enable AddressSanitizer in debug builds" OFF)
    option(WICKED_ENABLE_UBSAN "Enable UndefinedBehaviourSanitizer in debug builds" OFF)
    option(WICKED_ENABLE_TSAN "Enable ThreadSanitizer in debug builds" OFF)
    option(WICKED_ENABLE_SAN_ALWAYS "Enable the selected sanitizers in all builds, not just debug" OFF)
endif()
if(UNIX)
    option(WICKED_LINUX_TEMPLATE "Build BitForge Engine Linux template" ON)
elseif(WIN32)
    option(WICKED_WINDOWS_TEMPLATE "Build BitForge Engine Windows template" ON)
endif()

if (CMAKE_HOST_WIN32)
    set(symlink_default OFF)
else()
    set(symlink_default ON)
endif()
option(WICKED_ENABLE_SYMLINKS "Prefer symlinking over copying directories" ${symlink_default})

# check that IPO is supported when turned on
if(WICKED_ENABLE_IPO)
    check_ipo_supported()
endif()

# Legacy engine targets keep exceptions disabled. Future BitForge-owned targets
# can opt in without changing the engine's existing exception policy.
function(bitforge_disable_exceptions target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /EHsc-)
        target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0)
    else()
        target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
    endif()
endfunction()

function(bitforge_enable_exceptions target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /EHsc)
        target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=1)
    else()
        target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fexceptions>)
    endif()
endfunction()

if(WICKED_ENABLE_SYMLINKS)
    # check for symlink support (on windows it requires admin or developer mode)
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E create_symlink CMakeLists.txt ${CMAKE_CURRENT_BINARY_DIR}/symlink-test
        ERROR_QUIET
        RESULT_VARIABLE symlink_check_result
    )
    if(symlink_check_result EQUAL 0)
        file(REMOVE ${CMAKE_BINARY_DIR}/symlink-test)
        set(COPY_OR_SYMLINK_DIR_CMD create_symlink)
    else()
        message(FATAL_ERROR "Symlinks are not supported. Either disable them using -DWICKED_ENABLE_SYMLINKS=OFF or enable Windows' developer mode")
    endif()
else()
    if(CMAKE_VERSION VERSION_LESS "3.26.0")
        set(COPY_OR_SYMLINK_DIR_CMD copy_directory)
    else()
        set(COPY_OR_SYMLINK_DIR_CMD copy_directory_if_different)
    endif()
endif()


# Configure CMake global variables
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ${WICKED_PIC})

# Use solution folders to organize projects
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

if(WICKED_ENABLE_ASAN AND WICKED_ENABLE_TSAN)
    message(FATAL_ERROR "WICKED_ENABLE_ASAN and WICKED_ENABLE_TSAN are mutually exclusive!")
endif()

set(SANITIZE_OPTIONS)
if(WICKED_ENABLE_ASAN)
    list(APPEND SANITIZE_OPTIONS -fsanitize=address)
endif()

if(WICKED_ENABLE_TSAN)
    list(APPEND SANITIZE_OPTIONS -fsanitize=thread)
endif()

if(WICKED_ENABLE_UBSAN)
    list(APPEND SANITIZE_OPTIONS -fsanitize=undefined)
endif()

if(SANITIZE_OPTIONS)
    if(WICKED_ENABLE_SAN_ALWAYS)
        foreach(SANITIZE_OPTION IN LISTS SANITIZE_OPTIONS)
            add_compile_options($<$<COMPILE_LANGUAGE:CXX>:${SANITIZE_OPTION}>)
            add_link_options(${SANITIZE_OPTION})
        endforeach()
    else()
        foreach(SANITIZE_OPTION IN LISTS SANITIZE_OPTIONS)
            add_compile_options($<$<AND:$<CONFIG:Debug>,$<COMPILE_LANGUAGE:CXX>>:${SANITIZE_OPTION}>)
            add_link_options($<$<CONFIG:Debug>:${SANITIZE_OPTION}>)
        endforeach()
    endif()
endif()

if (WIN32)
    set(PLATFORM "Windows")
    add_compile_definitions(WIN32=1)
elseif (UNIX)
    option(WICKED_USE_SDL3 "Use SDL3 instead of SDL2 as the UNIX platform layer" ON)
    if (WICKED_USE_SDL3)
        set(PLATFORM "SDL3")
        add_compile_definitions(SDL3=1)
    else()
        set(PLATFORM "SDL2")
        add_compile_definitions(SDL2=1)
    endif()
    add_compile_definitions(_GLIBCXX_USE_CXX11_ABI=1)
endif()

if (MSVC)
    add_compile_options(
		/utf-8
        /W3 # warning level 3
        /MP # multi-processor compilation
        $<$<AND:$<NOT:$<BOOL:${ubsan_active}>>,$<NOT:$<BOOL:${WICKED_ENABLE_RTTI}>>>:/GR-> # runtime type information disabled
    )
else()
    set(ubsan_active
         "$<AND:$<BOOL:${WICKED_ENABLE_UBSAN}>,$<OR:$<CONFIG:Debug>,$<BOOL:${WICKED_ENABLE_SAN_ALWAYS}>>>"
    )
    # Common compiler options and warning level for CLANG and GCC:
    add_compile_options(
        -Wall # warning level: all

        # some warnings are disabled to better match MSVC warning level 3:
        -Wno-unused-variable
        -Wno-unused-function
        -Wno-unused-but-set-variable
        -Wno-sign-compare

        $<$<AND:$<COMPILE_LANGUAGE:CXX>,$<NOT:$<BOOL:${ubsan_active}>>,$<NOT:$<BOOL:${WICKED_ENABLE_RTTI}>>>:-fno-rtti> # runtime type information disabled
    )
endif()

if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    # CLANG specific compile options:
    add_compile_options(
        -fdeclspec
        -fms-extensions

        -Wno-nullability-completeness
        -Wno-unused-private-field

        # Increase Ccache hit rate, note that you also need to set config
        # options in your Ccache config
        # see https://ccache.dev/manual/latest.html#_precompiled_headers
        "SHELL:-Xclang -fno-pch-timestamp"
    )
    if (USE_LIBCXX)
        add_compile_options(
            $<$<COMPILE_LANGUAGE:CXX>:-stdlib=libc++>
        )
        add_link_options(
            -stdlib=libc++
        )
    endif()
elseif (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # GCC specific compile options:
    add_compile_options(
        -Wno-strict-aliasing
    )
endif()

add_subdirectory(WickedEngine)
add_custom_target(Content
   COMMAND ${CMAKE_COMMAND} -E ${COPY_OR_SYMLINK_DIR_CMD} ${WICKED_ROOT_DIR}/Content ${CMAKE_CURRENT_BINARY_DIR}/Content
   COMMENT "$<IF:$<BOOL:${WICKED_ENABLE_SYMLINKS}>,Symlinking,Copying> Content directory"
   VERBATIM
)

if (WICKED_TESTS)
	enable_testing()
    add_subdirectory(Samples/Tests)
endif()

add_subdirectory(Scripting)

if (WICKED_EDITOR)
    add_subdirectory(Editor)
endif()

# Example_ImGui(_Docking) still targets SDL2 directly (find_package(SDL2 REQUIRED) in its
# own CMakeLists, SDL2-only main file, and the vendored ImGui 1.89.2 predates SDL3's stable
# release so there is no imgui_impl_sdl3 backend to build against) and hasn't been ported to
# SDL3, unlike Editor and Tests. Skip it under WICKED_USE_SDL3 rather than failing the build;
# porting it is left as follow-up work.
if (WICKED_IMGUI_EXAMPLE AND NOT WICKED_USE_SDL3)
    add_subdirectory(Samples/Example_ImGui)
    add_subdirectory(Samples/Example_ImGui_Docking)
endif()

if (WICKED_LINUX_TEMPLATE)
    add_subdirectory(Samples/Template_Linux)
endif()

if (WICKED_WINDOWS_TEMPLATE)
    add_subdirectory(Samples/Template_Windows)
endif()
