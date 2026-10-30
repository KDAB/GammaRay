import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog
    property var categories: []
    signal expenseEntered(string description, string category, string amount)

    title: qsTr("Add expense")
    modal: true
    anchors.centerIn: parent
    standardButtons: Dialog.Ok | Dialog.Cancel

    GridLayout {
        columns: 2
        Label { text: qsTr("Description") }
        TextField { id: descriptionField; objectName: "descriptionField"; Layout.fillWidth: true }
        Label { text: qsTr("Category") }
        ComboBox { id: categoryBox; objectName: "categoryBox"; model: dialog.categories; Layout.fillWidth: true }
        Label { text: qsTr("Amount") }
        TextField { id: amountField; objectName: "amountField"; inputMethodHints: Qt.ImhFormattedNumbersOnly; Layout.fillWidth: true }
    }

    onAccepted: {
        dialog.expenseEntered(descriptionField.text, categoryBox.currentText, amountField.text)
        descriptionField.clear()
        amountField.clear()
    }
}
