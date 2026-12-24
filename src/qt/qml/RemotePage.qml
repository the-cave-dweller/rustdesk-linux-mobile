// The remote screen, with the tools of the Android app around it.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import RustDesk

Page {
    id: root
    property SessionBridge session
    readonly property var st: session ? session.state : ({})
    property bool bar: true
    property bool help: false
    property bool fn: false
    property bool more: true
    property bool pinned: false
    property bool typing: false
    property bool started: false

    function leave() { session.askClose(); }
    background: Rectangle { color: "black" }
    StackView.onActivated: {
        fullScreen(true);
        screen.forceActiveFocus();
    }
    Component.onDestruction: if (session) session.release()
    onStChanged: {
        if (st.known && !started) {
            started = true;
            screen.forceActiveFocus();  // for a real keyboard, after the password
        }
        if (typing && st.known && !st.controls)
            type(false);
    }
    Connections {
        target: root.session
        function onEnded() {
            screen.typing = false;
            chat.close();
            fullScreen(false);
            closePage(root);
        }
        function onChatAsked() {
            if (chat.opened)
                chat.close();
            else
                chat.open();
        }
        function onCanType() {
            root.session.keepView(true);
            root.typing = true;
            root.help = false;
            // The keyboard of the phone does not make room for itself over a
            // window that takes the whole screen.
            fullScreen(false);
            screen.typing = true;
        }
        function onChatChanged() {
            if (!chat.opened && root.st.unread > 0) {
                const all = root.session.messages();
                app.toast(all[all.length - 1].text);
            }
            chatView.messages = root.session.messages();
        }
    }
    function type(on) {
        if (on)
            return session.beforeTyping();
        typing = false;
        screen.typing = false;
        fullScreen(true);
        session.keepView(false);
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            RemoteScreen {
                id: screen
                anchors.fill: parent
                session: root.session
                covered: keys.visible ? keys.height : 0
                Accessible.name: root.session ? root.session.title : ""
            }

            // The keys a phone lacks.
            Rectangle {
                id: keys
                width: parent.width
                height: lines.implicitHeight + 12
                color: "#AA000000"
                visible: root.st.known && root.st.controls && (root.pinned || root.typing || root.help || root.st.ctrl || root.st.alt || root.st.shift || root.st.command)
                // What falls between two keys is not for the screen below.
                MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons }
                Column {
                    id: lines
                    x: 4
                    y: 5
                    width: parent.width - 8
                    spacing: 4
                    Flow {
                        width: parent.width
                        spacing: 4
                        KeyCap { text: "Ctrl"; on: root.st.ctrl; onClicked: root.session.modifier("ctrl") }
                        KeyCap { text: "Alt"; on: root.st.alt; onClicked: root.session.modifier("alt") }
                        KeyCap { text: "Shift"; on: root.st.shift; onClicked: root.session.modifier("shift") }
                        KeyCap { text: root.st.mac ? "Cmd" : "Win"; on: root.st.command; onClicked: root.session.modifier("command") }
                        KeyCap { text: "Fn"; on: root.fn; onClicked: { root.fn = !root.fn; if (root.fn) root.more = false; } }
                        KeyCap { text: app.t("Pin Toolbar"); name: "pin"; on: root.pinned; onClicked: root.pinned = !root.pinned }
                        KeyCap { text: "..."; on: root.more; onClicked: { root.more = !root.more; if (root.more) root.fn = false; } }
                    }
                    Repeater {
                        // One Flow for each group of keys that starts a line.
                        model: root.groups(root.fn ? root.session.functionKeys : root.more ? root.session.moreKeys : [])
                        Flow {
                            required property var modelData
                            width: lines.width
                            spacing: 4
                            Repeater {
                                model: modelData
                                KeyCap {
                                    required property var modelData
                                    text: modelData.text
                                    name: modelData.icon
                                    onClicked: root.session.key(modelData.key, modelData.combined)
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                visible: root.st.quality ? true : false
                anchors { right: parent.right; top: keys.visible ? keys.bottom : parent.top; margins: 10 }
                width: quality.implicitWidth + 20
                height: quality.implicitHeight + 14
                radius: 8
                color: "#99000000"
                Label { id: quality; anchors.centerIn: parent; color: "white"; font.pixelSize: 12; text: root.st.quality || "" }
            }

            AbstractButton {
                id: fab
                visible: root.st.known && (!root.bar || root.typing || root.help)
                anchors { right: parent.right; bottom: parent.bottom; margins: 14 }
                width: 48
                height: 48
                focusPolicy: Qt.NoFocus
                text: root.typing || root.help ? app.t("Close") : app.t("Show Toolbar")
                Accessible.name: text
                background: Rectangle { radius: 24; color: fab.down ? Qt.darker(look.accent, 1.2) : look.accent }
                contentItem: Item { Icon { anchors.centerIn: parent; name: root.typing || root.help ? "expand_more" : "expand_less"; color: "#FFFFFF" } }
                onClicked: {
                    if (root.typing)
                        root.type(false);
                    else if (root.help)
                        root.help = false;
                    else
                        root.bar = true;
                }
            }
        }

        GestureHelp {
            visible: root.help
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(implicitHeight, root.height * 0.5)
            session: root.session
        }

        Rectangle {
            id: toolbar
            component Tool: IconButton { color: "#FFFFFF"; implicitWidth: 47; implicitHeight: 50 }
            visible: !root.help && root.bar && !root.typing && root.st.known
            Layout.fillWidth: true
            implicitHeight: 54
            color: look.accent
            RowLayout {
                anchors { fill: parent; leftMargin: 4; rightMargin: 4 }
                spacing: 0
                Tool { name: "close"; text: app.t("Disconnect"); onClicked: root.session.askClose() }
                Tool { name: "tv"; text: app.t("Display Settings"); onClicked: root.session.displayOptions() }
                Tool { visible: root.st.controls; name: "keyboard"; text: app.t("Keyboard Settings"); onClicked: root.type(true) }
                Tool { visible: root.st.controls && !root.st.android; name: root.st.touch ? "touch" : "mouse"; text: app.t("Mouse mode"); onClicked: root.help = true }
                Tool {
                    name: root.st.calling ? "voice" : "chat"
                    text: app.t("Chat")
                    onClicked: {
                        const menu = root.session.menu("chat");
                        menu.items = [{ label: app.t("Text chat"), icon: "message", enabled: true, separator: false, checkable: false, destructive: false }].concat(menu.items);
                        chatMenu.show(this, menu);
                    }
                    Rectangle { visible: root.st.unread > 0; width: 10; height: 10; radius: 5; color: "#E01B24"; x: parent.width - 16; y: 10 }
                }
                Tool { name: "more"; text: app.t("More"); onClicked: popMenu(this, root.session.menu("actions")) }
                Item { Layout.fillWidth: true }
                Tool { name: "expand_more"; text: app.t("Hide Toolbar"); enabled: !root.st.waiting; onClicked: root.bar = false }
            }
        }
    }
    function groups(keys) {
        const all = [];
        for (const k of keys) {
            if (k.line || !all.length)
                all.push([]);
            all[all.length - 1].push(k);
        }
        return all;
    }

    // Its first item is of this page; the rest are of the core.
    ChatMenu { id: chatMenu; onChat: chat.open() }

    Popup {
        id: chat
        parent: Overlay.overlay
        modal: true
        Overlay.modal: Rectangle { color: "#88000000" }
        focus: true
        padding: 0
        width: Math.min(parent.width, 460)
        height: Math.min(460, parent.height * 0.75)
        x: (parent.width - width) / 2
        y: parent.height - height
        background: Rectangle {
            color: look.page
            radius: 16
            Rectangle { width: parent.width; height: 16; y: parent.height - 16; color: look.page }
        }
        onOpened: {
            if (root.typing)
                root.type(false);
            fullScreen(false);
            chatView.messages = root.session.messages();
            chatView.focusField();
        }
        onClosed: if (root.session) screen.forceActiveFocus()
        contentItem: ColumnLayout {
            spacing: 0
            RowLayout {
                Layout.margins: 6
                Words { text: root.session ? root.session.title : ""; font.weight: Font.Medium; Layout.leftMargin: 12; Layout.fillWidth: true }
                IconButton { name: "close"; text: app.t("Close"); onClicked: chat.close() }
            }
            ChatView {
                id: chatView
                Layout.fillWidth: true
                Layout.fillHeight: true
                onSaid: text => root.session.say(text)
                onRead: if (root.session) root.session.readChat()
            }
        }
    }
}
