cmake_minimum_required(VERSION 3.21)
project(budget LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Quick QuickControls2 Test)
qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(budget
    main.cpp
    expensemodel.cpp expensemodel.h
    categorymodel.cpp categorymodel.h
    currency.cpp currency.h
)
set_source_files_properties(Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(budget
    URI Budget
    VERSION 1.0
    QML_FILES
        Main.qml
        AppToolBar.qml
        ExpensesPage.qml
        ExpenseDelegate.qml
        SummaryPage.qml
        SummaryCard.qml
        AmountBadge.qml
        AddExpenseDialog.qml
        Theme.qml
)
target_link_libraries(budget PRIVATE Qt6::Quick Qt6::QuickControls2)

enable_testing()
add_subdirectory(tests)
