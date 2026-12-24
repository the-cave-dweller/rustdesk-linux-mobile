import QtQuick
import QtQuick.Layouts

Rectangle {
    id: root
    property string title
    property string name
    property color tint: look.ink
    default property alias inside: column.data
    Layout.fillWidth: true
    implicitHeight: column.implicitHeight + 32
    radius: 13
    color: look.card
    ColumnLayout {
        id: column
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 }
        spacing: 10
        RowLayout {
            spacing: 10
            Icon { visible: root.name; name: root.name; size: 22; color: root.tint }
            Words { text: root.title; font.pixelSize: 18; font.weight: Font.Medium; wrapMode: Text.Wrap; Layout.fillWidth: true }
        }
    }
}
