// A dialog of the core.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Popup {
    id: root
    property var what
    property var values: ({})
    property bool busy: false
    property string error
    property int left: what.seconds
    property bool answered: false
    property Item first
    property var extra: []  // items that came later
    signal valuesTouched

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(400, parent.width - 32)
    height: Math.min(implicitHeight, parent.height - 32)
    padding: 20
    modal: true
    focus: true
    closePolicy: what.locked ? Popup.NoAutoClose : Popup.CloseOnEscape | Popup.CloseOnPressOutside
    background: Rectangle { color: look.raised; radius: 16 }
    Overlay.modal: Rectangle { color: "#88000000" }  // Material's is white in the dark

    Component.onCompleted: {
        const v = {};
        for (const i of what.items)
            if (i.key)
                v[i.key] = i.value;
        values = v;
    }
    onOpened: (first || body).forceActiveFocus()
    onClosed: {
        // Closed by the person.
        if (!answered) {
            answered = true;
            app.dismissed(what.tag, what.serial, values);
        }
        destroy();
    }
    function close() {
        answered = true;
        visible = false;
    }
    function set(key, value) {
        if (!key || values[key] === value)
            return;
        values[key] = value;
        error = "";
        valuesTouched();
        app.dialogValue(what.tag, what.serial, key, value);
    }
    function grow(items) {
        for (const i of items)
            if (i.key)
                values[i.key] = i.value;
        extra = extra.concat(items);
    }
    function press(button) {
        counter.stop();
        app.answer(what.tag, what.serial, button, values);
    }
    function submit() {
        if (what.submit && !busy)
            press(what.submit);
    }
    function setState(busy, error) {
        root.busy = busy;
        root.error = error;
    }
    Timer {
        id: counter
        interval: 1000
        repeat: true
        running: root.visible && root.what.counting !== "" && root.left > 0
        onTriggered: {
            --root.left;
            if (root.left <= 0 && !root.what.waitButtons)
                root.press(root.what.counting);
        }
    }

    contentItem: ColumnLayout {
        id: body
        spacing: 14
        Keys.onReturnPressed: root.submit()
        Keys.onEnterPressed: root.submit()
        RowLayout {
            visible: root.what.title || root.what.icon
            spacing: 12
            Layout.fillWidth: true
            Spinner { visible: root.what.icon === "wait" }
            Icon {
                visible: root.what.icon && root.what.icon !== "wait"
                name: root.what.icon === "wait" ? "" : root.what.icon
                size: 26
                color: root.what.icon === "error" ? look.error : root.what.icon === "warning" ? look.warning : look.link
                Layout.alignment: Qt.AlignTop
            }
            Words {
                text: root.what.title
                font.pixelSize: 19
                font.weight: Font.Medium
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
        }
        Flickable {
            id: scroll
            visible: root.what.text || root.what.items.length + root.extra.length > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: column.implicitHeight
            Layout.minimumHeight: Math.min(60, column.implicitHeight)
            contentHeight: column.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollIndicator.vertical: ScrollIndicator {}
            ColumnLayout {
                id: column
                width: scroll.width
                spacing: 4
                Words {
                    visible: root.what.text
                    text: root.what.text
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                    Layout.bottomMargin: 8
                }
                Repeater {
                    model: root.what.items
                    DialogItem { dialog: root; Layout.fillWidth: true }
                }
                Repeater {
                    model: root.extra
                    DialogItem { dialog: root; offset: root.what.items.length; Layout.fillWidth: true }
                }
            }
        }
        Words {
            visible: root.error
            text: root.error
            color: look.error
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        GridLayout {
            id: buttons
            readonly property int letters: root.what.buttons.reduce((n, b) => n + b.label.length + 4, 0)
            visible: root.what.buttons.length > 0
            Layout.fillWidth: true
            columns: letters > 42 ? 1 : 9
            columnSpacing: 8
            rowSpacing: 8
            Spinner { visible: root.busy; Layout.alignment: Qt.AlignCenter }
            Repeater {
                model: root.what.buttons
                PushButton {
                    required property var modelData
                    readonly property bool counts: root.what.counting === modelData.id && root.left > 0
                    text: modelData.label + (counts ? " (" + root.left + "s)" : "")
                    look_: modelData.style
                    enabled: !(root.busy && modelData.id !== "cancel") && !(counts && root.what.waitButtons)
                    Layout.fillWidth: true
                    onClicked: root.press(modelData.id)
                }
            }
        }
    }
}
