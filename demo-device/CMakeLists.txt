# The emulated device: a library the client builds in (it appears in the device
# list), and telemetry-demo-device, the same device without a window in a process
# of its own, for a client written against it and for the checks.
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
add_library(telemetry_demo_device_lib STATIC ${demo_device_sources})
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${demo_device_sources})
target_include_directories(telemetry_demo_device_lib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(telemetry_demo_device_lib PUBLIC cxx_std_20)
target_link_libraries(telemetry_demo_device_lib PUBLIC
    Qt6::Core
    Telemetry::core
    Telemetry::qt_device_server
    Telemetry::resource_adapter
    Telemetry::modbus_server)
target_compile_definitions(telemetry_demo_device_lib PRIVATE QT_NO_KEYWORDS)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(telemetry_demo_device_lib PRIVATE -Wall -Wextra -Wpedantic)
    # The compiler works these models out, and there is nothing in them to step through. With
    # debug information the Large one took it more than 15 GB of memory. (The load profile below
    # takes 3 GB in any build; only the checks have it.)
    set_source_files_properties(RichProfile.cpp LargeProfile.cpp LoadProfile.cpp PROPERTIES COMPILE_OPTIONS -g0)
endif()

qt_add_executable(telemetry-demo-device main.cpp)
target_link_libraries(telemetry-demo-device PRIVATE telemetry_demo_device_lib)
target_compile_definitions(telemetry-demo-device PRIVATE QT_NO_KEYWORDS)

# The load profile of the checks (WL-6), 20 s and 3 GB to compile: only they link it,
# and the default build leaves it out. A target in every build all the same, or
# Qt Creator would show its files grey, as part of no project.
add_library(telemetry_demo_load_profile STATIC EXCLUDE_FROM_ALL LoadProfile.cpp LoadProfile.hpp)
target_link_libraries(telemetry_demo_load_profile PUBLIC telemetry_demo_device_lib)
target_compile_definitions(telemetry_demo_load_profile
    PRIVATE QT_NO_KEYWORDS
    INTERFACE TELEMETRY_DEMO_LOAD_PROFILE=1)
# Its 8192 values (WL-7) are packed into a descriptor at compile time, past the
# compilers' default constexpr budget; only this test file needs more.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set_source_files_properties(LoadProfile.cpp PROPERTIES COMPILE_OPTIONS "-fconstexpr-ops-limit=4294967296")
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set_source_files_properties(LoadProfile.cpp PROPERTIES COMPILE_OPTIONS "-fconstexpr-steps=4294967295")
endif()
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES main.cpp LoadProfile.cpp LoadProfile.hpp)

if(TELEMETRY_CLIENT_BUILD_CHECKS)
    target_link_libraries(telemetry-demo-device PRIVATE telemetry_demo_load_profile)
    add_test(NAME demo-device-model COMMAND telemetry-demo-device --self-test)
    add_test(NAME demo-device-load-profile COMMAND telemetry-demo-device --self-test --watch-load)
endif()
