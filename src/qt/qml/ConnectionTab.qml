// The id to connect to, and the lists of devices.
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: root
    property var home
    readonly property var peers: app.peers

    ColumnLayout {
        width: Math.min(parent.width, 640)
        height: parent.height
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 6

        Rectangle {
            id: card
            Layout.fillWidth: true
            Layout.margins: 12
            Layout.bottomMargin: 2
            implicitHeight: 84
            radius: 13
            color: look.card
            Words { x: 16; y: 10; text: app.t("Remote ID"); font.pixelSize: 14; color: look.quiet }
            TextInput {
                id: field
                anchors { left: parent.left; leftMargin: 16; right: go.left; rightMargin: 46; bottom: parent.bottom; bottomMargin: 10 }
                height: 40
                verticalAlignment: TextInput.AlignVCenter
                clip: true
                color: look.ink
                selectionColor: look.accent
                selectedTextColor: "white"
                selectByMouse: true
                font.pixelSize: 26
                font.weight: Font.Medium
                inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                Accessible.name: app.t("Remote ID")
                Component.onCompleted: {
                    text = app.lastId();
                    app.showTab(app.peers.tab);
                }
                onAccepted: root.go()
                // The spaces of the number are put while it is written.
                onTextEdited: {
                    const shown = app.formatId(text);
                    if (shown !== text && cursorPosition === text.length)
                        text = shown;
                    known.model = app.suggestions(text);
                }
                onActiveFocusChanged: if (!activeFocus) known.model = []
            }
            IconButton {
                visible: field.text
                name: "clear"
                text: app.t("Clear")
                color: look.quiet
                anchors { right: go.left; bottom: parent.bottom; bottomMargin: 8 }
                onClicked: {
                    field.clear();
                    field.forceActiveFocus();
                }
            }
            IconButton {
                id: go
                name: "go"
                text: app.t("Connect")
                size: 38
                width: 56
                height: 56
                anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
                onClicked: root.go()
            }
        }

        RowLayout {
            spacing: 0
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            Repeater {
                model: app.tabs()
                IconButton {
                    required property var modelData
                    required property int index
                    name: modelData.icon
                    text: modelData.title
                    size: 22
                    color: root.peers.tab === index ? look.link : look.ink
                    onClicked: app.showTab(index)
                    Rectangle { anchors.fill: parent; anchors.margins: 2; radius: height / 2; color: look.link; opacity: root.peers.tab === parent.index ? 0.13 : 0 }
                }
            }
            Item { Layout.fillWidth: true }
            IconButton {
                name: "search"
                text: app.t("Search ID")
                onClicked: {
                    search.visible = !search.visible;
                    if (search.visible)
                        searchField.forceActiveFocus();
                    else
                        searchField.clear();
                }
            }
            IconButton { name: "more"; text: app.t("More"); onClicked: popMenu(this, app.menu("list")) }
        }

        Rectangle {
            id: search
            visible: false
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            implicitHeight: 42
            radius: 21
            color: look.card
            TextInput {
                id: searchField
                anchors { fill: parent; leftMargin: 16; rightMargin: 16 }
                verticalAlignment: TextInput.AlignVCenter
                color: look.ink
                font.pixelSize: 15
                inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                Accessible.name: app.t("Search ID")
                onTextChanged: later.restart()
                Timer { id: later; interval: 150; onTriggered: app.search(searchField.text) }
                Words { visible: !searchField.text; text: app.t("Search ID"); color: look.quiet; anchors.verticalCenter: parent.verticalCenter }
            }
        }

        Words { text: root.peers.title; font.weight: Font.Bold; font.pixelSize: 14; color: look.quiet; Layout.leftMargin: 16; Layout.fillWidth: true }

        // Which address book, and its tags.
        Rectangle {
            visible: root.peers.book
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.bottomMargin: 2
            implicitHeight: bookLine.height + tagsBox.height + 14
            radius: 13
            color: look.card
            RowLayout {
                id: bookLine
                x: 6
                y: 2
                width: parent.width - 8
                height: 42
                spacing: 0
                Press {
                    id: which
                    implicitWidth: Math.min(bookName.implicitWidth + 40, bookLine.width - 60)
                    implicitHeight: 38
                    radius: 8
                    Accessible.name: root.peers.book
                    onClicked: popMenu(which, app.menu("books"))
                    Words { id: bookName; x: 10; width: parent.width - 38; anchors.verticalCenter: parent.verticalCenter; text: root.peers.book; font.weight: Font.Medium }
                    Icon { name: "expand_more"; size: 20; anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } }
                }
                Item { Layout.fillWidth: true }
                IconButton { name: "more"; text: app.t("Tags"); onClicked: popMenu(this, app.menu("tags")) }
            }
            Flickable {
                id: tagsBox
                x: 10
                y: bookLine.height + 4
                width: parent.width - 20
                height: Math.min(tags.implicitHeight, 114)
                contentHeight: tags.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                Flow {
                    id: tags
                    width: parent.width
                    spacing: 6
                    Repeater {
                        model: root.peers.chips
                        Chip {
                            id: tag
                            required property var modelData
                            text: modelData.label
                            colour: modelData.colour
                            on: modelData.on
                            onClicked: app.toggleTag(modelData.name)
                            onPressAndHold: if (modelData.menu) popMenu(tag, app.menu("tag", modelData.name))
                            TapHandler { acceptedButtons: Qt.RightButton; onTapped: if (tag.modelData.menu) popMenu(tag, app.menu("tag", tag.modelData.name)) }
                        }
                    }
                }
            }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            visible: root.peers.devices.length > 0
            clip: true
            spacing: 8
            bottomMargin: 12
            boundsBehavior: Flickable.StopAtBounds
            ScrollIndicator.vertical: ScrollIndicator {}
            // The place is kept when only who is online changes.
            model: root.peers.devices.length
            delegate: Rectangle {
                id: device
                required property int index
                readonly property var d: root.peers.devices[index] || ({ id: "", name: "", about: "", icon: "", colour: "#808080", online: false })
                width: ListView.view.width
                height: 66
                radius: 13
                color: look.card
                Press {
                    anchors.fill: parent
                    radius: 13
                    Accessible.name: device.d.name
                    onClicked: app.openDevice(device.d.id)
                    onPressAndHold: popMenu(more, app.menu("device", device.d.id))
                }
                Rectangle {
                    x: 9
                    anchors.verticalCenter: parent.verticalCenter
                    width: 48
                    height: 48
                    radius: 9
                    color: device.d.colour
                    Icon { anchors.centerIn: parent; name: device.d.icon; size: 26; color: "#FFFFFF" }
                }
                Column {
                    anchors { left: parent.left; leftMargin: 69; right: more.left; verticalCenter: parent.verticalCenter }
                    spacing: 2
                    Row {
                        spacing: 7
                        width: parent.width
                        Rectangle { width: 9; height: 9; radius: 5; color: device.d.online ? look.good : "#9A9996"; anchors.verticalCenter: parent.verticalCenter }
                        Words { text: device.d.name; font.weight: Font.Medium; font.pixelSize: 16; width: parent.width - 16 }
                    }
                    Words { visible: text; text: device.d.about; font.pixelSize: 13; color: look.quiet; width: parent.width }
                }
                IconButton {
                    id: more
                    name: "more"
                    text: app.t("More")
                    anchors { right: parent.right; rightMargin: 2; verticalCenter: parent.verticalCenter }
                    onClicked: popMenu(this, app.menu("device", device.d.id))
                }
            }
        }
        Item {
            visible: !list.visible
            Layout.fillWidth: true
            Layout.fillHeight: true
            Spinner { visible: root.peers.loading; anchors.centerIn: parent }
            Column {
                visible: !root.peers.loading
                anchors.centerIn: parent
                width: parent.width - 48
                spacing: 16
                Icon { name: root.peers.icon; size: 56; color: look.quiet; anchors.horizontalCenter: parent.horizontalCenter }
                Words { visible: text; text: root.peers.empty; color: look.quiet; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter; width: parent.width }
                PushButton { visible: root.peers.login; text: app.t("Login"); look_: "suggested"; anchors.horizontalCenter: parent.horizontalCenter; onClicked: app.login() }
            }
        }
    }
    function go() {
        known.model = [];
        field.focus = false;
        Qt.inputMethod.hide();
        app.connectTo(field.text);
    }

    // What is already known with those letters.
    Rectangle {
        visible: known.count > 0
        x: card.x + (root.width - Math.min(root.width, 640)) / 2 + 12
        y: card.y + card.height + 4
        width: card.width - 24
        height: Math.min(known.contentHeight + 12, root.height - y - 12)
        radius: 12
        color: look.raised
        border.color: look.line
        ListView {
            id: known
            model: []
            anchors { fill: parent; margins: 6 }
            clip: true
            delegate: Press {
                required property var modelData
                width: ListView.view.width
                height: 52
                radius: 8
                Accessible.name: modelData.name
                onClicked: {
                    field.text = app.formatId(modelData.id);
                    known.model = [];
                }
                Column {
                    x: 12
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 24
                    Words { text: modelData.name; width: parent.width }
                    Words { visible: text; text: modelData.detail; font.pixelSize: 12; color: look.quiet; width: parent.width }
                }
            }
        }
    }
}
