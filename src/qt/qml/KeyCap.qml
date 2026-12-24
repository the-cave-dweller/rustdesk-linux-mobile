// A key of a bar over the remote screen; it never takes the focus.
import QtQuick
import QtQuick.Controls.Material

AbstractButton {
    id: root
    property string name
    property bool on: false
    property bool small: false
    implicitWidth: Math.max(36, (name ? 20 : label.implicitWidth) + (small ? 16 : 20))
    implicitHeight: 34
    focusPolicy: Qt.NoFocus
    Accessible.name: text || name
    contentItem: Item {
        Icon { visible: root.name; anchors.centerIn: parent; name: root.name; size: 18; color: "#FFFFFF" }
        Label { id: label; visible: !root.name; anchors.centerIn: parent; text: root.text; color: "white"; font.pixelSize: 12 }
    }
    background: Rectangle { radius: 6; color: root.on ? look.accent : root.down ? "#40FFFFFF" : "transparent" }
}
