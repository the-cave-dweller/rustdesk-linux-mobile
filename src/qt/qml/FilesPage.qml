// Transfer of files: one side at a time.
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts
import RustDesk

Page {
    id: root
    property SessionBridge session
    readonly property var f: session ? session.files : ({})
    readonly property var sheet: f.sheet || ({ title: "", actions: [] })
    function leave() { session.askClose(); }
    Component.onDestruction: if (session) session.release()
    Connections { target: root.session; function onEnded() { closePage(root); } }
    background: Rectangle { color: look.page }

    header: Header {
        leaveIcon: "close"
        leaveText: app.t("Disconnect")
        onLeaving: root.session.askClose()
        middle: Row {
            anchors.centerIn: parent
            Repeater {
                model: [{ local: true, icon: "phone", text: app.t("Local") }, { local: false, icon: "screen", text: app.t("Remote") }]
                AbstractButton {
                    id: side
                    required property var modelData
                    readonly property bool on: root.f.local === modelData.local
                    width: 104
                    height: 36
                    focusPolicy: Qt.NoFocus
                    text: modelData.text
                    Accessible.name: text
                    onClicked: root.session.showSide(modelData.local)
                    background: Rectangle { radius: 8; color: side.on ? "#FFFFFF" : "#33FFFFFF" }
                    contentItem: Item {
                        Row {
                            anchors.centerIn: parent
                            spacing: 6
                            Icon { name: side.modelData.icon; size: 18; color: side.on ? "#0071FF" : "#FFFFFF"; anchors.verticalCenter: parent.verticalCenter }
                            Label { text: side.text; color: side.on ? "#0071FF" : "white"; anchors.verticalCenter: parent.verticalCenter }
                        }
                    }
                }
            }
        }
        IconButton { name: "more"; color: "#FFFFFF"; text: app.t("More"); onClicked: popMenu(this, root.session.menu("files")) }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 4
            Layout.rightMargin: 4
            spacing: 0
            IconButton { name: "back"; text: app.t("Back"); onClicked: root.session.go("back") }
            IconButton { name: "home"; text: app.t("Home"); onClicked: root.session.go("home") }
            IconButton { name: "parent"; text: app.t("Parent directory"); onClicked: root.session.go("up") }
            ListView {
                id: crumbs
                Layout.fillWidth: true
                implicitHeight: 40
                orientation: ListView.Horizontal
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.f.crumbs || []
                // The end of a long path is what matters.
                onContentWidthChanged: Qt.callLater(positionViewAtEnd)
                delegate: Row {
                    required property var modelData
                    required property int index
                    height: 40
                    Icon { visible: index > 0; name: "arrow"; size: 16; color: look.quiet; anchors.verticalCenter: parent.verticalCenter }
                    Press {
                        width: crumb.implicitWidth + 14
                        height: 40
                        radius: 8
                        Accessible.name: modelData.name
                        onClicked: root.session.openPath(modelData.path)
                        Words { id: crumb; anchors.centerIn: parent; text: modelData.name }
                    }
                }
            }
            Spinner { visible: root.f.loading ? true : false; implicitWidth: 22; implicitHeight: 22 }
            IconButton { name: "sort"; text: app.t("Sort by"); onClicked: popMenu(this, root.session.menu("sort")) }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: look.line }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Words { visible: root.f.status ? true : false; text: root.f.status || ""; anchors.centerIn: parent; width: parent.width - 48; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter; color: look.quiet }
            ListView {
                id: list
                anchors.fill: parent
                visible: !root.f.status
                clip: true
                model: root.session ? root.session.rows : null
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                delegate: Press {
                    id: file
                    required property int index
                    required property string name
                    required property string about
                    required property string pic
                    required property bool folder
                    required property bool drive
                    required property bool chosen
                    width: ListView.view.width
                    height: 58
                    Accessible.name: name
                    onClicked: root.session.tapped(index)
                    onPressAndHold: if (!root.f.choosing && !drive) popMenu(more, root.session.menu("file", index))
                    Icon { id: icon; x: 12; anchors.verticalCenter: parent.verticalCenter; name: file.pic; size: 30; color: file.folder || file.drive ? look.link : look.quiet }
                    Column {
                        anchors { left: icon.right; leftMargin: 12; right: more.left; verticalCenter: parent.verticalCenter }
                        spacing: 2
                        Words { text: file.name; elide: Text.ElideMiddle; width: parent.width }
                        Words { visible: text; text: file.about; font.pixelSize: 12; color: look.quiet; width: parent.width }
                    }
                    IconButton {
                        id: more
                        visible: !root.f.choosing && !file.drive
                        name: "more"
                        text: app.t("More")
                        anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }
                        onClicked: popMenu(this, root.session.menu("file", file.index))
                    }
                    Rectangle {
                        visible: root.f.selecting ? true : false
                        width: 24
                        height: 24
                        radius: 12
                        anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                        color: file.chosen ? look.accent : "transparent"
                        border.width: file.chosen ? 0 : 2
                        border.color: look.quiet
                        Icon { visible: file.chosen; anchors.centerIn: parent; name: "check"; size: 18; color: "#FFFFFF" }
                    }
                }
            }
        }
        // Things chosen to be sent, or the job under way.
        Rectangle {
            visible: root.sheet.title ? true : false
            Layout.fillWidth: true
            implicitHeight: inside.implicitHeight + 20
            color: look.card
            ColumnLayout {
                id: inside
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 10; leftMargin: 14 }
                spacing: 8
                RowLayout {
                    spacing: 12
                    Spinner { visible: root.sheet.waiting ? true : false; implicitWidth: 26; implicitHeight: 26 }
                    Icon { visible: !root.sheet.waiting; name: root.sheet.icon || ""; size: 26; color: root.sheet.failed ? look.error : look.link }
                    ColumnLayout {
                        spacing: 1
                        Words { text: root.sheet.title; font.weight: Font.Medium; Layout.fillWidth: true }
                        Words { text: root.sheet.text || ""; font.pixelSize: 12; color: look.quiet; Layout.fillWidth: true }
                    }
                    Repeater {
                        model: root.sheet.actions
                        IconButton {
                            required property var modelData
                            required property int index
                            name: modelData.icon
                            text: modelData.label
                            enabled: modelData.enabled
                            onClicked: root.session.sheetAction(index)
                        }
                    }
                }
                ProgressBar { visible: root.sheet.part >= 0; value: Math.max(0, root.sheet.part || 0); Layout.fillWidth: true; Material.accent: look.accent }
            }
        }
    }
}
