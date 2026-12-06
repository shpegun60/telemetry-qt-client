# The program's Qt Quick Controls style, TelemetryDark (DS-2c): a module under
# :/qt/qml, where QQuickStyle::setStyle finds it; Basic is its fallback.
qt_add_library(client_style STATIC)
set_target_properties(client_style PROPERTIES FOLDER "Application/Window")
qt_add_qml_module(client_style
    URI TelemetryDark
    VERSION 2.15
    NO_PLUGIN
    RESOURCE_PREFIX /qt/qml
    QML_FILES
        TabButton.qml
        TextField.qml
        MenuItem.qml
        Menu.qml
        Button.qml
        CheckBox.qml
        ToolButton.qml
        ComboBox.qml
        SpinBox.qml
        MenuBar.qml
        MenuBarItem.qml
        ToolSeparator.qml
        DialogButtonBox.qml
        Dialog.qml
        MenuSeparator.qml)
target_link_libraries(client_style PUBLIC TelemetryUX::configurator Qt6::Quick Qt6::QuickControls2)
