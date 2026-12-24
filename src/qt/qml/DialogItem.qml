// One item of a dialog, by its kind.
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

Loader {
    id: root
    required property var modelData
    required property int index
    property var dialog
    property int offset: 0  // of the ones that came later
    readonly property var i: modelData
    property bool applies: true

    function check() {
        const at = i.onlyWhen.indexOf("=");
        applies = at < 0 || String(dialog.values[i.onlyWhen.slice(0, at)]) === i.onlyWhen.slice(at + 1);
    }
    Component.onCompleted: check()
    Connections { target: root.dialog; function onValuesTouched() { root.check(); } }
    visible: applies
    Layout.preferredHeight: applies && item ? item.implicitHeight : 0

    sourceComponent: ({ text: words, entry: i.multiline ? area : entry, check: check_, radio: radio, slider: slider, separator: separator, code: code, link: link, tiles: tiles, chips: chips, colours: colours, keys: keys })[i.kind]

    Component {
        id: words
        Words {
            text: root.i.label
            wrapMode: Text.Wrap
            font.pixelSize: root.i.quiet ? 13 : 15
            color: root.i.quiet ? look.quiet : look.ink
            bottomPadding: 6
        }
    }
    Component {
        id: entry
        Column {
            bottomPadding: 6
            Words { visible: root.i.label; text: root.i.label; font.pixelSize: 13; color: look.quiet; bottomPadding: 4; width: parent.width }
            Rectangle {
                width: parent.width
                height: 46
                radius: 8
                color: look.dark ? "#1D1E23" : look.card
                border.width: field.activeFocus ? 2 : 0
                border.color: look.accent
                TextInput {
                    id: field
                    property bool seen: false
                    anchors { fill: parent; leftMargin: 12; rightMargin: root.i.secret ? 48 : 12 }
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true
                    color: look.ink
                    selectionColor: look.accent
                    selectedTextColor: "white"
                    selectByMouse: true
                    font.pixelSize: 16
                    enabled: root.i.enabled
                    text: root.i.value
                    echoMode: root.i.secret && !seen ? TextInput.Password : TextInput.Normal
                    inputMethodHints: (root.i.digits ? Qt.ImhDigitsOnly : Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText) | (root.i.secret ? Qt.ImhSensitiveData : 0)
                    onTextChanged: root.dialog.set(root.i.key, text)
                    onAccepted: root.dialog.submit()
                    Accessible.name: root.i.label || root.i.hint
                    Component.onCompleted: if (!root.dialog.first) root.dialog.first = field
                    Words {
                        visible: !field.text && root.i.hint
                        text: root.i.hint
                        color: look.quiet
                        width: parent.width
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
                IconButton {
                    visible: root.i.secret
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    name: field.seen ? "eye_off" : "eye"
                    size: 22
                    color: look.quiet
                    text: app.t("Password")
                    onClicked: field.seen = !field.seen
                }
            }
        }
    }
    Component {
        id: area
        Column {
            Words { visible: root.i.label; text: root.i.label; font.pixelSize: 13; color: look.quiet; bottomPadding: 4; width: parent.width }
            Rectangle {
                width: parent.width
                height: 120
                radius: 8
                color: look.dark ? "#1D1E23" : look.card
                Flickable {
                    anchors { fill: parent; margins: 10 }
                    clip: true
                    contentHeight: edit.implicitHeight
                    TextEdit {
                        id: edit
                        width: parent.width
                        height: Math.max(implicitHeight, 100)
                        color: look.ink
                        font.pixelSize: 15
                        wrapMode: TextEdit.Wrap
                        text: root.i.value
                        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                        onTextChanged: root.dialog.set(root.i.key, text)
                        Component.onCompleted: if (!root.dialog.first) root.dialog.first = edit
                    }
                }
            }
        }
    }
    Component {
        id: check_
        Press {
            id: box
            property bool on: root.i.value === "Y"
            implicitHeight: Math.max(44, checkText.implicitHeight + 16)
            radius: 8
            enabled: root.i.enabled
            opacity: enabled ? 1 : 0.45
            Accessible.role: Accessible.CheckBox
            Accessible.checked: on
            Accessible.name: root.i.label
            onClicked: {
                on = !on;
                root.dialog.set(root.i.key, on ? "Y" : "");
            }
            Rectangle {
                width: 20
                height: 20
                radius: 4
                x: 4
                anchors.verticalCenter: parent.verticalCenter
                color: box.on ? look.accent : "transparent"
                border.width: box.on ? 0 : 2
                border.color: look.quiet
                Icon { visible: box.on; anchors.centerIn: parent; name: "check"; size: 18; color: "#FFFFFF" }
            }
            Words { id: checkText; x: 36; width: parent.width - x; anchors.verticalCenter: parent.verticalCenter; text: root.i.label; wrapMode: Text.Wrap }
        }
    }
    Component {
        id: radio
        Column {
            id: radios
            property string now: root.i.value
            Words { visible: root.i.label; text: root.i.label; font.pixelSize: 13; color: look.quiet; topPadding: 6; width: parent.width }
            Repeater {
                model: root.i.choices
                Press {
                    id: choice
                    required property var modelData
                    readonly property bool on: radios.now === modelData.value
                    width: radios.width
                    implicitHeight: Math.max(42, choiceText.implicitHeight + 14)
                    radius: 8
                    enabled: modelData.enabled && root.i.enabled
                    opacity: enabled ? 1 : 0.45
                    Accessible.role: Accessible.RadioButton
                    Accessible.checked: on
                    Accessible.name: modelData.label
                    onClicked: {
                        radios.now = modelData.value;
                        root.dialog.set(root.i.key, modelData.value);
                    }
                    Rectangle {
                        width: 20
                        height: 20
                        radius: 10
                        x: 4
                        anchors.verticalCenter: parent.verticalCenter
                        color: "transparent"
                        border.width: 2
                        border.color: choice.on ? look.accent : look.quiet
                        Rectangle { visible: choice.on; anchors.centerIn: parent; width: 10; height: 10; radius: 5; color: look.accent }
                    }
                    Words { id: choiceText; x: 36; width: parent.width - x; anchors.verticalCenter: parent.verticalCenter; text: choice.modelData.label; wrapMode: Text.Wrap }
                }
            }
        }
    }
    Component {
        id: slider
        RowLayout {
            Words { visible: root.i.label; text: root.i.label }
            Slider {
                id: slide
                from: root.i.from
                to: root.i.to
                stepSize: root.i.step
                value: Number(root.i.value)
                Layout.fillWidth: true
                Material.accent: look.accent
                Accessible.name: root.i.label
                onMoved: root.dialog.set(root.i.key, String(Math.round(value * 100) / 100))
            }
            Words { text: Math.round(slide.value * 100) / 100 + root.i.unit; horizontalAlignment: Text.AlignRight; Layout.preferredWidth: 58 }
        }
    }
    Component {
        id: separator
        Item { implicitHeight: 13; Rectangle { width: parent.width; height: 1; y: 6; color: look.line } }
    }
    Component {
        id: code
        Item {
            implicitHeight: 200
            Image {
                anchors.centerIn: parent
                width: 190
                height: 190
                smooth: false
                fillMode: Image.PreserveAspectFit
                source: "image://code/" + encodeURIComponent(root.i.value)
            }
        }
    }
    Component {
        id: link
        Press {
            implicitHeight: Math.max(44, linkText.implicitHeight + 16)
            radius: 8
            Accessible.name: root.i.label
            onClicked: app.dialogRun(root.dialog.what.tag, root.dialog.what.serial, root.offset + root.index)
            readonly property bool foreign: root.i.icon.startsWith("auth-") || root.i.icon.indexOf("<svg") >= 0
            Rectangle {
                id: linkIcon
                visible: root.i.icon
                x: 4
                width: 28
                height: 28
                radius: 6
                anchors.verticalCenter: parent.verticalCenter
                color: parent.foreign ? "white" : "transparent"  // those are drawn for a white background
                Icon { anchors.centerIn: parent; name: root.i.icon; size: 22 }
            }
            Words {
                id: linkText
                x: root.i.icon ? 42 : 4
                width: parent.width - x - 30
                anchors.verticalCenter: parent.verticalCenter
                text: root.i.label
                wrapMode: root.i.short ? Text.NoWrap : Text.Wrap
            }
            Icon { name: "arrow"; size: 20; color: look.quiet; anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter } }
        }
    }
    Component {
        id: tiles
        Item {
            implicitHeight: row.implicitHeight + 8
            Flow {
                id: row
                property string now: root.i.value
                width: Math.min(parent.width, root.i.choices.length * 52)
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 8
                Repeater {
                    model: root.i.choices
                    Press {
                        id: tile
                        required property var modelData
                        readonly property bool on: row.now === modelData.value
                        width: 44
                        height: 40
                        radius: 6
                        Accessible.name: modelData.label
                        onClicked: {
                            row.now = modelData.value;
                            root.dialog.set(root.i.key, modelData.value);
                        }
                        Rectangle { anchors.fill: parent; radius: 6; color: tile.on ? look.accent : "transparent"; border.width: tile.on ? 0 : 1; border.color: look.quiet }
                        Label { anchors.centerIn: parent; text: tile.modelData.label; color: tile.on ? "white" : look.ink }
                    }
                }
            }
        }
    }
    Component {
        id: chips
        Column {
            id: chosen
            property var on: root.i.value ? root.i.value.split("\n") : []
            spacing: 6
            bottomPadding: 6
            Words { visible: root.i.label; text: root.i.label; font.pixelSize: 13; color: look.quiet; width: parent.width }
            Flow {
                width: parent.width
                spacing: 8
                Repeater {
                    model: root.i.choices
                    Chip {
                        required property var modelData
                        text: modelData.label
                        colour: modelData.colour
                        on: chosen.on.indexOf(modelData.value) >= 0
                        onClicked: {
                            chosen.on = on ? chosen.on.filter(v => v !== modelData.value) : chosen.on.concat([modelData.value]);
                            root.dialog.set(root.i.key, chosen.on.join("\n"));
                        }
                    }
                }
            }
        }
    }
    Component {
        id: colours
        Flow {
            id: swatches
            property string now: root.i.value
            spacing: 12
            topPadding: 4
            bottomPadding: 8
            leftPadding: 4
            Repeater {
                model: root.i.choices
                Press {
                    id: colour
                    required property var modelData
                    readonly property bool on: swatches.now === modelData.value
                    width: 38
                    height: 38
                    Accessible.role: Accessible.RadioButton
                    Accessible.checked: on
                    Accessible.name: modelData.label || modelData.colour
                    onClicked: {
                        swatches.now = modelData.value;
                        root.dialog.set(root.i.key, modelData.value);
                    }
                    background: Item {
                        Rectangle { visible: colour.on; anchors { fill: parent; margins: -4 } radius: 23; color: "transparent"; border.width: 2; border.color: look.accent }
                        Rectangle { anchors.fill: parent; radius: 19; color: colour.modelData.colour }
                    }
                    contentItem: Item { Icon { visible: colour.on; anchors.centerIn: parent; name: "check"; size: 20; color: "#FFFFFF" } }
                }
            }
        }
    }
    Component {
        id: keys
        Item {
            implicitHeight: combination.height + 12
            Rectangle {
                id: combination
                property string shown: root.i.label
                width: parent.width
                height: shownText.implicitHeight + 36
                radius: 10
                color: look.dark ? "#1D1E23" : look.card
                border.width: activeFocus ? 2 : 0
                border.color: look.accent
                focus: true
                Component.onCompleted: if (!root.dialog.first) root.dialog.first = combination
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back)
                        return;
                    event.accepted = true;
                    if (event.isAutoRepeat)
                        return;
                    const typed = app.dialogTyped(root.dialog.what.tag, root.dialog.what.serial, root.offset + root.index, event.nativeScanCode, event.key, event.modifiers);
                    shown = typed.label;
                    root.dialog.set(root.i.key, typed.value);
                }
                MouseArea { anchors.fill: parent; onClicked: combination.forceActiveFocus() }
                Words {
                    id: shownText
                    anchors.centerIn: parent
                    width: parent.width - 24
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: combination.shown || root.i.hint
                    font.pixelSize: 17
                    font.weight: combination.shown ? Font.Bold : Font.Normal
                    color: combination.shown ? look.ink : look.quiet
                }
            }
        }
    }
}
