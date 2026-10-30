import QtQuick
import QtQuick.Controls

Pane {
    id: card
    required property string name
    required property string totalText
    required property real share

    padding: Theme.spacing

    Column {
        id: content
        width: childrenRect.width
        spacing: 4

        Label {
            text: card.name
            font.bold: true
        }
        AmountBadge {
            text: card.totalText
            share: card.share
        }
        Label {
            text: qsTr("%1 % of all").arg(Math.round(card.share * 100))
            opacity: 0.7
        }
    }
}
