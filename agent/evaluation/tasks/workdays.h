#pragma once

#include <QDate>

// Due dates are counted in workdays, Monday to Friday.
namespace Workdays {
QDate add(const QDate &start, int workdays);
bool isWorkday(const QDate &date);
int between(const QDate &from, const QDate &to);
bool isOverdue(const QDate &due, const QDate &today);
}
