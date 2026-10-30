import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Budget

ApplicationWindow {
    id: window
    required property ExpenseModel expenses

    width: 900
    height: 640
    visible: true
    title: qsTr("Budget")

    header: AppToolBar {
        id: toolBar
        onAddRequested: addDialog.open()
        onExportRequested: console.info("export of", window.expenses.count, "expenses requested")
    }

    SwipeView {
        id: pages
        anchors.fill: parent
        currentIndex: tabBar.currentIndex

        ExpensesPage {
            expenses: window.expenses
            filterText: toolBar.searchText
        }
        SummaryPage {
            expenses: window.expenses
        }
    }

    footer: TabBar {
        id: tabBar
        currentIndex: pages.currentIndex
        TabButton { text: qsTr("Expenses") }
        TabButton { text: qsTr("Summary") }
    }

    AddExpenseDialog {
        id: addDialog
        categories: window.expenses.categories()
        onExpenseEntered: (description, category, amount) => window.expenses.addExpense(description, category, amount)
    }
}
