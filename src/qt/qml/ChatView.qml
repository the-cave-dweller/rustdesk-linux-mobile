// A conversation.
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

ColumnLayout {
    id: root
    property var messages: []
    signal said(string text)
    signal read
    function focusField() { field.forceActiveFocus(); }
    spacing: 0
    onVisibleChanged: if (visible) read()

    ListView {
        id: list
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        spacing: 6
        topMargin: 12
        bottomMargin: 8
        verticalLayoutDirection: ListView.BottomToTop
        boundsBehavior: Flickable.StopAtBounds
        model: root.messages.length
        onCountChanged: {
            positionViewAtBeginning();
            if (root.visible)
                root.read();
        }
        delegate: Item {
            id: line
            required property int index
            readonly property var m: root.messages[root.messages.length - 1 - index] || ({ text: "", time: "", mine: false })
            width: ListView.view.width
            height: bubble.height
            Rectangle {
                id: bubble
                width: Math.min(Math.max(words.implicitWidth, time.implicitWidth) + 24, parent.width * 0.8)
                height: words.height + time.height + 14
                x: line.m.mine ? parent.width - width - 12 : 12
                radius: 14
                color: line.m.mine ? look.accent : look.card
                TextEdit {
                    id: words
                    x: 12
                    y: 7
                    width: parent.width - 24
                    text: line.m.text
                    readOnly: true
                    selectByMouse: true
                    activeFocusOnPress: false
                    wrapMode: Text.Wrap
                    textFormat: TextEdit.PlainText
                    font.pixelSize: 15
                    color: line.m.mine ? "white" : look.ink
                }
                Label { id: time; anchors { right: parent.right; rightMargin: 12; top: words.bottom } text: line.m.time; font.pixelSize: 11; opacity: 0.7; color: words.color }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.margins: 8
        spacing: 4
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 44
            radius: 22
            color: look.card
            TextInput {
                id: field
                anchors { fill: parent; leftMargin: 16; rightMargin: 16 }
                verticalAlignment: TextInput.AlignVCenter
                clip: true
                color: look.ink
                font.pixelSize: 15
                selectByMouse: true
                Accessible.name: app.t("Write a message")
                onAccepted: root.send()
                Words { visible: !field.text && !field.preeditText; text: app.t("Write a message"); color: look.quiet; anchors.verticalCenter: parent.verticalCenter; width: parent.width }
            }
        }
        IconButton { name: "send"; text: app.t("Send"); color: look.link; onClicked: root.send() }
    }
    function send() {
        // What the keyboard is still correcting counts as written.
        Qt.inputMethod.commit();
        if (!field.text.trim())
            return;
        said(field.text);
        field.clear();
    }
}
