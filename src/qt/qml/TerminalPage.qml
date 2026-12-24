// Terminals of the other side, with the keys a phone lacks.
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts
import RustDesk

Page {
    id: root
    property SessionBridge session
    readonly property var t: session ? session.shells : ({})
    property bool started: false
    function leave() { session.askClose(); }
    Component.onDestruction: if (session) session.release()
    onTChanged: if (t.opened && !started) {
        started = true;
        view.typing = true;
    }
    Connections {
        target: root.session
        function onEnded() {
            view.typing = false;
            closePage(root);
        }
    }
    background: Rectangle { color: "#1E1E1E" }
    header: Header {
        text: root.t.title || app.t("Terminal")
        detail: root.session ? root.session.title : ""
        leaveIcon: "close"
        leaveText: app.t("Disconnect")
        onLeaving: root.session.askClose()
        IconButton { name: "keyboard"; color: "#FFFFFF"; text: app.t("Keyboard"); onClicked: view.typing = !view.typing }
        IconButton { name: "more"; color: "#FFFFFF"; text: app.t("More"); onClicked: popMenu(this, root.session.menu("shells")) }
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        ListView {
            visible: count > 1
            Layout.fillWidth: true
            implicitHeight: 36
            orientation: ListView.Horizontal
            model: root.t.tabs || []
            delegate: KeyCap {
                required property string modelData
                required property int index
                text: modelData
                on: root.t.current === index
                onClicked: root.session.selectShell(index)
            }
        }
        TerminalView { id: view; session: root.session; Layout.fillWidth: true; Layout.fillHeight: true }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: keys.implicitHeight + 10
            color: "#101010"
            Flow {
                id: keys
                x: 4
                y: 5
                width: parent.width - 8
                spacing: 2
                Repeater {
                    model: root.session ? root.session.terminalKeys : []
                    KeyCap {
                        required property var modelData
                        small: true
                        text: modelData.text
                        name: modelData.icon
                        on: modelData.key === "Ctrl" ? root.t.ctrl : modelData.key === "Alt" ? root.t.alt : false
                        onClicked: root.session.terminalKey(modelData.key, modelData.writes)
                    }
                }
            }
        }
    }
}
