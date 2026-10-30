#include "currency.h"

#include <QLocale>

QString Currency::format(qint64 cents)
{
    const QLocale locale(QLocale::English, QLocale::UnitedStates);
    return locale.toCurrencyString(cents / 100.0, QStringLiteral("$"));
}

qint64 Currency::parse(const QString &text, bool *ok)
{
    QString cleaned = text.trimmed();
    cleaned.remove(QLatin1Char('$'));
    cleaned.remove(QLatin1Char(','));
    bool valid = false;
    const double value = cleaned.toDouble(&valid);
    if (ok)
        *ok = valid && value >= 0;
    if (!valid)
        return 0;
    return qRound64(value * 100);
}
