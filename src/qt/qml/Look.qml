// The colours of the Android app.
import QtQuick

QtObject {
    readonly property bool dark: app.dark
    readonly property color accent: "#0071FF"
    readonly property color header: dark ? "#24252B" : "#2196F3"
    readonly property color page: dark ? "#18191E" : "#FFFFFF"
    readonly property color card: dark ? "#24252B" : "#EFEFF2"
    readonly property color raised: dark ? "#2A2B32" : "#FFFFFF"
    readonly property color ink: dark ? "#E6E6E6" : "#212121"
    readonly property color quiet: dark ? "#9FA0A6" : "#707075"
    readonly property color line: dark ? "#3A3B42" : "#DDDDE2"
    readonly property color link: dark ? "#5AA2FF" : "#0071FF"
    readonly property color error: dark ? "#FF6B60" : "#D32F2F"
    readonly property color good: "#32BEA6"
    readonly property color warning: dark ? "#FFB74D" : "#B26A00"
}
