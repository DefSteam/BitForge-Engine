add_library(BitForgeScriptSource STATIC
    Source/GraphSource.cpp
    Source/GraphDiff.cpp
    Source/GraphMerge.cpp
    Source/GraphSearch.cpp
    Source/Project.cpp
)
target_include_directories(BitForgeScriptSource PUBLIC Source Runtime)
target_compile_features(BitForgeScriptSource PUBLIC cxx_std_20)
bitforge_enable_exceptions(BitForgeScriptSource)

add_library(BitForgeScriptCompiler STATIC Compiler/Compiler.cpp Compiler/MacroExpansion.cpp)
target_include_directories(BitForgeScriptCompiler PUBLIC Compiler Runtime)
target_link_libraries(BitForgeScriptCompiler PUBLIC BitForgeScriptSource)
bitforge_enable_exceptions(BitForgeScriptCompiler)

add_library(BitForgeScriptCppBackend STATIC Native/CppBackend.cpp)
target_include_directories(BitForgeScriptCppBackend PUBLIC Native)
target_link_libraries(BitForgeScriptCppBackend PUBLIC BitForgeScriptCompiler)
bitforge_enable_exceptions(BitForgeScriptCppBackend)

add_library(BitForgeScriptValues STATIC
    Runtime/StringStorage.cpp
    Runtime/StructStorage.cpp
    Runtime/ScriptObjectStorage.cpp
)
target_include_directories(BitForgeScriptValues PUBLIC Runtime)
target_link_libraries(BitForgeScriptValues PUBLIC WickedEngine)
target_compile_features(BitForgeScriptValues PUBLIC cxx_std_20)
bitforge_enable_exceptions(BitForgeScriptValues)

add_executable(bitforge CLI/main.cpp)
target_link_libraries(bitforge PRIVATE BitForgeScriptCppBackend BitForgeScriptValues WickedEngine)
bitforge_enable_exceptions(bitforge)

# Required project native modules are statically linked into each host. This
# keeps callback code and the engine ABI in one executable lifetime and avoids
# a second runtime module loader.
set(bitforge_project_module_sources)
set(bitforge_project_module_names)
set(bitforge_project_declared_module_names)
set(bitforge_project_requested_module_names)
set(bitforge_project_module_declarations "")
set(bitforge_project_module_entries "")
set(bitforge_project_default_module_entries "")
set(bitforge_native_project_root "")
set(bitforge_project_native_optimization "default")
set(bitforge_project_native_lto "off")
if(BITFORGE_PROJECT_FILE)
    get_filename_component(bitforge_native_project_root "${BITFORGE_PROJECT_FILE}" DIRECTORY)
    file(STRINGS "${BITFORGE_PROJECT_FILE}" bitforge_project_module_records REGEX "^module ")
    foreach(record IN LISTS bitforge_project_module_records)
        if(NOT record MATCHES "^module \"([^\"]+)\"$")
            message(FATAL_ERROR "Malformed module record in ${BITFORGE_PROJECT_FILE}: ${record}")
        endif()
        set(module_name "${CMAKE_MATCH_1}")
        if(module_name IN_LIST bitforge_project_requested_module_names)
            message(FATAL_ERROR "BitForge project repeats module '${module_name}'")
        endif()
        list(APPEND bitforge_project_requested_module_names "${module_name}")
    endforeach()
    file(STRINGS "${BITFORGE_PROJECT_FILE}" bitforge_project_native_settings REGEX "^build-setting ")
    set(bitforge_project_setting_keys)
    foreach(record IN LISTS bitforge_project_native_settings)
        if(NOT record MATCHES "^build-setting \"([^\"]+)\" \"([^\"]*)\"$")
            message(FATAL_ERROR "Malformed build-setting record in ${BITFORGE_PROJECT_FILE}: ${record}")
        endif()
        set(setting_key "${CMAKE_MATCH_1}")
        set(setting_value "${CMAKE_MATCH_2}")
        if(setting_key IN_LIST bitforge_project_setting_keys)
            message(FATAL_ERROR "BitForge project repeats build setting '${setting_key}'")
        endif()
        list(APPEND bitforge_project_setting_keys "${setting_key}")
        if(setting_key STREQUAL "native.optimization")
            if(NOT setting_value MATCHES "^(default|size|speed)$")
                message(FATAL_ERROR "BitForge native.optimization must be 'default', 'size', or 'speed'")
            endif()
            set(bitforge_project_native_optimization "${setting_value}")
        elseif(setting_key STREQUAL "native.lto")
            if(NOT setting_value MATCHES "^(on|off)$")
                message(FATAL_ERROR "BitForge native.lto must be 'on' or 'off'")
            endif()
            set(bitforge_project_native_lto "${setting_value}")
        else()
            message(FATAL_ERROR "Unsupported BitForge project build setting '${setting_key}'")
        endif()
    endforeach()
    file(STRINGS "${BITFORGE_PROJECT_FILE}" bitforge_native_module_records REGEX "^native-module ")
    foreach(record IN LISTS bitforge_native_module_records)
        if(NOT record MATCHES "^native-module \"([A-Za-z_][A-Za-z0-9_]*)\" \"([^\"]+)\"$")
            message(FATAL_ERROR "Malformed native-module record in ${BITFORGE_PROJECT_FILE}: ${record}")
        endif()
        set(module_name "${CMAKE_MATCH_1}")
        set(module_path "${CMAKE_MATCH_2}")
        if(module_name IN_LIST bitforge_project_declared_module_names)
            message(FATAL_ERROR "BitForge project repeats native module '${module_name}'")
        endif()
        list(APPEND bitforge_project_declared_module_names "${module_name}")
        if(module_path MATCHES ";")
            message(FATAL_ERROR "Semicolons are not supported in BitForge native-module paths")
        endif()
        get_filename_component(module_source "${module_path}" ABSOLUTE BASE_DIR "${bitforge_native_project_root}")
        if(NOT EXISTS "${module_source}")
            message(FATAL_ERROR "BitForge native module source does not exist: ${module_source}")
        endif()
        if(NOT bitforge_project_requested_module_names OR module_name IN_LIST bitforge_project_requested_module_names)
            list(APPEND bitforge_project_module_names "${module_name}")
            list(APPEND bitforge_project_module_sources "${module_source}")
            string(APPEND bitforge_project_module_declarations
                "bool RegisterBitForgeNativeModule_${module_name}(wi::gameplay::TypeRegistry& registry) noexcept;\n")
            string(APPEND bitforge_project_module_entries
                "\t{\"${module_name}\", wi::gameplay::StableId(\"${module_name}\"), &RegisterBitForgeNativeModule_${module_name}},\n")
        endif()
    endforeach()
endif()
foreach(required_module IN LISTS bitforge_project_requested_module_names)
    if(NOT required_module IN_LIST bitforge_project_declared_module_names AND
        NOT required_module STREQUAL "bitforge.gameplay.ActorComponentModule")
        message(FATAL_ERROR "BitForge project module '${required_module}' has no linked native-module source or built-in registration")
    endif()
endforeach()
list(LENGTH bitforge_project_requested_module_names bitforge_project_requested_module_count)
if(bitforge_project_requested_module_count EQUAL 0)
    set(bitforge_project_default_module_entries "${bitforge_project_module_entries}")
else()
    foreach(required_module IN LISTS bitforge_project_requested_module_names)
        if(required_module IN_LIST bitforge_project_module_names)
            string(APPEND bitforge_project_default_module_entries
                "\t{\"${required_module}\", wi::gameplay::StableId(\"${required_module}\"), &RegisterBitForgeNativeModule_${required_module}},\n")
        endif()
    endforeach()
endif()
list(LENGTH bitforge_project_module_names bitforge_project_module_count)
if(bitforge_project_requested_module_count EQUAL 0)
    set(bitforge_project_default_module_count "${bitforge_project_module_count}")
else()
    set(bitforge_project_default_module_count 0)
    foreach(module_name IN LISTS bitforge_project_module_names)
        if(module_name IN_LIST bitforge_project_requested_module_names)
            math(EXPR bitforge_project_default_module_count "${bitforge_project_default_module_count} + 1")
        endif()
    endforeach()
endif()
set(bitforge_project_module_registry "${CMAKE_CURRENT_BINARY_DIR}/BitForgeProjectNativeModules.cpp")
file(WRITE "${bitforge_project_module_registry}"
    "#include \"NativeModule.h\"\n#include <array>\n#include <string>\n\n"
    "${bitforge_project_module_declarations}\n"
    "namespace {\nstruct ModuleEntry { std::string_view name; wi::gameplay::ModuleId id; bool (*register_types)(wi::gameplay::TypeRegistry&) noexcept; };\n"
    "constexpr std::array<ModuleEntry, ${bitforge_project_module_count}> modules{{\n${bitforge_project_module_entries}}};\n}\n\n"
    "namespace {\nconstexpr std::array<ModuleEntry, ${bitforge_project_default_module_count}> default_modules{{\n${bitforge_project_default_module_entries}}};\n}\n\n"
    "namespace bitforge::scripting {\n"
    "bool RegisterProjectNativeModules(wi::gameplay::TypeRegistry& registry, std::span<const std::string_view> requested) noexcept {\n"
    "\tfor (const auto name : requested) { if (registry.HasModule(wi::gameplay::StableId(name), name)) continue; bool found = false; for (const auto& module : modules) { if (module.name != name) continue; if (!registry.RegisterModule({module.id, std::string(module.name), module.register_types})) return false; found = true; break; } if (!found) return false; }\n"
    "\treturn true;\n}\n"
    "bool RegisterAllProjectNativeModules(wi::gameplay::TypeRegistry& registry) noexcept {\n"
    "\tfor (const auto& module : default_modules) if (!registry.HasModule(module.id, module.name) && !registry.RegisterModule({module.id, std::string(module.name), module.register_types})) return false;\n"
    "\treturn true;\n}\n}\n")

add_library(BitForgeNativeModules STATIC EXCLUDE_FROM_ALL
    "${bitforge_project_module_registry}" ${bitforge_project_module_sources})
target_include_directories(BitForgeNativeModules PUBLIC Runtime)
if(bitforge_native_project_root)
    target_include_directories(BitForgeNativeModules PRIVATE "${bitforge_native_project_root}")
endif()
target_compile_features(BitForgeNativeModules PUBLIC cxx_std_20)
target_link_libraries(BitForgeNativeModules PUBLIC WickedEngine)
bitforge_enable_exceptions(BitForgeNativeModules)
target_link_libraries(bitforge PRIVATE BitForgeNativeModules)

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

add_library(BitForgeScriptTasks STATIC EXCLUDE_FROM_ALL Runtime/ScriptTask.cpp)
target_include_directories(BitForgeScriptTasks PUBLIC Runtime)
target_link_libraries(BitForgeScriptTasks PUBLIC BitForgeScriptVM BitForgeScriptValues BitForgeScriptWorld WickedEngine)
bitforge_enable_exceptions(BitForgeScriptTasks)

if(WICKED_TESTS)
    add_executable(BitForgeScriptCompilerVMTest Tests/CompilerVMTest.cpp)
    target_link_libraries(BitForgeScriptCompilerVMTest PRIVATE BitForgeScriptVM BitForgeScriptCppBackend BitForgeScriptValues WickedEngine)
    bitforge_enable_exceptions(BitForgeScriptCompilerVMTest)
    add_test(NAME BitForgeScriptCompilerVMTest COMMAND BitForgeScriptCompilerVMTest
        "${PROJECT_SOURCE_DIR}/Samples/BitForgeScripting")

    add_executable(BitForgeScriptTaskTest Tests/ScriptTaskTest.cpp)
    target_link_libraries(BitForgeScriptTaskTest PRIVATE BitForgeScriptTasks)
    bitforge_enable_exceptions(BitForgeScriptTaskTest)
    add_test(NAME BitForgeScriptTaskTest COMMAND BitForgeScriptTaskTest
        "${PROJECT_SOURCE_DIR}/Samples/BitForgeScripting/ControlFlow/Flow.bf")
endif()

set(bitforge_sample_dir "${PROJECT_SOURCE_DIR}/Samples/BitForgeScripting")
set(bitforge_sample_project "${bitforge_sample_dir}/NativeDemo.bfproj")
if(WICKED_TESTS)
    add_executable(BitForgeScriptGraphResourceTest Tests/GraphResourceTest.cpp)
    target_link_libraries(BitForgeScriptGraphResourceTest PRIVATE WickedEngine)
    bitforge_enable_exceptions(BitForgeScriptGraphResourceTest)
    add_test(NAME BitForgeScriptGraphResourceTest COMMAND BitForgeScriptGraphResourceTest
        "${bitforge_sample_dir}")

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
    "${bitforge_sample_dir}/Unsigned/*.bf"
    "${bitforge_sample_dir}/Double/*.bf"
    "${bitforge_sample_dir}/WideInteger/*.bf"
    "${bitforge_sample_dir}/Randomized/*.bf"
)
set(bitforge_sample_generated "${CMAKE_CURRENT_BINARY_DIR}/NativeDemo")
add_custom_command(
    OUTPUT "${bitforge_sample_generated}/BitForgeGraphs.cpp" "${bitforge_sample_generated}/BitForgeGraphs.h"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${bitforge_sample_generated}"
    COMMAND bitforge compile "${bitforge_sample_project}" "${bitforge_sample_generated}"
    DEPENDS bitforge "${bitforge_sample_project}"
        ${bitforge_sample_sources}
    VERBATIM
)
add_library(BitForgeNativeDemoCode STATIC EXCLUDE_FROM_ALL "${bitforge_sample_generated}/BitForgeGraphs.cpp")
target_include_directories(BitForgeNativeDemoCode PUBLIC Runtime "${bitforge_sample_generated}")
bitforge_enable_exceptions(BitForgeNativeDemoCode)

add_library(BitForgeScriptWorld STATIC EXCLUDE_FROM_ALL
    Runtime/GraphAssetRegistry.cpp
    Runtime/ProjectContentRegistry.cpp
    Runtime/ScriptWorld.cpp
)
target_include_directories(BitForgeScriptWorld PUBLIC Runtime)
target_link_libraries(BitForgeScriptWorld PUBLIC BitForgeScriptSource BitForgeScriptValues WickedEngine)
bitforge_enable_exceptions(BitForgeScriptWorld)

if(WICKED_TESTS)
    add_executable(BitForgeScriptAssetRegistryTest Tests/GraphAssetRegistryTest.cpp)
    target_link_libraries(BitForgeScriptAssetRegistryTest PRIVATE BitForgeScriptWorld)
    bitforge_enable_exceptions(BitForgeScriptAssetRegistryTest)
    add_test(NAME BitForgeScriptAssetRegistryTest COMMAND BitForgeScriptAssetRegistryTest
        "${bitforge_sample_dir}")
endif()

if(BITFORGE_PROJECT_FILE)
    function(bitforge_project_records project_file field output_variable)
        file(STRINGS "${project_file}" records REGEX "^${field} ")
        set(values)
        foreach(record IN LISTS records)
            if(NOT record MATCHES "^${field} \"([^\"]*)\"$")
                message(FATAL_ERROR "Malformed ${field} record in ${project_file}")
            endif()
            set(value "${CMAKE_MATCH_1}")
            if(value MATCHES ";")
                message(FATAL_ERROR "Semicolons are not supported in BitForge project ${field} paths")
            endif()
            list(APPEND values "${value}")
        endforeach()
        set(${output_variable} "${values}" PARENT_SCOPE)
    endfunction()

    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${BITFORGE_PROJECT_FILE}")
    bitforge_project_records("${BITFORGE_PROJECT_FILE}" name bitforge_project_names)
    bitforge_project_records("${BITFORGE_PROJECT_FILE}" game-source bitforge_project_game_sources)
    bitforge_project_records("${BITFORGE_PROJECT_FILE}" source-root bitforge_project_source_roots)
    bitforge_project_records("${BITFORGE_PROJECT_FILE}" content-root bitforge_project_content_roots)
    bitforge_project_records("${BITFORGE_PROJECT_FILE}" target bitforge_project_targets)
    bitforge_project_records("${BITFORGE_PROJECT_FILE}" output bitforge_project_outputs)
    file(STRINGS "${BITFORGE_PROJECT_FILE}" bitforge_project_asset_records REGEX "^asset ")
    list(LENGTH bitforge_project_names bitforge_project_name_count)
    list(LENGTH bitforge_project_game_sources bitforge_project_game_source_count)
    if(NOT bitforge_project_name_count EQUAL 1 OR NOT bitforge_project_game_source_count EQUAL 1)
        message(FATAL_ERROR "A packaged BitForge project requires one name and one game-source record")
    endif()
    list(GET bitforge_project_names 0 bitforge_project_name)
    list(GET bitforge_project_game_sources 0 bitforge_project_game_source)
    get_filename_component(bitforge_project_root "${BITFORGE_PROJECT_FILE}" DIRECTORY)
    get_filename_component(bitforge_project_game_source "${bitforge_project_game_source}" ABSOLUTE
        BASE_DIR "${bitforge_project_root}")
    if(NOT EXISTS "${bitforge_project_game_source}")
        message(FATAL_ERROR "BitForge game-source does not exist: ${bitforge_project_game_source}")
    endif()
    if(NOT bitforge_project_source_roots)
        message(FATAL_ERROR "A packaged BitForge project requires at least one source-root")
    endif()
    list(LENGTH bitforge_project_targets bitforge_project_target_count)
    if(bitforge_project_target_count GREATER 1)
        message(FATAL_ERROR "BitForge project repeats its target record")
    elseif(bitforge_project_target_count EQUAL 1)
        list(GET bitforge_project_targets 0 bitforge_project_target)
        string(TOLOWER "${bitforge_project_target}" bitforge_project_target_lower)
        string(TOLOWER "${CMAKE_SYSTEM_NAME}" bitforge_system_lower)
        if(NOT bitforge_project_target_lower STREQUAL bitforge_system_lower)
            message(FATAL_ERROR "Project target '${bitforge_project_target}' does not match this ${CMAKE_SYSTEM_NAME} build")
        endif()
    endif()
    list(LENGTH bitforge_project_outputs bitforge_project_output_count)
    if(bitforge_project_output_count GREATER 1)
        message(FATAL_ERROR "BitForge project repeats its output record")
    endif()

    set(bitforge_project_sources)
    foreach(source_root IN LISTS bitforge_project_source_roots)
        get_filename_component(source_root "${source_root}" ABSOLUTE BASE_DIR "${bitforge_project_root}")
        if(NOT IS_DIRECTORY "${source_root}")
            message(FATAL_ERROR "BitForge project source-root does not exist: ${source_root}")
        endif()
        file(GLOB_RECURSE root_sources CONFIGURE_DEPENDS LIST_DIRECTORIES false "${source_root}/*.bf")
        list(APPEND bitforge_project_sources ${root_sources})
    endforeach()
    list(REMOVE_DUPLICATES bitforge_project_sources)
    if(NOT bitforge_project_sources)
        message(FATAL_ERROR "BitForge project has no .bf graph sources")
    endif()

    string(REGEX REPLACE "[^A-Za-z0-9._-]+" "_" bitforge_project_output_name "${bitforge_project_name}")
    set(bitforge_project_generated "${CMAKE_CURRENT_BINARY_DIR}/BitForgeProject")
    add_custom_command(
        OUTPUT "${bitforge_project_generated}/BitForgeGraphs.cpp" "${bitforge_project_generated}/BitForgeGraphs.h"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${bitforge_project_generated}"
        COMMAND bitforge compile "${BITFORGE_PROJECT_FILE}" "${bitforge_project_generated}"
        DEPENDS bitforge "${BITFORGE_PROJECT_FILE}" ${bitforge_project_sources}
        VERBATIM
    )
    add_library(BitForgeProjectCode STATIC EXCLUDE_FROM_ALL "${bitforge_project_generated}/BitForgeGraphs.cpp")
    target_include_directories(BitForgeProjectCode PUBLIC Runtime "${bitforge_project_generated}")
    target_compile_features(BitForgeProjectCode PUBLIC cxx_std_20)
    bitforge_enable_exceptions(BitForgeProjectCode)

    add_executable(BitForgeProjectGame EXCLUDE_FROM_ALL
        "${bitforge_project_game_source}")
    target_include_directories(BitForgeProjectGame PRIVATE "${bitforge_project_generated}")
    target_link_libraries(BitForgeProjectGame PRIVATE BitForgeProjectCode BitForgeScriptWorld BitForgeNativeModules WickedEngine)
    target_compile_features(BitForgeProjectGame PRIVATE cxx_std_20)
    bitforge_enable_exceptions(BitForgeProjectGame)
    set(bitforge_project_native_targets BitForgeNativeModules BitForgeProjectCode BitForgeProjectGame)
    if(NOT bitforge_project_native_optimization STREQUAL "default")
        if(MSVC)
            if(bitforge_project_native_optimization STREQUAL "speed")
                set(bitforge_project_optimization_flag /O2)
            else()
                set(bitforge_project_optimization_flag /O1)
            endif()
        elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
            if(bitforge_project_native_optimization STREQUAL "speed")
                set(bitforge_project_optimization_flag -O3)
            else()
                set(bitforge_project_optimization_flag -Os)
            endif()
        else()
            message(FATAL_ERROR "BitForge native.optimization is not mapped for ${CMAKE_CXX_COMPILER_ID}")
        endif()
        foreach(target IN LISTS bitforge_project_native_targets)
            target_compile_options(${target} PRIVATE "${bitforge_project_optimization_flag}")
        endforeach()
    endif()
    if(bitforge_project_native_lto STREQUAL "on")
        include(CheckIPOSupported)
        check_ipo_supported(RESULT bitforge_ipo_supported OUTPUT bitforge_ipo_error LANGUAGES CXX)
        if(NOT bitforge_ipo_supported)
            message(FATAL_ERROR "BitForge project requested native.lto=on, but IPO is unavailable: ${bitforge_ipo_error}")
        endif()
        foreach(target IN LISTS bitforge_project_native_targets)
            set_property(TARGET ${target} PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
        endforeach()
    endif()
    set_target_properties(BitForgeProjectGame PROPERTIES OUTPUT_NAME "${bitforge_project_output_name}")
    if(WICKED_TESTS)
        set_target_properties(BitForgeProjectGame PROPERTIES EXCLUDE_FROM_ALL FALSE)
    endif()

    install(TARGETS BitForgeProjectGame RUNTIME DESTINATION bin COMPONENT BitForgeProject EXCLUDE_FROM_ALL)
    if(WICKED_DYNAMIC_LIBRARY)
        install(TARGETS WickedEngine
            LIBRARY DESTINATION bin RUNTIME DESTINATION bin COMPONENT BitForgeProject EXCLUDE_FROM_ALL)
    endif()
    install(FILES "${PROJECT_SOURCE_DIR}/LICENSE.txt" "${PROJECT_SOURCE_DIR}/third_party_software.txt"
        DESTINATION share/doc/${bitforge_project_output_name} COMPONENT BitForgeProject EXCLUDE_FROM_ALL)
    set(bitforge_content_names)
    set(bitforge_content_root_paths)
    set(bitforge_project_content_manifest "bitforge-content-manifest 1\n")
    set(bitforge_project_asset_ids)
    foreach(content_root IN LISTS bitforge_project_content_roots)
        get_filename_component(content_root "${content_root}" ABSOLUTE BASE_DIR "${bitforge_project_root}")
        if(NOT IS_DIRECTORY "${content_root}")
            message(FATAL_ERROR "BitForge project content-root does not exist: ${content_root}")
        endif()
        get_filename_component(content_name "${content_root}" NAME)
        if(content_name IN_LIST bitforge_content_names)
            message(FATAL_ERROR "BitForge project has content-root directories with duplicate names: ${content_name}")
        endif()
        list(APPEND bitforge_content_names "${content_name}")
        file(REAL_PATH "${content_root}" content_root_real)
        list(APPEND bitforge_content_root_paths "${content_root_real}")
        install(DIRECTORY "${content_root}/" DESTINATION "Content/${content_name}" COMPONENT BitForgeProject)
    endforeach()
    foreach(asset_record IN LISTS bitforge_project_asset_records)
        if(NOT asset_record MATCHES "^asset ([1-9][0-9]*) \"([^\"]+)\"$")
            message(FATAL_ERROR "Malformed asset record in ${BITFORGE_PROJECT_FILE}: ${asset_record}")
        endif()
        set(asset_id "${CMAKE_MATCH_1}")
        set(asset_path "${CMAKE_MATCH_2}")
        if(asset_id IN_LIST bitforge_project_asset_ids)
            message(FATAL_ERROR "BitForge project repeats asset ID ${asset_id}")
        endif()
        if(IS_ABSOLUTE "${asset_path}" OR asset_path MATCHES ";")
            message(FATAL_ERROR "BitForge project asset path must be relative and cannot contain semicolons: ${asset_path}")
        endif()
        list(APPEND bitforge_project_asset_ids "${asset_id}")
        get_filename_component(asset_requested "${asset_path}" ABSOLUTE BASE_DIR "${bitforge_project_root}")
        if(NOT EXISTS "${asset_requested}" OR IS_DIRECTORY "${asset_requested}")
            message(FATAL_ERROR "BitForge project asset does not exist: ${asset_path}")
        endif()
        file(REAL_PATH "${asset_requested}" asset_real)
        set(asset_package_path "")
        set(content_index 0)
        foreach(content_root_real IN LISTS bitforge_content_root_paths)
            list(GET bitforge_content_names ${content_index} content_name)
            file(RELATIVE_PATH asset_relative "${content_root_real}" "${asset_real}")
            if(NOT IS_ABSOLUTE "${asset_relative}" AND
                NOT "${asset_relative}" STREQUAL ".." AND
                NOT "${asset_relative}" MATCHES "^\\.\\./")
                set(asset_package_path "${content_name}/${asset_relative}")
                break()
            endif()
            math(EXPR content_index "${content_index} + 1")
        endforeach()
        if(asset_package_path STREQUAL "")
            message(FATAL_ERROR "BitForge project asset must resolve inside a configured content-root: ${asset_path}")
        endif()
        string(REPLACE "\\" "/" asset_package_path "${asset_package_path}")
        string(APPEND bitforge_project_content_manifest "asset ${asset_id} \"${asset_package_path}\"\n")
    endforeach()
    if(bitforge_project_asset_records)
        set(bitforge_project_content_manifest_file "${bitforge_project_generated}/Content/BitForgeContent.bfmanifest")
        file(MAKE_DIRECTORY "${bitforge_project_generated}/Content")
        file(WRITE "${bitforge_project_content_manifest_file}" "${bitforge_project_content_manifest}")
        install(FILES "${bitforge_project_content_manifest_file}"
            DESTINATION Content COMPONENT BitForgeProject EXCLUDE_FROM_ALL)
    endif()
    if(bitforge_project_output_count EQUAL 1)
        list(GET bitforge_project_outputs 0 bitforge_project_output)
        get_filename_component(bitforge_package_base "${bitforge_project_output}" ABSOLUTE BASE_DIR "${bitforge_project_root}")
    else()
        set(bitforge_package_base "${CMAKE_CURRENT_BINARY_DIR}/packages")
    endif()
    set(bitforge_project_package_prefix "${bitforge_package_base}/$<CONFIG>/${bitforge_project_output_name}")
    if(WICKED_TESTS AND bitforge_project_asset_records)
        add_executable(BitForgeProjectContentPackageTest Tests/ProjectContentPackageTest.cpp)
        target_link_libraries(BitForgeProjectContentPackageTest PRIVATE BitForgeScriptWorld)
        bitforge_enable_exceptions(BitForgeProjectContentPackageTest)
        list(GET bitforge_project_asset_records 0 first_asset_record)
        if(NOT first_asset_record MATCHES "^asset ([1-9][0-9]*) \"([^\"]+)\"$")
            message(FATAL_ERROR "Malformed asset record in ${BITFORGE_PROJECT_FILE}: ${first_asset_record}")
        endif()
        set(bitforge_first_project_asset_id "${CMAKE_MATCH_1}")
        add_custom_target(BitForgePackageProject
            COMMAND ${CMAKE_COMMAND} --install "${CMAKE_BINARY_DIR}"
                --config "$<CONFIG>" --component BitForgeProject
                --prefix "${bitforge_project_package_prefix}"
            COMMAND $<TARGET_FILE:BitForgeProjectContentPackageTest>
                "${bitforge_project_package_prefix}/Content/BitForgeContent.bfmanifest"
                "${bitforge_first_project_asset_id}"
            DEPENDS BitForgeProjectGame BitForgeProjectContentPackageTest
            VERBATIM
        )
    else()
        add_custom_target(BitForgePackageProject
            COMMAND ${CMAKE_COMMAND} --install "${CMAKE_BINARY_DIR}"
                --config "$<CONFIG>" --component BitForgeProject
                --prefix "${bitforge_project_package_prefix}"
            DEPENDS BitForgeProjectGame
            VERBATIM
        )
    endif()

    if(WICKED_TESTS AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_NM AND CMAKE_READELF)
        add_test(NAME BitForgeProjectGameDependencies
            COMMAND ${CMAKE_COMMAND}
                "-DNM=${CMAKE_NM}" "-DREADELF=${CMAKE_READELF}"
                "-DARTIFACT=$<TARGET_FILE:BitForgeProjectGame>"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/Tests/CheckNativePackage.cmake")
    endif()
    if(WICKED_TESTS)
        add_test(NAME BitForgeProjectNativeModuleVM
            COMMAND bitforge test "${BITFORGE_PROJECT_FILE}"
                6187382519971469249 6187382519971469260 7)
        add_test(NAME BitForgeProjectNativeModulePropertyVM
            COMMAND bitforge test "${BITFORGE_PROJECT_FILE}"
                6187382519971469249 6187382519971469280 3 3)
        add_test(NAME BitForgeProjectNativeModuleQueryVM
            COMMAND bitforge test "${BITFORGE_PROJECT_FILE}"
                6187382519971469249 6187382519971469310 1)
        add_test(NAME BitForgeProjectNativeModuleEntityQueryVM
            COMMAND bitforge test "${BITFORGE_PROJECT_FILE}"
                6187382519971469249 6187382519971469470 1)
        add_test(NAME BitForgeProjectNativeModuleObjectQueryVM
            COMMAND bitforge test "${BITFORGE_PROJECT_FILE}"
                6187382519971469249 6187382519971469330 valid)
        add_test(NAME BitForgeProjectNativeModuleObjectBindingVM
            COMMAND bitforge test "${BITFORGE_PROJECT_FILE}"
                6187382519971469249 6187382519971469350 true)
        add_test(NAME BitForgeProjectNativeModuleObjectNullArgumentVM
            COMMAND bitforge test "${BITFORGE_PROJECT_FILE}"
                6187382519971469249 6187382519971469400 false null)
        add_test(NAME BitForgeProjectNativeModuleObjectSelfArgumentVM
            COMMAND bitforge test "${BITFORGE_PROJECT_FILE}"
                6187382519971469249 6187382519971469400 true self)
        add_test(NAME BitForgeProjectNativeModuleStringVM
            COMMAND bitforge test "${BITFORGE_PROJECT_FILE}"
                6187382519971469249 6187382519971469420 "campaign!")
        add_test(NAME BitForgeProjectNativeModuleOverloadVM
            COMMAND bitforge test "${BITFORGE_PROJECT_FILE}"
                6187382519971469249 6187382519971469440 4)
        add_test(NAME BitForgeProjectNativeModuleGame COMMAND BitForgeProjectGame)
    endif()
endif()

add_executable(BitForgeNativeDemo EXCLUDE_FROM_ALL "${bitforge_sample_dir}/NativeGame.cpp")
target_link_libraries(BitForgeNativeDemo PRIVATE BitForgeNativeDemoCode BitForgeScriptWorld BitForgeNativeModules)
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
    target_link_libraries(BitForgeScriptDebug PUBLIC BitForgeScriptVM BitForgeScriptTasks PRIVATE
        BitForgeScriptCppBackend BitForgeScriptWorld WickedEngine ${CMAKE_DL_LIBS})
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
target_link_libraries(BitForgeGraphDocument PUBLIC BitForgeScriptSource PRIVATE BitForgeScriptCompiler)
bitforge_enable_exceptions(BitForgeGraphDocument)

if(WICKED_TESTS)
    add_executable(BitForgeGraphDocumentTest Tests/GraphDocumentTest.cpp)
    target_link_libraries(BitForgeGraphDocumentTest PRIVATE BitForgeGraphDocument BitForgeScriptCompiler)
    bitforge_enable_exceptions(BitForgeGraphDocumentTest)
    add_test(NAME BitForgeGraphDocumentTest COMMAND BitForgeGraphDocumentTest
        "${bitforge_sample_dir}/Source/Answer.bf")
endif()
