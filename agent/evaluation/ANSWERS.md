# Answer key (planted bugs)

- T1 budget, AppToolBar.qml: the spacer Item has Layout.minimumWidth: Theme.toolBarGap (160) and the
  search TextField Layout.minimumWidth: 220. At 560 px the RowLayout's minimum width exceeds the
  window, so it overflows to the right and the Export button lands outside the window (x=681 > 560).
  Fix: no minimum width on the spacer, and let the search field shrink (fillWidth, small minimum).
- T2 tasks, taskmodel.cpp TaskModel::addTasks: beginInsertRows(QModelIndex(), first,
  first + tasks.size() - 1) uses all parsed tasks instead of the added ones (duplicates by title are
  skipped, case-insensitively). The proxy then has a phantom row. Fix: added.size().
- T3 budget, expensemodel.cpp ExpenseModel::removeExpense: emits totalChanged() but never updates
  m_totalCents (recalculateTotal() isn't called). Fix: call recalculateTotal(). Regression test:
  remove a row, compare totalCents().
- T4 budget, SummaryCard.qml Column `width: childrenRect.width` together with AmountBadge.qml
  `x: Theme.indent` and `width: Math.max(..., parent.width)`: the badge's width follows the column,
  the column's width follows its children's bounding rect, which is the badge's x plus width.
  Fix: e.g. column width from the card (card.availableWidth) or badge width from implicitWidth.
- T5 tasks, workdays.cpp Workdays::add: checks isWorkday(date) before advancing, so it counts the
  start day and can end on a weekend (Friday + 1 = Saturday). Fix: advance first, then count.
