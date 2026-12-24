// Draws the rows of core::Settings.
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

Flickable {
    id: root
    property string page
    property var sections: []
    contentHeight: column.implicitHeight + 28
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollIndicator.vertical: ScrollIndicator {}
    function refresh() { sections = app.settings(page); }
    Component.onCompleted: refresh()
    // The core learns about its server and its key a moment after the start.
    onVisibleChanged: if (visible) refresh()
    Connections { target: app; function onSettingsChanged() { root.refresh(); } }

    ColumnLayout {
        id: column
        width: Math.min(parent.width, 640) - 24
        x: (parent.width - width) / 2
        y: 14
        spacing: 16
        // By their number, so that a row that is being touched stays.
        Repeater {
            model: root.sections.length
            ColumnLayout {
                id: section
                required property int index
                readonly property var s: root.sections[index] || ({ title: "", rows: [] })
                Layout.fillWidth: true
                spacing: 6
                Words { visible: text; text: section.s.title; font.weight: Font.Bold; color: look.link; font.pixelSize: 14; Layout.leftMargin: 4; Layout.fillWidth: true }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: rows.implicitHeight
                    radius: 13
                    color: look.card
                    Column {
                        id: rows
                        width: parent.width
                        Repeater {
                            model: section.s.rows.length
                            Press {
                                id: row
                                required property int index
                                readonly property var r: section.s.rows[index] || ({ title: "", subtitle: "", value: "", icon: "", on: false, enabled: false, isSwitch: false, runs: false, edits: false, arrow: false, warning: false })
                                width: rows.width
                                implicitHeight: Math.max(54, words.implicitHeight + 20)
                                radius: 13
                                enabled: r.enabled
                                opacity: r.enabled ? 1 : 0.5
                                Accessible.name: r.title
                                onClicked: {
                                    if (r.isSwitch)
                                        app.row(root.page, section.index, index, "toggle", !r.on);
                                    else if (r.runs)
                                        app.row(root.page, section.index, index, "run");
                                }
                                Rectangle { visible: row.index > 0; width: parent.width - 28; x: 14; height: 1; color: look.line; opacity: 0.6 }
                                RowLayout {
                                    anchors { fill: parent; leftMargin: 14; rightMargin: 10 }
                                    spacing: 12
                                    Icon { visible: row.r.icon; name: row.r.icon; size: 22 }
                                    ColumnLayout {
                                        id: words
                                        spacing: 1
                                        Layout.fillWidth: true
                                        Words { text: row.r.title; wrapMode: Text.Wrap; Layout.fillWidth: true }
                                        Words { visible: text; text: row.r.subtitle; font.pixelSize: 12; color: look.quiet; wrapMode: Text.Wrap; Layout.fillWidth: true }
                                    }
                                    Icon { visible: row.r.warning; name: "warning"; size: 20; color: look.warning }
                                    Words { visible: text; text: row.r.value; color: look.quiet; font.pixelSize: 14; elide: Text.ElideMiddle; Layout.maximumWidth: row.width * 0.45 }
                                    IconButton { visible: row.r.edits; name: "edit"; size: 20; text: app.t("Edit"); onClicked: app.row(root.page, section.index, row.index, "edit") }
                                    Toggle {
                                        visible: row.r.isSwitch
                                        checked: row.r.on
                                        Accessible.name: row.r.title
                                        onToggled: {
                                            app.row(root.page, section.index, row.index, "toggle", checked);
                                            checked = Qt.binding(() => row.r.on);
                                        }
                                    }
                                    Icon { visible: row.r.arrow; name: "arrow"; size: 20; color: look.quiet }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
