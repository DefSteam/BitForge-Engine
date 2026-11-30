add_library(BitForgeScriptSource STATIC
    Source/GraphSource.cpp
    Source/Project.cpp
)
target_include_directories(BitForgeScriptSource PUBLIC Source)
target_compile_features(BitForgeScriptSource PUBLIC cxx_std_20)
bitforge_enable_exceptions(BitForgeScriptSource)

add_executable(bitforge CLI/main.cpp)
target_link_libraries(bitforge PRIVATE BitForgeScriptSource)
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
