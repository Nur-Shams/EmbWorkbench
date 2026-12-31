cmake_minimum_required(VERSION 3.24)

project(EmbWorkbench
    VERSION 2.0.0
    DESCRIPTION "Multipurpose Embedded Development Workbench (evolved from QtSerialMonitor)"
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
)

find_package(Qt6 6.10 QUIET COMPONENTS Test)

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
# Suppress third-party deprecation warnings from QCustomPlot 2.1.1 under Qt 6.10
target_compile_options(qcustomplot PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wno-deprecated-declarations -Wno-unused-parameter>
)

# ---------------------------------------------------------------------------
# Core Library: RingBuffer, DataBus, Decoders, Threaded Transports
# (GUI-independent so unit tests and future headless tools can link cleanly)
# ---------------------------------------------------------------------------
add_library(emb_core STATIC
    src/core/RingBuffer.h
    src/core/DataBus.h
    src/core/DataBus.cpp
    src/core/ModuleInterface.h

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
)
target_include_directories(emb_core PUBLIC src)
target_link_libraries(emb_core PUBLIC
    Qt6::Core
    Qt6::SerialPort
    Qt6::Network
)

# ---------------------------------------------------------------------------
# GUI Application: VS Code-Style Workbench Shell & Views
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

    src/views/ConnectionsView.h
    src/views/ConnectionsView.cpp
    src/views/ChartView.h
    src/views/ChartView.cpp
    src/views/TerminalPanel.h
    src/views/TerminalPanel.cpp
    src/views/PlaceholderView.h
    src/views/PlaceholderView.cpp

    resources/resources.qrc
)

target_include_directories(EmbWorkbench PRIVATE src)
target_link_libraries(EmbWorkbench PRIVATE
    emb_core
    qcustomplot
    Qt6::Widgets
    Qt6::Svg
    Qt6::SvgWidgets
    Qt6::OpenGLWidgets
)

set_target_properties(EmbWorkbench PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
)

# ---------------------------------------------------------------------------
# Unit Tests
# ---------------------------------------------------------------------------
if(Qt6Test_FOUND)
    enable_testing()
    add_executable(test_emb_core tests/test_core.cpp)
    target_link_libraries(test_emb_core PRIVATE emb_core Qt6::Test)
    add_test(NAME EmbCoreTests COMMAND test_emb_core)
endif()
