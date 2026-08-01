cmake_minimum_required(VERSION 3.24)

project(
    T_Caret
    VERSION 0.1.0
    DESCRIPTION "The T_Caret language toolchain and Vulkan rendering engine"
    LANGUAGES CXX
)

include(CTest)
include(GNUInstallDirs)

option(T_CARET_BUILD_ENGINE "Build the Vulkan rendering engine" ON)
option(T_CARET_BUILD_BROWSER "Build the native T_Caret document browser" ON)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

function(t_caret_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /Zc:preprocessor)
    else()
        target_compile_options(
            ${target}
            PRIVATE
                -Wall
                -Wextra
                -Wpedantic
                -Wconversion
                -Wsign-conversion
        )
    endif()
endfunction()

add_library(t_caret_compiler STATIC)
add_library(TCaret::Compiler ALIAS t_caret_compiler)
set_target_properties(t_caret_compiler PROPERTIES EXPORT_NAME Compiler)
target_sources(
    t_caret_compiler
    PRIVATE
        compiler/src/document.cpp
        compiler/src/lexer.cpp
        compiler/src/script.cpp
    PUBLIC
        FILE_SET HEADERS
        BASE_DIRS compiler/include
        FILES
            compiler/include/t_caret/compiler/document.hpp
            compiler/include/t_caret/compiler/lexer.hpp
            compiler/include/t_caret/compiler/script.hpp
)
target_compile_features(t_caret_compiler PUBLIC cxx_std_23)
t_caret_enable_warnings(t_caret_compiler)

install(
    TARGETS t_caret_compiler
    EXPORT TCaretTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    FILE_SET HEADERS DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

if(T_CARET_BUILD_ENGINE)
    find_package(Vulkan 1.2 REQUIRED)

    add_library(t_caret_engine STATIC)
    add_library(TCaret::Engine ALIAS t_caret_engine)
    set_target_properties(t_caret_engine PROPERTIES EXPORT_NAME Engine)
    target_sources(
        t_caret_engine
        PRIVATE
            engine/src/vulkan/renderer.cpp
        PUBLIC
            FILE_SET HEADERS
            BASE_DIRS engine/include
            FILES engine/include/t_caret/engine/renderer.hpp
    )
    target_compile_features(t_caret_engine PUBLIC cxx_std_23)
    target_link_libraries(t_caret_engine PUBLIC Vulkan::Vulkan)
    t_caret_enable_warnings(t_caret_engine)

    if(T_CARET_BUILD_BROWSER)
        find_package(glfw3 3.4 CONFIG REQUIRED)
        if(NOT Vulkan_GLSLC_EXECUTABLE)
            message(FATAL_ERROR "glslc is required to build the T_Caret browser shaders")
        endif()

        set(T_CARET_SHADER_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/shaders")
        set(T_CARET_VERTEX_SHADER "${T_CARET_SHADER_DIRECTORY}/ui.vert.spv")
        set(T_CARET_FRAGMENT_SHADER "${T_CARET_SHADER_DIRECTORY}/ui.frag.spv")
        set(T_CARET_3D_VERTEX_SHADER "${T_CARET_SHADER_DIRECTORY}/scene3d.vert.spv")
        set(T_CARET_3D_FRAGMENT_SHADER "${T_CARET_SHADER_DIRECTORY}/scene3d.frag.spv")
        add_custom_command(
            OUTPUT ${T_CARET_VERTEX_SHADER}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${T_CARET_SHADER_DIRECTORY}
            COMMAND ${Vulkan_GLSLC_EXECUTABLE} -o ${T_CARET_VERTEX_SHADER}
                    ${CMAKE_CURRENT_SOURCE_DIR}/engine/shaders/ui.vert
            DEPENDS engine/shaders/ui.vert
            VERBATIM
        )
        add_custom_command(
            OUTPUT ${T_CARET_FRAGMENT_SHADER}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${T_CARET_SHADER_DIRECTORY}
            COMMAND ${Vulkan_GLSLC_EXECUTABLE} -o ${T_CARET_FRAGMENT_SHADER}
                    ${CMAKE_CURRENT_SOURCE_DIR}/engine/shaders/ui.frag
            DEPENDS engine/shaders/ui.frag
            VERBATIM
        )
        add_custom_command(
            OUTPUT ${T_CARET_3D_VERTEX_SHADER}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${T_CARET_SHADER_DIRECTORY}
            COMMAND ${Vulkan_GLSLC_EXECUTABLE} -o ${T_CARET_3D_VERTEX_SHADER}
                    ${CMAKE_CURRENT_SOURCE_DIR}/engine/shaders/scene3d.vert
            DEPENDS engine/shaders/scene3d.vert
            VERBATIM
        )
        add_custom_command(
            OUTPUT ${T_CARET_3D_FRAGMENT_SHADER}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${T_CARET_SHADER_DIRECTORY}
            COMMAND ${Vulkan_GLSLC_EXECUTABLE} -o ${T_CARET_3D_FRAGMENT_SHADER}
                    ${CMAKE_CURRENT_SOURCE_DIR}/engine/shaders/scene3d.frag
            DEPENDS engine/shaders/scene3d.frag
            VERBATIM
        )
        add_custom_target(
            t_caret_shaders
            DEPENDS
                ${T_CARET_VERTEX_SHADER}
                ${T_CARET_FRAGMENT_SHADER}
                ${T_CARET_3D_VERTEX_SHADER}
                ${T_CARET_3D_FRAGMENT_SHADER}
        )

        target_sources(
            t_caret_engine
            PRIVATE engine/src/windowing/browser.cpp
            PUBLIC
                FILE_SET HEADERS
                BASE_DIRS engine/include
                FILES engine/include/t_caret/engine/browser.hpp
        )
        target_link_libraries(t_caret_engine PRIVATE glfw)
        if(WIN32)
            target_link_libraries(t_caret_engine PRIVATE gdiplus)
        endif()

        add_executable(t_caret_browser apps/browser_main.cpp)
        add_dependencies(t_caret_browser t_caret_shaders)
        target_link_libraries(t_caret_browser PRIVATE TCaret::Compiler TCaret::Engine)
        target_compile_definitions(
            t_caret_browser
            PRIVATE
                T_CARET_SHADER_DIRECTORY="${T_CARET_SHADER_DIRECTORY}"
                T_CARET_EXAMPLE_DOCUMENT="${CMAKE_CURRENT_SOURCE_DIR}/examples/vulkan_3d.tc"
        )
        t_caret_enable_warnings(t_caret_browser)
        install(TARGETS t_caret_browser RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
        install(FILES ${T_CARET_VERTEX_SHADER} ${T_CARET_FRAGMENT_SHADER}
                      ${T_CARET_3D_VERTEX_SHADER} ${T_CARET_3D_FRAGMENT_SHADER}
                DESTINATION ${CMAKE_INSTALL_BINDIR}/shaders)
    endif()

    install(
        TARGETS t_caret_engine
        EXPORT TCaretTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        FILE_SET HEADERS DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )

    if(BUILD_TESTING)
        add_executable(t_caret_renderer_smoke_tests tests/renderer_smoke_tests.cpp)
        target_link_libraries(t_caret_renderer_smoke_tests PRIVATE TCaret::Engine)
        t_caret_enable_warnings(t_caret_renderer_smoke_tests)

        add_test(NAME engine.renderer_smoke COMMAND t_caret_renderer_smoke_tests)
    endif()
endif()

if(BUILD_TESTING)
    add_executable(t_caret_lexer_tests tests/lexer_tests.cpp)
    target_link_libraries(t_caret_lexer_tests PRIVATE TCaret::Compiler)
    t_caret_enable_warnings(t_caret_lexer_tests)

    add_test(NAME compiler.lexer COMMAND t_caret_lexer_tests)

    add_executable(t_caret_document_parser_tests tests/document_parser_tests.cpp)
    target_link_libraries(t_caret_document_parser_tests PRIVATE TCaret::Compiler)
    t_caret_enable_warnings(t_caret_document_parser_tests)
    add_test(NAME compiler.document_parser COMMAND t_caret_document_parser_tests)

    add_executable(t_caret_script_tests tests/script_tests.cpp)
    target_link_libraries(t_caret_script_tests PRIVATE TCaret::Compiler)
    t_caret_enable_warnings(t_caret_script_tests)
    add_test(NAME compiler.script COMMAND t_caret_script_tests)

    if(T_CARET_BUILD_ENGINE AND T_CARET_BUILD_BROWSER)
        add_test(NAME engine.browser_smoke
                 COMMAND t_caret_browser --hidden --frames=3
                         ${CMAKE_CURRENT_SOURCE_DIR}/examples/vulkan_3d.tc)
        add_test(NAME engine.font_showcase_smoke
                 COMMAND t_caret_browser --hidden --frames=2
                         ${CMAKE_CURRENT_SOURCE_DIR}/examples/font_showcase.tc)
        add_test(NAME engine.counter_smoke
                 COMMAND t_caret_browser --hidden --frames=2
                         ${CMAKE_CURRENT_SOURCE_DIR}/examples/counter.tc)
    endif()
endif()

install(
    EXPORT TCaretTargets
    NAMESPACE TCaret::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/TCaret
)
