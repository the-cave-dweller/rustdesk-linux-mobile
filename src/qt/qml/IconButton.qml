import QtQuick
import QtQuick.Controls.Material

AbstractButton {
    id: root
    property string name
    property color color: look.ink
    property int size: 24
    implicitWidth: 44
    implicitHeight: 44
    focusPolicy: Qt.NoFocus
    Accessible.name: text
    contentItem: Item {
        Icon { anchors.centerIn: parent; name: root.name; size: root.size; color: root.color; opacity: root.enabled ? 1 : 0.35 }
    }
    background: Rectangle {
        radius: height / 2
        color: root.color
        opacity: root.down ? 0.16 : 0
        Behavior on opacity { NumberAnimation { duration: 120 } }
    }
}
