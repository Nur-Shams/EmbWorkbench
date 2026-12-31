cmake_minimum_required(VERSION 3.24)

project(EmbWorkbench
    VERSION 0.3.0
    DESCRIPTION "Multipurpose Embedded Development Workbench"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Target Qt 6.10.3 (and compatible 6.10+ releases)
find_package(Qt6 6.10 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    SerialPort
    Network
    PrintSupport
    Svg
    SvgWidgets
    OpenGLWidgets
    Qml
)

find_package(Qt6 6.10 QUIET COMPONENTS Test)

# Eigen 3.4 header-only linear algebra & DSP library (system package or FetchContent)
find_package(Eigen3 3.4 QUIET NO_MODULE)
if(NOT Eigen3_FOUND)
    include(FetchContent)
    FetchContent_Declare(
        eigen
        URL https://gitlab.com/libeigen/eigen/-/archive/3.4.0/eigen-3.4.0.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_GetProperties(eigen)
    if(NOT eigen_POPULATED)
        FetchContent_Populate(eigen)
    endif()
    add_library(Eigen3::Eigen INTERFACE IMPORTED)
    set_target_properties(Eigen3::Eigen PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${eigen_SOURCE_DIR}"
    )
endif()

qt_standard_project_setup()

# ---------------------------------------------------------------------------
# Third-party: QCustomPlot 2.1.1 (compiled from source against Qt 6.10.3)
# ---------------------------------------------------------------------------
add_library(qcustomplot STATIC
    third_party/qcustomplot/qcustomplot.h
    third_party/qcustomplot/qcustomplot.cpp
)
target_include_directories(qcustomplot PUBLIC third_party/qcustomplot)
target_link_libraries(qcustomplot PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::PrintSupport
)
target_compile_options(qcustomplot PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wno-deprecated-declarations -Wno-unused-parameter>
)

# ---------------------------------------------------------------------------
# Pure C++20 DSP Library powered by Eigen 3.4 (GUI-independent, zero Qt deps)
# ---------------------------------------------------------------------------
add_library(emb_dsp STATIC
    src/dsp/FilterDesign.h
    src/dsp/FilterDesign.cpp
    src/dsp/FftEngine.h
    src/dsp/FftEngine.cpp
    src/dsp/AudioDsp.h
    src/dsp/AudioDsp.cpp
)
target_include_directories(emb_dsp PUBLIC src)
target_link_libraries(emb_dsp PUBLIC Eigen3::Eigen)

# ---------------------------------------------------------------------------
# Core Library: RingBuffer, DataBus, Control Protocol, Decoders, Transports,
# MQTT 3.1.1 Client, Network Finder, and Node Flow Engine
# ---------------------------------------------------------------------------
add_library(emb_core STATIC
    src/core/RingBuffer.h
    src/core/DataBus.h
    src/core/DataBus.cpp
    src/core/ModuleInterface.h
    src/core/EmbeddedControlProtocol.h
    src/core/EmbeddedControlProtocol.cpp

    src/decoders/IDecoder.h
    src/decoders/AsciiKvDecoder.h
    src/decoders/AsciiKvDecoder.cpp
    src/decoders/JsonDecoder.h
    src/decoders/JsonDecoder.cpp
    src/decoders/BinaryFrameDecoder.h
    src/decoders/BinaryFrameDecoder.cpp

    src/transports/ITransport.h
    src/transports/SerialTransport.h
    src/transports/SerialTransport.cpp
    src/transports/TcpTransport.h
    src/transports/TcpTransport.cpp
    src/transports/UdpTransport.h
    src/transports/UdpTransport.cpp
    src/transports/TransportManager.h
    src/transports/TransportManager.cpp
    src/transports/NetworkFinder.h
    src/transports/NetworkFinder.cpp
    src/transports/MqttClient.h
    src/transports/MqttClient.cpp

    src/nodes/NodeGraph.h
    src/nodes/NodeGraph.cpp
)
target_include_directories(emb_core PUBLIC src)
target_link_libraries(emb_core PUBLIC
    emb_dsp
    Qt6::Core
    Qt6::SerialPort
    Qt6::Network
    Qt6::Qml
)

# ---------------------------------------------------------------------------
# GUI Application: Qt Creator-Style Frameless Workbench & Unified Modes
# ---------------------------------------------------------------------------
qt_add_executable(EmbWorkbench
    src/app/main.cpp
    src/app/ThemeManager.h
    src/app/ThemeManager.cpp
    src/app/ActivityBar.h
    src/app/ActivityBar.cpp
    src/app/WorkbenchWindow.h
    src/app/WorkbenchWindow.cpp

    src/widgets/CodeEditor.h
    src/widgets/CodeEditor.cpp
    src/widgets/Highlighter.h
    src/widgets/Highlighter.cpp

    src/views/ConnectChartView.h
    src/views/ConnectChartView.cpp
    src/views/ConnectionsView.h
    src/views/ConnectionsView.cpp
    src/views/ChartView.h
    src/views/ChartView.cpp
    src/views/MqttView.h
    src/views/MqttView.cpp
    src/views/FilterLabView.h
    src/views/FilterLabView.cpp
    src/views/DfsdmAudioView.h
    src/views/DfsdmAudioView.cpp
    src/views/LogsReplayView.h
    src/views/LogsReplayView.cpp
    src/views/TerminalPanel.h
    src/views/TerminalPanel.cpp

    src/nodes/NodeEditorView.h
    src/nodes/NodeEditorView.cpp
    src/dashboard/DashboardView.h
    src/dashboard/DashboardView.cpp

    resources/resources.qrc
)

target_include_directories(EmbWorkbench PRIVATE src)
target_link_libraries(EmbWorkbench PRIVATE
    emb_core
    emb_dsp
    qcustomplot
    Qt6::Widgets
    Qt6::Svg
    Qt6::SvgWidgets
    Qt6::OpenGLWidgets
)

target_compile_options(emb_dsp PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
target_compile_options(emb_core PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
target_compile_options(EmbWorkbench PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

if(WIN32)
    target_sources(EmbWorkbench PRIVATE resources/app.rc)
    target_compile_definitions(qcustomplot PRIVATE _USE_MATH_DEFINES NOMINMAX)
    target_compile_definitions(emb_dsp PRIVATE _USE_MATH_DEFINES NOMINMAX)
    target_compile_definitions(emb_core PRIVATE _USE_MATH_DEFINES NOMINMAX)
    target_compile_definitions(EmbWorkbench PRIVATE _USE_MATH_DEFINES NOMINMAX)
endif()

set_target_properties(EmbWorkbench PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
)

# ---------------------------------------------------------------------------
# Unit Tests (Core, DSP/Eigen, MQTT & Node Flow)
# ---------------------------------------------------------------------------
if(Qt6Test_FOUND)
    enable_testing()

    add_executable(test_emb_core tests/test_core.cpp)
    target_link_libraries(test_emb_core PRIVATE emb_core Qt6::Test)
    add_test(NAME EmbCoreTests COMMAND test_emb_core)

    add_executable(test_emb_dsp tests/test_dsp.cpp)
    target_link_libraries(test_emb_dsp PRIVATE emb_dsp emb_core Qt6::Test)
    add_test(NAME EmbDspTests COMMAND test_emb_dsp)

    add_executable(test_emb_mqtt_nodes tests/test_mqtt_nodes.cpp)
    target_link_libraries(test_emb_mqtt_nodes PRIVATE emb_core Qt6::Test)
    add_test(NAME EmbMqttAndNodesTests COMMAND test_emb_mqtt_nodes)
endif()
