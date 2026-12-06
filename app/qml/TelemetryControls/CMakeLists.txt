# The program's own controls, TelemetryControls (DS-2c): a module under :/qt/qml.
qt_add_library(client_controls STATIC)
set_target_properties(client_controls PROPERTIES FOLDER "Application/Window")
qt_add_qml_module(client_controls
    URI TelemetryControls
    VERSION 1.0
    NO_PLUGIN
    RESOURCE_PREFIX /qt/qml
    QML_FILES
        HeaderButton.qml
        LinkButton.qml
        ListRow.qml)
target_link_libraries(client_controls PUBLIC TelemetryUX::configurator Qt6::Quick Qt6::QuickControls2)
