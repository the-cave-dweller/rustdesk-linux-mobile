import QtQuick

Menus {
    id: root
    signal chat
    onPicked: (serial, index) => index === 0 ? root.chat() : app.pick(serial, index - 1)
}
