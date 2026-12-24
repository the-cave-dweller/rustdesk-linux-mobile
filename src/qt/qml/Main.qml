// The window: the pages one over another, and menus and dialogs over them.
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Dialogs

ApplicationWindow {
    id: root

    title: "RustDesk"
    width: 400
    height: 760
    minimumWidth: 300
    minimumHeight: 240
    visible: true
    color: look.page

    Material.theme: look.dark ? Material.Dark : Material.Light
    Material.primary: look.accent
    Material.accent: look.accent
    Material.background: look.page
    Material.foreground: look.ink

    Look { id: look }

    onClosing: close => {
        close.accepted = false;
        app.closeWindow();
    }

    // Over the whole screen only where every window is at its largest, as on a phone.
    function fullScreen(on) {
        if (on && root.visibility === Window.Maximized)
            root.visibility = Window.FullScreen;
        else if (!on && root.visibility === Window.FullScreen)
            root.visibility = Window.Maximized;
    }

    StackView {
        id: stack
        anchors.fill: parent
        focus: true
        initialItem: HomePage {}
        Keys.onBackPressed: event => root.back(event)
        Keys.onEscapePressed: event => root.back(event)
    }
    function back(event) {
        event.accepted = stack.depth > 1;
        if (event.accepted)
            stack.currentItem.leave();
    }
    function closePage(page) {
        if (stack.currentItem === page)
            stack.pop();
        else
            Qt.callLater(root.closePage, page);  // while it was still coming in
    }

    Item {
        id: dialogs
        anchors.fill: parent
        property var open: ({})
    }
    Component { id: dialogBox; DialogBox {} }

    Menus { id: menus; onPicked: (serial, index) => app.pick(serial, index) }
    function popMenu(anchor, menu) { menus.show(anchor, menu); }

    Rectangle {
        id: toast
        property alias text: toastText.text
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 84
        width: Math.min(toastText.implicitWidth + 36, parent.width - 32)
        height: toastText.height + 20
        radius: Math.min(22, height / 2)
        color: "#E6323232"
        opacity: 0
        visible: opacity > 0
        z: 100
        Label {
            id: toastText
            anchors.centerIn: parent
            width: Math.min(implicitWidth, root.width - 68)
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            color: "white"
            textFormat: Text.PlainText
        }
        Behavior on opacity { NumberAnimation { duration: 180 } }
        Timer { id: toastTimer; interval: 3000; onTriggered: toast.opacity = 0 }
    }

    FileDialog {
        id: picker
        fileMode: FileDialog.OpenFiles
        onAccepted: app.filesPicked(selectedFiles)
        onRejected: app.filesPicked([])
    }

    Connections {
        target: app
        function onPageAsked(file, properties) { stack.push("qrc:/qml/" + file + ".qml", properties); }
        function onNewLanguage() { stack.replace(null, "qrc:/qml/HomePage.qml", { first: "settings" }, StackView.Immediate); }
        function onToasted(text) {
            toast.text = text;
            toast.opacity = 1;
            toastTimer.restart();
        }
        function onDialogShown(dialog) {
            const now = dialogs.open[dialog.tag];
            if (now)
                now.close();
            const box = dialogBox.createObject(root.contentItem, { what: dialog });
            dialogs.open[dialog.tag] = box;
            box.open();
        }
        function onDialogClosed(tag) {
            const now = dialogs.open[tag];
            delete dialogs.open[tag];
            if (now)
                now.close();
        }
        function onDialogState(tag, busy, error) {
            const now = dialogs.open[tag];
            if (now)
                now.setState(busy, error);
        }
        function onDialogGrown(tag, items) {
            const now = dialogs.open[tag];
            if (now)
                now.grow(items);
        }
        function onFilesAsked(folders) { picker.open(); }
    }
}
