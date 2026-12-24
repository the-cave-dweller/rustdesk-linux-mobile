// A place to tap that shows it.
import QtQuick
import QtQuick.Controls.Material

AbstractButton {
    id: root
    property real radius: 0
    focusPolicy: Qt.NoFocus
    background: Rectangle {
        radius: root.radius
        color: look.ink
        opacity: root.down ? 0.1 : root.hovered ? 0.04 : 0
        Behavior on opacity { NumberAnimation { duration: 120 } }
    }
}
