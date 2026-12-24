import QtQuick
import QtQuick.Controls.Material

Page {
    id: root
    property string name
    function leave() { closePage(root); }
    background: Rectangle { color: look.page }
    header: Header { text: app.settingsTitle(root.name); leaveIcon: "back"; onLeaving: root.leave() }
    SettingsList { anchors.fill: parent; page: root.name }
}
