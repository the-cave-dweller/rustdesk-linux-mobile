import QtQuick

Image {
    property string name
    property color color: look.ink
    property int size: 24
    width: size
    height: size
    sourceSize: Qt.size(size, size)
    // Besides the ones of the program, a drawing that a server sent as SVG.
    source: !name ? "" : name.indexOf("<svg") >= 0 ? "image://drawing/" + encodeURIComponent(name) : "image://icon/" + name + "/" + String(color).slice(-6)
    opacity: color.a
}
