add_library(BitForgeScriptSource STATIC
    Source/GraphSource.cpp
    Source/Project.cpp
)
target_include_directories(BitForgeScriptSource PUBLIC Source Runtime)
target_compile_features(BitForgeScriptSource PUBLIC cxx_std_20)
bitforge_enable_exceptions(BitForgeScriptSource)

add_library(BitForgeScriptCompiler STATIC Compiler/Compiler.cpp)
target_include_directories(BitForgeScriptCompiler PUBLIC Compiler Runtime)
target_link_libraries(BitForgeScriptCompiler PUBLIC BitForgeScriptSource)
bitforge_enable_exceptions(BitForgeScriptCompiler)

add_library(BitForgeScriptCppBackend STATIC Native/CppBackend.cpp)
target_include_directories(BitForgeScriptCppBackend PUBLIC Native)
target_link_libraries(BitForgeScriptCppBackend PUBLIC BitForgeScriptCompiler)
bitforge_enable_exceptions(BitForgeScriptCppBackend)

add_executable(bitforge CLI/main.cpp)
target_link_libraries(bitforge PRIVATE BitForgeScriptCppBackend WickedEngine)
bitforge_enable_exceptions(bitforge)

if(WICKED_TESTS)
    add_executable(BitForgeScriptSourceTest Tests/GraphSourceTest.cpp)
    target_link_libraries(BitForgeScriptSourceTest PRIVATE BitForgeScriptSource)
    bitforge_enable_exceptions(BitForgeScriptSourceTest)
    add_test(NAME BitForgeScriptSourceTest COMMAND BitForgeScriptSourceTest
        "${PROJECT_SOURCE_DIR}/Samples/BitForgeScripting")
    add_test(NAME BitForgeScriptProjectValidate COMMAND bitforge validate
        "${PROJECT_SOURCE_DIR}/Samples/BitForgeScripting/SourceExample.bfproj")
endif()

# The VM is available to focused tests in any configuration. Production game
# targets must link generated code and the production runtime only.
add_library(BitForgeScriptVM STATIC EXCLUDE_FROM_ALL Bytecode/Bytecode.cpp)
target_include_directories(BitForgeScriptVM PUBLIC Bytecode)
target_link_libraries(BitForgeScriptVM PUBLIC BitForgeScriptCompiler)
bitforge_enable_exceptions(BitForgeScriptVM)
target_link_libraries(bitforge PRIVATE BitForgeScriptVM)

if(WICKED_TESTS)
    add_executable(BitForgeScriptCompilerVMTest Tests/CompilerVMTest.cpp)
    target_link_libraries(BitForgeScriptCompilerVMTest PRIVATE BitForgeScriptVM WickedEngine)
    bitforge_enable_exceptions(BitForgeScriptCompilerVMTest)
    add_test(NAME BitForgeScriptCompilerVMTest COMMAND BitForgeScriptCompilerVMTest
        "${PROJECT_SOURCE_DIR}/Samples/BitForgeScripting")
endif()

set(bitforge_sample_dir "${PROJECT_SOURCE_DIR}/Samples/BitForgeScripting")
set(bitforge_sample_project "${bitforge_sample_dir}/NativeDemo.bfproj")
if(WICKED_TESTS)
    add_test(NAME BitForgeScriptCliWorkflow
        COMMAND ${CMAKE_COMMAND}
            "-DCLI=$<TARGET_FILE:bitforge>"
            "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/CliWorkflow"
            "-DSAMPLE_DIR=${bitforge_sample_dir}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/Tests/CLITest.cmake")
endif()

# Adding, removing, or modifying any source file reruns project compilation.
file(GLOB_RECURSE bitforge_sample_sources CONFIGURE_DEPENDS
    "${bitforge_sample_dir}/Source/*.bf"
    "${bitforge_sample_dir}/ControlFlow/*.bf"
    "${bitforge_sample_dir}/Actor/*.bf"
)
set(bitforge_sample_generated "${CMAKE_CURRENT_BINARY_DIR}/NativeDemo")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/NativeDemoSources.txt" CONTENT "${bitforge_sample_sources}\n")
add_custom_command(
    OUTPUT "${bitforge_sample_generated}/DemoGraphs.cpp" "${bitforge_sample_generated}/DemoGraphs.h"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${bitforge_sample_generated}"
    COMMAND bitforge emit-cpp "${bitforge_sample_project}" "${bitforge_sample_generated}/DemoGraphs.cpp"
    COMMAND bitforge emit-header "${bitforge_sample_project}" "${bitforge_sample_generated}/DemoGraphs.h"
    DEPENDS bitforge "${bitforge_sample_project}"
        "${CMAKE_CURRENT_BINARY_DIR}/NativeDemoSources.txt" ${bitforge_sample_sources}
    VERBATIM
)
add_library(BitForgeNativeDemoCode STATIC EXCLUDE_FROM_ALL "${bitforge_sample_generated}/DemoGraphs.cpp")
target_include_directories(BitForgeNativeDemoCode PUBLIC Runtime "${bitforge_sample_generated}")
bitforge_enable_exceptions(BitForgeNativeDemoCode)

add_library(BitForgeScriptWorld STATIC EXCLUDE_FROM_ALL Runtime/ScriptWorld.cpp)
target_include_directories(BitForgeScriptWorld PUBLIC Runtime)
target_link_libraries(BitForgeScriptWorld PUBLIC WickedEngine)
bitforge_enable_exceptions(BitForgeScriptWorld)

add_executable(BitForgeNativeDemo EXCLUDE_FROM_ALL "${bitforge_sample_dir}/NativeGame.cpp")
target_link_libraries(BitForgeNativeDemo PRIVATE BitForgeNativeDemoCode BitForgeScriptWorld)
bitforge_enable_exceptions(BitForgeNativeDemo)

if(WICKED_TESTS)
    set_target_properties(BitForgeNativeDemo PROPERTIES EXCLUDE_FROM_ALL FALSE)
    target_link_libraries(BitForgeScriptCompilerVMTest PRIVATE BitForgeNativeDemoCode)
    add_test(NAME BitForgeNativeDemo COMMAND BitForgeNativeDemo)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_NM AND CMAKE_READELF)
        add_test(NAME BitForgeNativeDemoDependencies
            COMMAND ${CMAKE_COMMAND}
                "-DNM=${CMAKE_NM}" "-DREADELF=${CMAKE_READELF}"
                "-DARTIFACT=$<TARGET_FILE:BitForgeNativeDemo>"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/Tests/CheckNativeClosure.cmake")
    endif()
endif()

# These are sample packaging rules. Full project cooking still needs an engine
# project asset manifest and game entry-point selection.
if(NOT CMAKE_CROSSCOMPILING AND NOT WICKED_DYNAMIC_LIBRARY)
    install(TARGETS BitForgeNativeDemo
        RUNTIME DESTINATION bin COMPONENT BitForgeNativeDemo EXCLUDE_FROM_ALL)
    install(FILES "${PROJECT_SOURCE_DIR}/LICENSE.txt" "${PROJECT_SOURCE_DIR}/third_party_software.txt"
        DESTINATION share/doc/BitForgeNativeDemo COMPONENT BitForgeNativeDemo EXCLUDE_FROM_ALL)
    add_custom_target(BitForgePackageNativeDemo
        COMMAND ${CMAKE_COMMAND} --install "${CMAKE_BINARY_DIR}"
            --config "$<CONFIG>" --component BitForgeNativeDemo
            --prefix "${CMAKE_CURRENT_BINARY_DIR}/packages/$<CONFIG>/NativeDemo"
        DEPENDS BitForgeNativeDemo
        VERBATIM
    )
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_library(BitForgeScriptDebug STATIC EXCLUDE_FROM_ALL
        HotReload/DebugSession.cpp
        HotReload/PatchModule.cpp
    )
    target_include_directories(BitForgeScriptDebug PUBLIC HotReload)
    target_link_libraries(BitForgeScriptDebug PUBLIC BitForgeScriptVM PRIVATE
        BitForgeScriptCppBackend WickedEngine ${CMAKE_DL_LIBS})
    bitforge_enable_exceptions(BitForgeScriptDebug)

    if(WICKED_TESTS)
        add_executable(BitForgeScriptDebugTest Tests/DebugSessionTest.cpp)
        target_link_libraries(BitForgeScriptDebugTest PRIVATE BitForgeScriptDebug BitForgeScriptWorld)
        bitforge_enable_exceptions(BitForgeScriptDebugTest)
        add_test(NAME BitForgeScriptDebugTest COMMAND BitForgeScriptDebugTest
            "${bitforge_sample_dir}" "${CMAKE_CXX_COMPILER}"
            "${CMAKE_CURRENT_SOURCE_DIR}/Runtime" "${CMAKE_CURRENT_SOURCE_DIR}/HotReload")
    endif()
endif()

add_library(BitForgeGraphDocument STATIC EXCLUDE_FROM_ALL GraphEditor/GraphDocument.cpp)
target_include_directories(BitForgeGraphDocument PUBLIC GraphEditor)
target_link_libraries(BitForgeGraphDocument PUBLIC BitForgeScriptSource)
bitforge_enable_exceptions(BitForgeGraphDocument)

if(WICKED_TESTS)
    add_executable(BitForgeGraphDocumentTest Tests/GraphDocumentTest.cpp)
    target_link_libraries(BitForgeGraphDocumentTest PRIVATE BitForgeGraphDocument BitForgeScriptCompiler)
    bitforge_enable_exceptions(BitForgeGraphDocumentTest)
    add_test(NAME BitForgeGraphDocumentTest COMMAND BitForgeGraphDocumentTest
        "${bitforge_sample_dir}/Source/Answer.bf")
endif()
