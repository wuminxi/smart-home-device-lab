cmake_minimum_required(VERSION 3.21)
project(SmartHomeDeviceLab VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Network Sql Charts Concurrent)
qt_standard_project_setup()

add_library(shcommon STATIC
    common/protocol.h   common/protocol.cpp
    common/framer.h     common/framer.cpp
    common/applog.h     common/applog.cpp
)
target_include_directories(shcommon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(shcommon PUBLIC Qt6::Core Qt6::Network)

enable_testing()
add_executable(proto_test tests/proto_test.cpp)
target_link_libraries(proto_test PRIVATE shcommon)
add_test(NAME protocol_roundtrip COMMAND proto_test)
