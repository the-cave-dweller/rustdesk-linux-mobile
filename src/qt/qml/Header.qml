// The bar above: a title in the middle, what leaves the page before it and
// buttons after it.
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root
    property string text
    property string detail
    property string leaveIcon      // none: nothing before the title
    property string leaveText: app.t("Back")
    signal leaving
    property alias middle: centre.data
    default property alias buttons: after.data
    implicitHeight: 52
    color: look.header

    IconButton {
        visible: root.leaveIcon
        name: root.leaveIcon
        color: "#FFFFFF"
        text: root.leaveText
        anchors { left: parent.left; leftMargin: 4; verticalCenter: parent.verticalCenter }
        onClicked: root.leaving()
    }
    Item {
        id: centre
        readonly property real side: Math.max(root.leaveIcon ? 52 : 12, after.width + 8)
        x: side
        width: parent.width - 2 * side
        height: parent.height
        Column {
            anchors.centerIn: parent
            width: parent.width
            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: root.text
                color: "white"
                font.pixelSize: root.detail ? 16 : 19
                font.weight: Font.Medium
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
            Label {
                visible: root.detail
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: root.detail
                color: "#D0FFFFFF"
                font.pixelSize: 12
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
        }
    }
    Row { id: after; anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter } }
}
