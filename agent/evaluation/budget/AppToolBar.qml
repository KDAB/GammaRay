import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ToolBar {
    id: toolBar
    objectName: "appToolBar"

    signal addRequested()
    signal exportRequested()
    property alias searchText: searchField.text

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.spacing
        anchors.rightMargin: Theme.spacing
        spacing: Theme.spacing

        Label {
            text: qsTr("Household budget")
            font.pixelSize: Theme.titleSize
            font.bold: true
            Layout.minimumWidth: implicitWidth
        }

        Item {
            Layout.fillWidth: true
            Layout.minimumWidth: Theme.toolBarGap
        }

        TextField {
            id: searchField
            objectName: "searchField"
            placeholderText: qsTr("Search…")
            Layout.preferredWidth: 220
            Layout.minimumWidth: 220
        }

        ToolButton {
            objectName: "addButton"
            text: qsTr("Add expense")
            onClicked: toolBar.addRequested()
        }

        ToolButton {
            id: exportButton
            objectName: "exportButton"
            text: qsTr("Export")
            onClicked: toolBar.exportRequested()
        }
    }
}
