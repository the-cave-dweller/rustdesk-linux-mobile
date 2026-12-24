// The conversations with who controls this device.
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: root
    property var home
    readonly property var people: app.clients.filter(c => c.chats)
    readonly property var now: people.find(c => c.id === (home ? home.chatWith : 0)) || people[people.length - 1] || null
    readonly property int client: now ? now.id : -1
    property var messages: []
    function refresh() { messages = client >= 0 ? app.messages(client) : []; }
    onClientChanged: refresh()
    Connections { target: app; function onChatChanged() { root.refresh(); } }
    Component.onCompleted: refresh()

    Column {
        visible: !root.now
        anchors.centerIn: parent
        spacing: 14
        Icon { name: "chat"; size: 72; color: look.quiet; anchors.horizontalCenter: parent.horizontalCenter }
        Words { text: app.t("Empty"); color: look.quiet; anchors.horizontalCenter: parent.horizontalCenter }
    }
    ColumnLayout {
        visible: root.now
        anchors.fill: parent
        spacing: 0
        Press {
            id: head
            Layout.fillWidth: true
            implicitHeight: 52
            Accessible.name: root.now ? root.now.name : ""
            onClicked: if (root.people.length > 1) others.open()
            RowLayout {
                anchors { fill: parent; leftMargin: 14; rightMargin: 14 }
                spacing: 10
                Rectangle { width: 32; height: 32; radius: 16; color: look.accent; Label { anchors.centerIn: parent; color: "white"; font.bold: true; text: root.now ? root.now.name.slice(0, 1).toUpperCase() : "" } }
                Words { text: root.now ? root.now.name + "  " + root.now.peer : ""; font.weight: Font.Medium; Layout.fillWidth: true }
                Rectangle { width: 9; height: 9; radius: 5; color: root.now && !root.now.gone ? look.good : "#9A9996" }
                Icon { visible: root.people.length > 1; name: "expand_more" }
            }
            Popup {
                id: others
                y: head.height
                x: 8
                width: head.width - 16
                padding: 6
                background: Rectangle { radius: 12; color: look.raised; border.color: look.line }
                contentItem: Column {
                    Repeater {
                        model: root.people
                        Press {
                            required property var modelData
                            width: parent.width
                            height: 46
                            radius: 8
                            Accessible.name: modelData.name
                            onClicked: {
                                root.home.chatWith = modelData.id;
                                others.close();
                            }
                            Words { x: 12; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 24; text: modelData.name + "  " + modelData.peer + (modelData.unread ? "  (" + modelData.unread + ")" : "") }
                        }
                    }
                }
            }
        }
        ChatView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.now && root.visible
            messages: root.messages
            onSaid: text => app.say(root.client, text)
            onRead: app.readChat(root.client)
        }
    }
}
