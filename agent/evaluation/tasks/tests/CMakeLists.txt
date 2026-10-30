add_executable(tst_taskmodel tst_taskmodel.cpp)
target_link_libraries(tst_taskmodel PRIVATE taskscore Qt6::Test)
add_test(NAME tst_taskmodel COMMAND tst_taskmodel)
