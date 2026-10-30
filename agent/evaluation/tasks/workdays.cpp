#include "workdays.h"

bool Workdays::isWorkday(const QDate &date)
{
    return date.dayOfWeek() <= 5;
}

QDate Workdays::add(const QDate &start, int workdays)
{
    QDate date = start;
    int remaining = workdays;
    while (remaining > 0) {
        if (isWorkday(date))
            --remaining;
        date = date.addDays(1);
    }
    return date;
}

int Workdays::between(const QDate &from, const QDate &to)
{
    int count = 0;
    for (QDate date = from; date < to; date = date.addDays(1)) {
        if (isWorkday(date))
            ++count;
    }
    return count;
}

bool Workdays::isOverdue(const QDate &due, const QDate &today)
{
    return due.isValid() && due < today;
}
