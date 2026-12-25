# The program's own controls, TelemetryControls (DS-2c): a module under :/qt/qml.
qt_add_library(client_controls STATIC)
set(client_controls_qml
    HeaderButton.qml
    LinkButton.qml
    ListRow.qml
    SecondPress.qml)
qt_add_qml_module(client_controls
    URI TelemetryControls
    VERSION 1.0
    NO_PLUGIN
    RESOURCE_PREFIX /qt/qml
    QML_FILES ${client_controls_qml})
# Directly under the target in Qt Creator, as Main.qml (../CMakeLists.txt).
source_group("/TREE" FILES ${client_controls_qml})
target_link_libraries(client_controls PUBLIC TelemetryUX::configurator Qt6::Quick Qt6::QuickControls2)
