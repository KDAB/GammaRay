import QtQuick
import QtQuick.Controls

Rectangle {
    id: badge
    property alias text: label.text
    property real share

    x: Theme.indent
    width: Math.max(label.implicitWidth + 2 * Theme.spacing, parent ? parent.width : 0)
    height: label.implicitHeight + Theme.spacing
    radius: 4
    color: Theme.badgeBackground
    border.color: share > 0.5 ? Theme.negative : Theme.accent

    Label {
        id: label
        anchors.centerIn: parent
        font.bold: true
    }
}
