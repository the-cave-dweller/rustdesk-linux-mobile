import QtQuick
import QtQuick.Controls.Material

AbstractButton {
    id: root
    checkable: true
    implicitWidth: 48
    implicitHeight: 32
    focusPolicy: Qt.NoFocus
    opacity: enabled ? 1 : 0.5
    Accessible.role: Accessible.CheckBox
    Accessible.checked: checked
    contentItem: Item {}
    background: Item {
        Rectangle {
            id: track
            anchors.centerIn: parent
            width: 36
            height: 14
            radius: 7
            color: root.checked ? look.accent : look.quiet
            opacity: 0.5
        }
        Rectangle {
            width: 20
            height: 20
            radius: 10
            anchors.verticalCenter: parent.verticalCenter
            x: track.x + (root.checked ? track.width - 18 : -2)
            color: root.checked ? look.accent : look.dark ? "#C8C8CC" : "#FFFFFF"
            border.width: root.checked ? 0 : 1
            border.color: look.line
            Behavior on x { NumberAnimation { duration: 120 } }
        }
    }
}
