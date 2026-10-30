qt_add_executable(tst_expensemodel
    tst_expensemodel.cpp
    ../expensemodel.cpp
    ../currency.cpp
)
target_include_directories(tst_expensemodel PRIVATE ..)
target_link_libraries(tst_expensemodel PRIVATE Qt6::Qml Qt6::Test)
add_test(NAME tst_expensemodel COMMAND tst_expensemodel)
