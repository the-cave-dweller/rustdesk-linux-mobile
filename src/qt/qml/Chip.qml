// A tag of an address book.
import QtQuick
import QtQuick.Controls.Material

Press {
    id: root
    property bool on: false
    property string colour
    implicitWidth: line.implicitWidth + 22
    implicitHeight: 32
    radius: 16
    Accessible.role: Accessible.CheckBox
    Accessible.checked: on
    Accessible.name: text
    background: Rectangle {
        radius: 16
        color: root.on ? (root.colour || look.accent) : look.dark ? "#3A3B42" : "#DDDDE2"
        opacity: root.down ? 0.7 : 1
    }
    contentItem: Item {
        Row {
            id: line
            anchors.centerIn: parent
            spacing: 6
            Rectangle { visible: root.colour; width: 9; height: 9; radius: 5; color: root.on ? "white" : root.colour || "white"; anchors.verticalCenter: parent.verticalCenter }
            Words { text: root.text; font.pixelSize: 13; color: root.on ? "white" : look.ink; width: Math.min(implicitWidth, 210); anchors.verticalCenter: parent.verticalCenter }
        }
    }
}
