import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Budget

Page {
    id: page
    required property ExpenseModel expenses

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.spacing * 2
        spacing: Theme.spacing * 2

        Label {
            objectName: "totalLabel"
            text: qsTr("Total: %1").arg(page.expenses.totalText)
            font.pixelSize: Theme.titleSize
            font.bold: true
        }

        Flow {
            Layout.fillWidth: true
            spacing: Theme.spacing
            Repeater {
                model: CategoryModel {
                    source: page.expenses
                }
                delegate: SummaryCard {}
            }
        }

        Item {
            Layout.fillHeight: true
        }
    }
}
