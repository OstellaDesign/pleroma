cmake_minimum_required(VERSION 3.21)
project(Pleroma LANGUAGES CXX C)

include("${CMAKE_CURRENT_SOURCE_DIR}/../../CORE/cmake/armistice_source_config.cmake")

include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(PLEROMA_STATIC "Build with static Qt6" OFF)

if(PLEROMA_STATIC)
    armistice_select_qt(TRUE)
    set(QT_SKIP_AUTO_PLUGIN_INCLUSION TRUE)
else()
    armistice_select_qt(FALSE)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets OpenGL OpenGLWidgets)
armistice_capture_qt_prefix()

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../CORE ${CMAKE_BINARY_DIR}/armistice_core)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../CORE/cmake/armistice_qa_strict.cmake)

set(PLEROMA_SOURCES
    src/main.cpp
    src/solutor_studio.cpp
    src/pleroma_canvas.cpp
    src/pleroma_render_worker.cpp
    src/pleroma_engine.cpp
    src/pleroma_export.cpp
    src/pleroma_palette.cpp
    src/pleroma_preset_store.cpp
)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../CORE/cmake/armistice_app_icon.cmake)
armistice_app_icon(pleroma PLEROMA_RC)
add_executable(pleroma WIN32 ${PLEROMA_SOURCES} ${PLEROMA_RC})
qt_add_resources(pleroma pleroma_icon PREFIX "/pleroma" BASE "${ARMISTICE_ICO_DIR}" FILES "${ARMISTICE_ICO_DIR}/pleroma.ico")

target_include_directories(pleroma PRIVATE
    src
    ${CMAKE_CURRENT_SOURCE_DIR}/../../CORE/include
)

if(PLEROMA_STATIC)
    target_compile_definitions(pleroma PRIVATE QT_STATICPLUGIN)
    target_link_libraries(pleroma PRIVATE
        armistice_core
        Qt6::OpenGL Qt6::OpenGLWidgets
        opengl32 dwmapi
    )
    set_property(TARGET pleroma PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
    set_property(TARGET armistice_core PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
    set_property(TARGET armistice_engine PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")

    set(QTS "${ARMISTICE_QT_ROOT}")
    target_link_options(pleroma PRIVATE
        /WHOLEARCHIVE:${QTS}/plugins/platforms/qwindows.lib
        /WHOLEARCHIVE:${QTS}/plugins/styles/qmodernwindowsstyle.lib
        /WHOLEARCHIVE:${QTS}/plugins/imageformats/qico.lib
    )
    target_link_libraries(pleroma PRIVATE
        ${QTS}/plugins/platforms/qwindows.lib
        ${QTS}/plugins/styles/qmodernwindowsstyle.lib
        ${QTS}/plugins/imageformats/qico.lib
        ${QTS}/lib/Qt6BundledFreetype.lib
        ${QTS}/lib/Qt6BundledHarfbuzz.lib
        ${QTS}/lib/Qt6BundledLibpng.lib
        ${QTS}/lib/Qt6BundledZLIB.lib
        ${QTS}/lib/Qt6BundledPcre2.lib
        winspool uxtheme imm32 winmm d3d11 dxgi dxguid dwrite
        uiautomationcore shcore shlwapi setupapi d3d9 wtsapi32 mscms
    )
else()
    target_link_libraries(pleroma PRIVATE
        armistice_core
        Qt6::OpenGL Qt6::OpenGLWidgets
        opengl32 dwmapi
    )
endif()

target_compile_definitions(pleroma PRIVATE NOMINMAX)

target_compile_options(pleroma PRIVATE
    /Zc:__cplusplus /permissive- /W3 /utf-8 /O2 /fp:fast
)

armistice_enable_strict_qa(armistice_core)
armistice_enable_strict_qa(pleroma)

if(BUILD_TESTING)
    add_executable(pleroma_render_worker_test
        tests/pleroma_render_worker_test.cpp
        src/pleroma_render_worker.cpp
        src/pleroma_engine.cpp
        src/pleroma_export.cpp
        src/pleroma_palette.cpp
        src/pleroma_preset_store.cpp
    )
    target_include_directories(pleroma_render_worker_test PRIVATE
        src
        ${CMAKE_CURRENT_SOURCE_DIR}/../../CORE/include
    )
    target_link_libraries(pleroma_render_worker_test PRIVATE
        armistice_core Qt6::Core Qt6::Gui)
    target_compile_definitions(pleroma_render_worker_test PRIVATE NOMINMAX)
    target_compile_options(pleroma_render_worker_test PRIVATE
        /Zc:__cplusplus /permissive- /W3 /utf-8 /O2)
    if(PLEROMA_STATIC)
        set_property(TARGET pleroma_render_worker_test PROPERTY
            MSVC_RUNTIME_LIBRARY "MultiThreaded")
    endif()
    armistice_enable_strict_qa(pleroma_render_worker_test)
    add_test(NAME pleroma.render_worker_contract
             COMMAND pleroma_render_worker_test)
    set_tests_properties(pleroma.render_worker_contract PROPERTIES
        TIMEOUT 45
        ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:${ARMISTICE_QT_ROOT}/bin")
endif()

# NOTE: OpenMP intentionally disabled. /openmp:llvm links libomp140.x86_64.dll
# which breaks onefile distribution on naked Windows. Parallel loops use
# armistice::parallel_for (std::thread-based, see armistice/armistice_parallel.h).
