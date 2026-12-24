// A text of the page.
import QtQuick
import QtQuick.Controls.Material

Label {
    color: look.ink
    font.pixelSize: 15
    elide: wrapMode === Text.NoWrap ? Text.ElideRight : Text.ElideNone
    textFormat: Text.PlainText
}
