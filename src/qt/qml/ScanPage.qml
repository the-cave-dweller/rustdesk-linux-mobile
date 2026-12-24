// The camera, looking for the QR code of a server.
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts
import RustDesk

Page {
    id: root
    function leave() { closePage(root); }
    background: Rectangle { color: "black" }
    header: Header {
        text: app.t("Scan QR")
        leaveIcon: "back"
        onLeaving: root.leave()
        IconButton { visible: camera.canLight; name: camera.light ? "flash_off" : "flash"; text: app.t("Flashlight"); color: "#FFFFFF"; onClicked: camera.light = !camera.light }
        IconButton { visible: camera.canFlip; name: "flip"; text: app.t("Switch camera"); color: "#FFFFFF"; onClicked: camera.flip() }
        IconButton { name: "image"; text: app.t("Choose a picture"); color: "#FFFFFF"; onClicked: camera.pickImage() }
    }
    CameraView {
        id: camera
        anchors.fill: parent
        clip: true
        onDone: root.leave()
        Component.onCompleted: start()
        // The place for the code, with the rest in the shade.
        Item {
            anchors.fill: parent
            visible: camera.seeing
            clip: true
            Rectangle {
                anchors.centerIn: parent
                width: 230 + 2 * border.width
                height: width
                radius: border.width + 20
                color: "transparent"
                border.width: Math.max(root.width, root.height)
                border.color: "#73000000"
            }
            Rectangle { anchors.centerIn: parent; width: 236; height: 236; radius: 22; color: "transparent"; border.width: 4; border.color: "white" }
        }
    }
    Column {
        visible: !camera.seeing
        anchors.centerIn: parent
        width: parent.width - 48
        spacing: 18
        Icon { name: "camera"; size: 56; color: "#BBBBBB"; anchors.horizontalCenter: parent.horizontalCenter }
        Words { text: camera.message; color: "white"; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter; width: parent.width }
        PushButton { text: app.t("Choose a picture"); look_: "suggested"; anchors.horizontalCenter: parent.horizontalCenter; onClicked: camera.pickImage() }
    }
}
