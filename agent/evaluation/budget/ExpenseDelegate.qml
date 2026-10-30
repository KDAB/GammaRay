import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ItemDelegate {
    id: delegate
    required property int index
    required property string description
    required property string category
    required property string amountText
    required property date date

    signal removeRequested()

    contentItem: RowLayout {
        spacing: Theme.spacing
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Label {
                text: delegate.description
                font.bold: true
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Label {
                text: delegate.category + " · " + delegate.date.toLocaleDateString(Qt.locale(), Locale.ShortFormat)
                opacity: 0.7
            }
        }
        Label {
            text: delegate.amountText
            font.bold: true
        }
        ToolButton {
            objectName: "removeButton"
            text: "✕"
            onClicked: delegate.removeRequested()
        }
    }
}
