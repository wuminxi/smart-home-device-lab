cmake_minimum_required(VERSION 3.21)
project(SmartHomeDeviceLab VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Network Sql Charts Concurrent)
qt_standard_project_setup()

add_library(shcommon STATIC
    common/protocol.h   common/protocol.cpp
    common/devicespec.h common/devicespec.cpp
    common/framer.h     common/framer.cpp
    common/applog.h     common/applog.cpp
    common/theme.h      common/theme.cpp
    common/bannerwidget.h common/bannerwidget.cpp
)
target_include_directories(shcommon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(shcommon PUBLIC Qt6::Core Qt6::Network Qt6::Widgets)

qt_add_executable(sim WIN32
    sim/main.cpp
    sim/simdevice.h      sim/simdevice.cpp
    sim/devicemanager.h  sim/devicemanager.cpp
    sim/simserver.h      sim/simserver.cpp
    sim/simwindow.h      sim/simwindow.cpp
)
target_link_libraries(sim PRIVATE shcommon Qt6::Widgets Qt6::Network)
set_source_files_properties(assets/ui/paper.jpg PROPERTIES QT_RESOURCE_ALIAS paper.jpg)
set_source_files_properties(assets/ui/home-banner.jpg PROPERTIES QT_RESOURCE_ALIAS home-banner.jpg)
set_source_files_properties(assets/ui/empty-cat.png PROPERTIES QT_RESOURCE_ALIAS empty-cat.png)
qt_add_resources(sim "sim_ui_assets" PREFIX "/ui" FILES assets/ui/paper.jpg assets/ui/home-banner.jpg)

qt_add_executable(monitor WIN32
    monitor/main.cpp
    monitor/monitorclient.h   monitor/monitorclient.cpp
    monitor/devicemodel.h     monitor/devicemodel.cpp
    monitor/eventmodel.h      monitor/eventmodel.cpp
    monitor/dbmanager.h       monitor/dbmanager.cpp
    monitor/chartwidget.h     monitor/chartwidget.cpp
    monitor/floorplanwidget.h monitor/floorplanwidget.cpp
    monitor/rulesengine.h     monitor/rulesengine.cpp
    monitor/alarmwatcher.h    monitor/alarmwatcher.cpp
    monitor/batchdialog.h     monitor/batchdialog.cpp
    monitor/monitorwindow.h   monitor/monitorwindow.cpp
)
target_link_libraries(monitor PRIVATE shcommon Qt6::Widgets Qt6::Network Qt6::Sql Qt6::Charts)
qt_add_resources(monitor "monitor_ui_assets" PREFIX "/ui"
    FILES assets/ui/paper.jpg assets/ui/home-banner.jpg assets/ui/empty-cat.png)

enable_testing()
add_executable(proto_test tests/proto_test.cpp)
target_link_libraries(proto_test PRIVATE shcommon)
add_test(NAME protocol_roundtrip COMMAND proto_test)
