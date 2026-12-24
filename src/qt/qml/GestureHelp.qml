// What the fingers do, and the choice between the two modes.
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts
import RustDesk

Rectangle {
    id: root
    property SessionBridge session
    readonly property bool touch: session ? session.state.touch : false
    implicitHeight: column.implicitHeight + 32
    color: look.page
    Flickable {
        anchors.fill: parent
        contentHeight: column.implicitHeight + 32
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ColumnLayout {
            id: column
            x: 12
            y: 16
            width: parent.width - 24
            spacing: 18
            Row {
                Layout.alignment: Qt.AlignHCenter
                Repeater {
                    model: [{ touch: false, icon: "mouse", text: app.t("Mouse mode") }, { touch: true, icon: "touch", text: app.t("Touch mode") }]
                    AbstractButton {
                        id: mode
                        required property var modelData
                        readonly property bool on: root.touch === modelData.touch
                        width: Math.min(160, column.width / 2)
                        height: 40
                        focusPolicy: Qt.NoFocus
                        text: modelData.text
                        Accessible.name: text
                        onClicked: root.session.setTouchMode(modelData.touch)
                        background: Rectangle { color: mode.on ? look.accent : look.card; radius: 8 }
                        contentItem: Item {
                            Row {
                                anchors.centerIn: parent
                                spacing: 8
                                Icon { name: mode.modelData.icon; size: 18; color: mode.on ? "#FFFFFF" : look.ink; anchors.verticalCenter: parent.verticalCenter }
                                Label { text: mode.text; color: mode.on ? "white" : look.ink; anchors.verticalCenter: parent.verticalCenter }
                            }
                        }
                    }
                }
            }
            // The mouse over the picture.
            ColumnLayout {
                id: options
                readonly property var mouse: root.session ? root.session.mouse : ({})
                component Choice: Press {
                    id: choice
                    property bool on: false
                    property int inside: 0
                    Layout.leftMargin: inside * 24
                    implicitWidth: choiceText.implicitWidth + 40
                    implicitHeight: 36
                    radius: 8
                    Accessible.role: Accessible.CheckBox
                    Accessible.checked: on
                    Accessible.name: text
                    Rectangle {
                        x: 4
                        width: 20
                        height: 20
                        radius: 4
                        anchors.verticalCenter: parent.verticalCenter
                        color: choice.on ? look.accent : "transparent"
                        border.width: choice.on ? 0 : 2
                        border.color: look.quiet
                        Icon { visible: choice.on; anchors.centerIn: parent; name: "check"; size: 18; color: "#FFFFFF" }
                    }
                    Words { id: choiceText; x: 34; anchors.verticalCenter: parent.verticalCenter; text: choice.text }
                }
                spacing: 2
                Layout.fillWidth: true
                Choice { text: app.t("Show virtual mouse"); on: options.mouse.on; onClicked: root.session.setMouse("on", on ? 0 : 1) }
                Words { visible: root.touch && options.mouse.on; text: app.t("Virtual mouse size"); Layout.leftMargin: 28 }
                RowLayout {
                    visible: root.touch && options.mouse.on
                    Layout.leftMargin: 28
                    Layout.fillWidth: true
                    Words { text: app.t("Small"); color: look.quiet; font.pixelSize: 13 }
                    Slider {
                        from: options.mouse.least
                        to: options.mouse.most
                        stepSize: 0.1
                        value: options.mouse.size
                        focusPolicy: Qt.NoFocus
                        Layout.fillWidth: true
                        Material.accent: look.accent
                        Accessible.name: app.t("Virtual mouse size")
                        onMoved: root.session.setMouse("size", value)
                    }
                    Words { text: app.t("Large"); color: look.quiet; font.pixelSize: 13 }
                }
                Choice { visible: !root.touch && options.mouse.on; inside: 1; text: app.t("Show virtual joystick"); on: options.mouse.stick; onClicked: root.session.setMouse("stick", on ? 0 : 1) }
                Choice {
                    visible: !root.touch && options.mouse.on && options.mouse.stick && options.mouse.canRelative
                    inside: 2
                    text: app.t("Relative mouse mode")
                    on: options.mouse.relative
                    onClicked: root.session.setMouse("relative", on ? 0 : 1)
                }
            }
            GridLayout {
                columns: column.width > 560 ? 6 : 3
                rowSpacing: 18
                columnSpacing: 8
                Layout.fillWidth: true
                Repeater {
                    model: [
                        { icon: "gesture_tap", gesture: app.t("One-Finger Tap"), meaning: app.t("Left Mouse") },
                        { icon: "gesture_hold", gesture: app.t("One-Long Tap"), meaning: app.t("Right Mouse") },
                        { icon: "gesture_drag", gesture: root.touch ? app.t("One-Finger Move") : app.t("Double Tap & Move"), meaning: app.t("Mouse Drag") },
                        { icon: "gesture_wheel", gesture: app.t("Three-Finger vertically"), meaning: app.t("Mouse Wheel") },
                        { icon: "gesture_pan", gesture: app.t("Two-Finger Move"), meaning: app.t("Canvas Move") },
                        { icon: "gesture_zoom", gesture: app.t("Pinch to Zoom"), meaning: app.t("Canvas Zoom") }
                    ]
                    ColumnLayout {
                        required property var modelData
                        spacing: 3
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.alignment: Qt.AlignTop
                        Icon { name: modelData.icon; size: 34; color: look.link; Layout.alignment: Qt.AlignHCenter }
                        Words { text: modelData.gesture; font.pixelSize: 12; color: look.quiet; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter; Layout.fillWidth: true }
                        Words { text: modelData.meaning; font.pixelSize: 13; font.weight: Font.Bold; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter; Layout.fillWidth: true }
                    }
                }
            }
        }
    }
}
