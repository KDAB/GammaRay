#pragma once

#include <QString>

// Amounts are kept in cents to avoid rounding errors.
namespace Currency {
QString format(qint64 cents);
qint64 parse(const QString &text, bool *ok = nullptr);
}
