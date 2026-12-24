# The emulated device: a library the client builds in (it appears in the device
# list), and a windowless executable only for checks that need the device in a
# separate process. The user never starts either directly.
set(demo_device_sources
    Device.cpp Device.hpp BasicTree.hpp
    RichProfile.cpp LargeProfile.cpp
    rich/Branches.hpp rich/Clock.hpp
    rich/actions/Actions.hpp rich/actions/ActionsTelemetry.hpp
    rich/edge/Edge.hpp rich/edge/EdgeTelemetry.hpp
    rich/power/Metrology.hpp rich/power/PowerTelemetry.hpp
    rich/scale/Bank.hpp rich/scale/ScaleTelemetry.hpp
    rich/types/Samples.hpp rich/types/TypesTelemetry.hpp
    rich/waves/Waves.hpp rich/waves/WavesTelemetry.hpp
    ConfigStore.cpp ConfigStore.hpp
    DeviceServer.cpp DeviceServer.hpp DeviceStats.hpp
    DemoDevice.cpp DemoDevice.hpp DemoEngine.cpp DemoEngine.hpp)
add_library(telemetry_demo_device STATIC ${demo_device_sources})
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${demo_device_sources})
target_include_directories(telemetry_demo_device PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(telemetry_demo_device PUBLIC cxx_std_20)
target_link_libraries(telemetry_demo_device PUBLIC
    Qt6::Core
    Telemetry::core
    Telemetry::qt_device_server
    Telemetry::resource_adapter
    Telemetry::modbus_server)
target_compile_definitions(telemetry_demo_device PRIVATE QT_NO_KEYWORDS)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(telemetry_demo_device PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(TELEMETRY_CLIENT_BUILD_CHECKS)
    # The load profile (WL-6) only for checks: the client's own emulated device
    # is unchanged. A library: it takes minutes to compile, so once.
    set(demo_load_profile_sources LoadProfile.cpp LoadProfile.hpp)
    add_library(telemetry_demo_load_profile STATIC ${demo_load_profile_sources})
    source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${demo_load_profile_sources})
    target_link_libraries(telemetry_demo_load_profile PUBLIC telemetry_demo_device)
    target_compile_definitions(telemetry_demo_load_profile PRIVATE QT_NO_KEYWORDS)
    qt_add_executable(telemetry-demo-device main.cpp)
    target_link_libraries(telemetry-demo-device PRIVATE telemetry_demo_load_profile)
    target_compile_definitions(telemetry-demo-device PRIVATE QT_NO_KEYWORDS)
    # Its 8192 values (WL-7) are packed into a descriptor at compile time, past
    # the compilers' default constexpr budget; only this test file needs more.
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        set_source_files_properties(LoadProfile.cpp PROPERTIES COMPILE_OPTIONS "-fconstexpr-ops-limit=4294967296")
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        set_source_files_properties(LoadProfile.cpp PROPERTIES COMPILE_OPTIONS "-fconstexpr-steps=4294967295")
    endif()
    add_test(NAME demo-device-model COMMAND telemetry-demo-device --self-test)
    add_test(NAME demo-device-load-profile COMMAND telemetry-demo-device --self-test --watch-load)
endif()
