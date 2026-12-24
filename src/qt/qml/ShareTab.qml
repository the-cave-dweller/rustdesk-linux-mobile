// "Share screen": this device's id and password, who is connected, what they may do.
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

Flickable {
    id: root
    property var home
    readonly property var me: app.sharing
    contentHeight: column.implicitHeight + 24
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollIndicator.vertical: ScrollIndicator {}

    component Field: RowLayout {
        property string name
        property string text
        spacing: 14
        Icon { name: parent.name; color: look.quiet }
        Words { text: parent.text; color: look.quiet; font.pixelSize: 16 }
    }
    component Value: RowLayout {
        id: value
        property string text
        property bool copies
        property bool renews
        spacing: 0
        Layout.leftMargin: 38
        Layout.fillWidth: true
        Words { text: value.text; font.pixelSize: 22; font.weight: Font.Bold; Layout.fillWidth: true }
        IconButton { visible: value.renews; name: "refresh"; text: app.t("Refresh"); onClicked: app.newPassword() }
        IconButton { visible: value.copies; name: "copy"; text: app.t("Copy"); onClicked: app.copyText(app.plainId(value.text)) }
    }

    ColumnLayout {
        id: column
        width: Math.min(parent.width, 640) - 24
        x: (parent.width - width) / 2
        y: 12
        spacing: 12

        Card {
            visible: !root.me.on
            title: app.t("Service is not running")
            name: "warning"
            tint: look.error
            Words { text: app.t("android_start_service_tip"); color: look.quiet; wrapMode: Text.Wrap; Layout.fillWidth: true }
            PushButton { name: "play"; text: app.t("Start service"); look_: "suggested"; onClicked: app.toggleService() }
        }
        Card {
            visible: root.me.on
            title: app.t("Your Device")
            Field { name: "id"; text: app.t("ID") }
            Value { text: root.me.id; copies: root.me.hasId }
            Field { name: "lock"; text: app.t("One-time Password") }
            Value { text: root.me.password; copies: root.me.hasPassword; renews: root.me.hasPassword }
            RowLayout {
                spacing: 14
                Spinner { visible: root.me.status === 0; implicitWidth: 24; implicitHeight: 24 }
                Icon { visible: root.me.status !== 0; name: root.me.status > 0 ? "check" : "warning"; color: root.me.status > 0 ? look.good : look.error }
                Words {
                    text: root.me.status > 0 ? app.t("Ready") : root.me.status === 0 ? app.t("connecting_status") : app.t("not_ready_status")
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
            }
        }

        Repeater {
            model: app.clients
            Card {
                id: client
                required property var modelData
                readonly property var c: modelData
                title: c.kind
                name: c.icon
                RowLayout {
                    spacing: 12
                    Rectangle {
                        width: 44
                        height: 44
                        radius: 22
                        color: look.accent
                        Label { anchors.centerIn: parent; text: client.c.name.slice(0, 1).toUpperCase(); color: "white"; font.pixelSize: 20; font.bold: true }
                    }
                    ColumnLayout {
                        spacing: 1
                        Words { text: client.c.name; font.weight: Font.Medium; font.pixelSize: 16; Layout.fillWidth: true }
                        Words { text: client.c.peer; color: look.quiet; font.pixelSize: 14; Layout.fillWidth: true }
                    }
                    IconButton {
                        visible: client.c.chats
                        name: "message"
                        text: app.t("Chat")
                        color: client.c.unread > 0 ? look.link : look.ink
                        onClicked: root.home.openChat(client.c.id)
                    }
                }
                Words {
                    visible: text
                    text: client.c.gone ? app.t("Disconnected") : !client.c.accepted ? app.t("android_new_connection_tip") : client.c.callWaiting && !client.c.inCall ? app.t("android_new_voice_call_tip") : ""
                    wrapMode: Text.Wrap
                    color: look.quiet
                    Layout.fillWidth: true
                }
                Flow {
                    spacing: 8
                    layoutDirection: Qt.RightToLeft
                    Layout.fillWidth: true
                    PushButton { visible: client.c.gone; text: app.t("Close"); name: "close"; onClicked: app.client(client.c.id, "disconnect") }
                    PushButton { visible: !client.c.gone && client.c.accepted; text: app.t("Disconnect"); name: "close"; look_: "destructive"; onClicked: app.client(client.c.id, "disconnect") }
                    PushButton { visible: client.c.inCall; text: app.t("Stop"); name: "call_end"; look_: "destructive"; onClicked: app.client(client.c.id, "hangUp") }
                    PushButton { visible: client.c.callWaiting && !client.c.inCall; text: app.t("Accept"); name: "call"; look_: "suggested"; onClicked: app.client(client.c.id, "answer") }
                    PushButton { visible: !client.c.gone && !client.c.accepted && root.me.mayAccept; text: app.t("Accept"); name: "check"; look_: "suggested"; onClicked: app.client(client.c.id, "accept") }
                    PushButton { visible: !client.c.gone && !client.c.accepted; text: app.t("Dismiss"); name: "close"; onClicked: app.client(client.c.id, "refuse") }
                }
            }
        }

        Card {
            title: app.t("Permissions")
            PushButton { visible: root.me.on; name: "stop"; text: app.t("Stop service"); look_: "destructive"; onClicked: app.toggleService() }
            Repeater {
                model: app.permissions.length
                Item {
                    id: permission
                    required property int index
                    readonly property var p: app.permissions[index] || ({ title: "", on: false, fixed: true, key: "" })
                    Layout.fillWidth: true
                    implicitHeight: Math.max(44, name.implicitHeight + 12)
                    Words { id: name; text: permission.p.title; wrapMode: Text.Wrap; anchors { left: parent.left; right: toggle.left; rightMargin: 8; verticalCenter: parent.verticalCenter } }
                    Toggle {
                        id: toggle
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        checked: permission.p.on
                        enabled: !permission.p.fixed
                        Accessible.name: permission.p.title
                        onToggled: {
                            app.setPermission(permission.p.key, checked);
                            checked = Qt.binding(() => permission.p.on);
                        }
                    }
                }
            }
        }
    }
}
