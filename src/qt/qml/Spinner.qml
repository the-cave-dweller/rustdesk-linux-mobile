import QtQuick
import QtQuick.Controls.Material

BusyIndicator {
    implicitWidth: 28
    implicitHeight: 28
    padding: 0
    // Nothing turns while nobody looks.
    running: visible && Qt.application.state === Qt.ApplicationActive
    Material.accent: look.accent
}
