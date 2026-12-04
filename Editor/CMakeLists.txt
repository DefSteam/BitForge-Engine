cmake_minimum_required(VERSION 3.19)

# workaround for source dir containing regex meta characters
string(REGEX REPLACE "([.+?*])" "\\\\\\1" SDIR "${CMAKE_CURRENT_SOURCE_DIR}")

file(GLOB SOURCE_FILES CONFIGURE_DEPENDS *.cpp)
list(FILTER SOURCE_FILES EXCLUDE REGEX ${SDIR}/main_.*)
list(FILTER SOURCE_FILES EXCLUDE REGEX ${SDIR}/stdafx.*)
list(APPEND SOURCE_FILES main_${PLATFORM}.cpp)


if (WIN32)
    list (APPEND SOURCE_FILES
        Editor.rc
        Editor.manifest
    )

    add_executable(Editor WIN32 ${SOURCE_FILES})
    bitforge_disable_exceptions(Editor)

    target_link_libraries(Editor PUBLIC
        WickedEngine
    )

    # Work around clang bug, see
    # https://github.com/llvm/llvm-project/issues/120394
    # https://gitlab.kitware.com/cmake/cmake/-/issues/27064
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        target_link_options(Editor PRIVATE "SHELL:-Xlinker /manifestuac:no")
    endif()

    set_property(TARGET Editor PROPERTY VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    set(LIB_DXCOMPILER "dxcompiler.dll")
else ()
    add_executable(Editor ${SOURCE_FILES})
    bitforge_disable_exceptions(Editor)

    target_link_libraries(Editor PUBLIC
        WickedEngine
    )
    set(LIB_DXCOMPILER "libdxcompiler.so")

    # needed for proper names in crash stacktrace
    set_target_properties(Editor
        PROPERTIES
        ENABLE_EXPORTS ON
    )

endif ()

add_subdirectory(VeyraRuntime)
add_library(BitForgeDockLayout STATIC Workspace/DockLayout.cpp)
target_include_directories(BitForgeDockLayout PUBLIC Workspace)
target_compile_features(BitForgeDockLayout PUBLIC cxx_std_20)
bitforge_enable_exceptions(BitForgeDockLayout)
if(WICKED_TESTS)
    add_executable(BitForgeDockLayoutTest Tests/DockLayoutTest.cpp)
    target_link_libraries(BitForgeDockLayoutTest PRIVATE BitForgeDockLayout)
    bitforge_enable_exceptions(BitForgeDockLayoutTest)
    add_test(NAME BitForgeDockLayoutTest COMMAND BitForgeDockLayoutTest)
endif()
add_library(BitForgeGraphWorkspace STATIC
    GraphWorkspace/GraphCanvas.cpp
    GraphWorkspace/GraphWorkspace.cpp
)
target_include_directories(BitForgeGraphWorkspace PUBLIC GraphWorkspace)
target_link_libraries(BitForgeGraphWorkspace PRIVATE
    BitForgeGraphDocument BitForgeScriptCompiler BitForgeScriptWorld BitForgeNativeModules BitForgeVeyraRuntime BitForgeDockLayout WickedEngine
)
bitforge_enable_exceptions(BitForgeGraphWorkspace)
if(TARGET BitForgeScriptDebug)
    target_link_libraries(BitForgeGraphWorkspace PRIVATE BitForgeScriptDebug)
    target_compile_definitions(BitForgeGraphWorkspace PRIVATE
        BITFORGE_EDITOR_SCRIPT_DEBUG
        BITFORGE_PATCH_CXX="${CMAKE_CXX_COMPILER}"
        BITFORGE_PATCH_RUNTIME="${PROJECT_SOURCE_DIR}/Scripting/Runtime"
        BITFORGE_PATCH_HEADERS="${PROJECT_SOURCE_DIR}/Scripting/HotReload"
    )
endif()
target_link_libraries(Editor PRIVATE BitForgeGraphWorkspace)

set_target_properties(Editor PROPERTIES OUTPUT_NAME "BitForgeEditor")
add_custom_target(BitForgeEditorTarget DEPENDS Editor)

if(WICKED_ENABLE_IPO)
    set_target_properties(Editor PROPERTIES
        INTERPROCEDURAL_OPTIMIZATION ON
        INTERPROCEDURAL_OPTIMIZATION_DEBUG OFF
    )
endif()

target_precompile_headers(Editor PRIVATE "stdafx.h")

# Needed for terrain system
add_dependencies(Editor Content)

# Copy content to build folder:
add_custom_command(
    TARGET Editor POST_BUILD
    # Copy shader compiler library in the source folder
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${WICKED_ROOT_DIR}/WickedEngine/${LIB_DXCOMPILER} $<TARGET_FILE_DIR:Editor>
    #COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/languages ${CMAKE_CURRENT_BINARY_DIR}/languages
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/fonts ${CMAKE_CURRENT_BINARY_DIR}/fonts
)
