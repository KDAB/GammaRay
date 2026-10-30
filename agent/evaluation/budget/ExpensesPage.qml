import QtQuick
import QtQuick.Controls
import Budget

Page {
    id: page
    required property ExpenseModel expenses
    property string filterText

    ListView {
        id: list
        objectName: "expenseList"
        anchors.fill: parent
        clip: true
        model: page.expenses
        delegate: ExpenseDelegate {
            width: list.width
            visible: page.filterText.length === 0 || description.toLowerCase().indexOf(page.filterText.toLowerCase()) >= 0
            height: visible ? implicitHeight : 0
            onRemoveRequested: page.expenses.removeExpense(index)
        }
        ScrollBar.vertical: ScrollBar {}
    }

    Label {
        anchors.centerIn: parent
        visible: list.count === 0
        text: qsTr("No expenses yet")
    }
}
