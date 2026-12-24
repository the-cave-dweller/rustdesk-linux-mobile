// The main screen: Connection, Chat, Share screen and Settings.
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

Page {
    id: root
    property string first: app.manager ? "share" : "connection"
    property string tab: first
    property int chatWith: 0
    readonly property var all: [
        { id: "connection", title: app.t("Connection"), icon: "connection", shown: app.connects },
        { id: "chat", title: app.t("Chat"), icon: "chat", shown: app.shares },
        { id: "share", title: app.t("Share screen"), icon: "share", shown: app.shares },
        { id: "settings", title: app.t("Settings"), icon: "settings", shown: !app.manager }
    ].filter(t => t.shown)
    function badge(id) { return id === "chat" ? app.sharing.unread : id === "share" ? app.sharing.waiting : 0; }
    function openChat(client) {
        chatWith = client;
        tab = "chat";
    }
    onTabChanged: app.seen(tab)
    Component.onCompleted: {
        if (!all.some(t => t.id === tab))
            tab = all[0].id;
        app.seen(tab);
    }
    function leave() {}

    background: Rectangle { color: look.page }
    header: Header {
        text: "RustDesk"
        IconButton {
            visible: root.tab === "share" && !app.manager
            name: "more"
            color: "#FFFFFF"
            text: app.t("Settings")
            onClicked: popMenu(this, app.menu("share"))
        }
        IconButton {
            visible: root.tab === "settings" && app.hasServer()
            name: "qr"
            color: "#FFFFFF"
            text: app.t("Scan QR code")
            onClicked: app.openScanner()
        }
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: root.all.findIndex(t => t.id === root.tab)
        Repeater {
            model: root.all
            Loader {
                required property var modelData
                // Made the first time it is seen, and kept.
                active: root.tab === modelData.id || item
                source: ({ connection: "ConnectionTab.qml", chat: "ChatTab.qml", share: "ShareTab.qml", settings: "SettingsList.qml" })[modelData.id]
                onLoaded: if (modelData.id !== "settings") item.home = root
            }
        }
    }

    footer: Rectangle {
        implicitHeight: 58
        color: look.dark ? "#1F2026" : "#FFFFFF"
        Rectangle { width: parent.width; height: 1; color: look.line }
        RowLayout {
            anchors.fill: parent
            spacing: 0
            Repeater {
                model: root.all
                Press {
                    id: button
                    required property var modelData
                    readonly property bool on: root.tab === modelData.id
                    readonly property int mark: root.badge(modelData.id)
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    Accessible.name: modelData.title
                    onClicked: root.tab = modelData.id
                    Column {
                        anchors.centerIn: parent
                        width: parent.width - 4
                        spacing: 2
                        Icon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            name: button.modelData.icon
                            color: button.on ? look.link : look.quiet
                            Rectangle {
                                visible: button.mark > 0
                                x: 14
                                y: -4
                                width: Math.max(16, number.implicitWidth + 8)
                                height: 16
                                radius: 8
                                color: "#E01B24"
                                Label { id: number; anchors.centerIn: parent; text: button.mark; color: "white"; font.pixelSize: 10; font.bold: true }
                            }
                        }
                        Label {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: button.modelData.title
                            font.pixelSize: 11
                            fontSizeMode: Text.HorizontalFit
                            minimumPixelSize: 8
                            color: button.on ? look.link : look.quiet
                        }
                    }
                }
            }
        }
    }
}
