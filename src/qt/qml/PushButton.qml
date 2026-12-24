import QtQuick
import QtQuick.Controls.Material

AbstractButton {
    id: root
    property string look_: "plain"   // suggested, destructive
    property string name
    readonly property color paper: look_ === "suggested" ? look.accent : look_ === "destructive" ? "#E01B24" : (look.dark ? "#3A3B42" : "#E3E3E8")
    readonly property color ink: look_ === "plain" ? look.ink : "#FFFFFF"
    implicitHeight: 40
    implicitWidth: inside.implicitWidth + 32
    opacity: enabled ? 1 : 0.5
    Accessible.name: text
    contentItem: Item {
        Row {
            id: inside
            anchors.centerIn: parent
            spacing: 8
            Icon { visible: root.name; name: root.name; size: 20; color: root.ink; anchors.verticalCenter: parent.verticalCenter }
            Label {
                text: root.text
                color: root.ink
                font.pixelSize: 14
                font.weight: Font.Medium
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(implicitWidth, Math.max(20, root.width - 16 - (root.name ? 28 : 0)))
                elide: Text.ElideRight
            }
        }
    }
    background: Rectangle {
        radius: 8
        color: root.down ? Qt.darker(root.paper, 1.15) : root.paper
        border.width: root.visualFocus ? 2 : 0
        border.color: look.link
    }
}
