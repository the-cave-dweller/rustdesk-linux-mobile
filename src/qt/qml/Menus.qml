// One menu at a time, next to what opened it.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

Popup {
    id: root
    property var menu: ({ items: [], serial: 0 })
    signal picked(int serial, int index)
    parent: Overlay.overlay
    padding: 6
    margins: 8
    dim: false
    Material.elevation: 8
    background: Rectangle { color: look.raised; radius: 12; border.color: look.line; border.width: 1 }

    function show(anchor, menu) {
        if (!menu.items)
            return;
        root.menu = menu;
        const at = anchor.mapToItem(Overlay.overlay, 0, 0), room = Overlay.overlay;
        // Not from the column: it has no layout while nothing is seen.
        let wide = 0, high = 0;
        for (let i = 0; i < rows.count; ++i)
            wide = Math.max(wide, rows.itemAt(i).wants);
        width = Math.min(room.width - 16, Math.max(180, wide + 12));
        for (let i = 0; i < rows.count; ++i)
            high += rows.itemAt(i).height;
        const tall = Math.min(high + 12, room.height - 16);
        height = tall;
        x = Math.max(8, Math.min(at.x + anchor.width - width, room.width - width - 8));
        const below = at.y + anchor.height, above = at.y - tall;
        y = below + tall <= room.height - 8 ? below : above >= 8 ? above : Math.max(8, room.height - tall - 8);
        open();
    }

    contentItem: Flickable {
        contentHeight: column.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollIndicator.vertical: ScrollIndicator {}
        Column {
            id: column
            width: parent.width
            Repeater {
                id: rows
                model: root.menu.items
                delegate: Item {
                    id: item
                    required property var modelData
                    required property int index
                    width: column.width
                    height: modelData.separator ? 9 : Math.max(44, text.implicitHeight + 16)
                    readonly property real wants: modelData.separator ? 0 : text.x + Math.ceil(words.advanceWidth) + (modelData.checkable ? 34 : 8) + 4
                    TextMetrics { id: words; font: text.font; text: item.modelData.label }
                    Rectangle { visible: item.modelData.separator; width: parent.width; height: 1; color: look.line; anchors.verticalCenter: parent.verticalCenter }
                    Press {
                        visible: !item.modelData.separator
                        enabled: item.modelData.enabled
                        anchors.fill: parent
                        radius: 8
                        Accessible.name: item.modelData.label
                        onClicked: {
                            const serial = root.menu.serial;
                            root.close();
                            root.picked(serial, item.index);
                        }
                    }
                    Icon {
                        id: pic
                        visible: item.modelData.icon
                        x: 10
                        anchors.verticalCenter: parent.verticalCenter
                        name: item.modelData.icon
                        size: 20
                        color: text.color
                        opacity: item.modelData.enabled ? 1 : 0.4
                    }
                    Words {
                        id: text
                        x: item.modelData.icon ? 44 : 12
                        width: parent.width - x - (item.modelData.checkable ? 34 : 8)
                        anchors.verticalCenter: parent.verticalCenter
                        wrapMode: Text.Wrap
                        text: item.modelData.label
                        color: item.modelData.destructive ? look.error : look.ink
                        opacity: item.modelData.enabled ? 1 : 0.4
                    }
                    Icon {
                        visible: item.modelData.checkable && item.modelData.checked
                        name: "check"
                        size: 20
                        color: look.link
                        anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                    }
                }
            }
        }
    }
}
