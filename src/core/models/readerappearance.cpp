#include "core/models/readerappearance.h"

#include "core/repo/settingsrepository.h"

#include <QStringList>
#include <QtGlobal>

namespace {

const QString FONT_SIZE = QStringLiteral("reader_font_size");
const QString LINE_SPACING = QStringLiteral("reader_line_spacing");
const QString TEXT_WIDTH = QStringLiteral("reader_text_width");
const QString JUSTIFY = QStringLiteral("reader_justify");
const QString FONT = QStringLiteral("reader_font");
const QString PAGE = QStringLiteral("reader_page");

void put(SettingsRepository &settings, const QString &key, const QString &value) {
    const Result<void> saved = settings.set(key, value);
    if (saved.isErr())
        qWarning("could not save %s: %s", qUtf8Printable(key), qUtf8Printable(saved.error().message));
}

} // namespace

bool ReaderAppearance::operator==(const ReaderAppearance &other) const {
    return fontSize == other.fontSize && qFuzzyCompare(lineSpacing, other.lineSpacing)
        && textWidth == other.textWidth && justify == other.justify && font == other.font
        && page == other.page;
}

ReaderAppearance ReaderAppearance::clamped(const ReaderAppearance &appearance) {
    const ReaderAppearance defaults;
    ReaderAppearance result = appearance;

    result.fontSize = qBound(60, appearance.fontSize, 250);
    // toDouble() on a corrupt row gives 0, and a NaN would survive qBound.
    result.lineSpacing = appearance.lineSpacing > 0 ? qBound(1.0, appearance.lineSpacing, 2.4)
                                                    : defaults.lineSpacing;
    result.textWidth = qBound(400, appearance.textWidth, 1600);

    if (!QStringList { QString(), QStringLiteral("serif"), QStringLiteral("sans") }
             .contains(appearance.font))
        result.font = defaults.font;
    if (!QStringList { QStringLiteral("auto"), QStringLiteral("light"), QStringLiteral("sepia"),
                       QStringLiteral("dark") }
             .contains(appearance.page))
        result.page = defaults.page;
    return result;
}

ReaderAppearance ReaderAppearance::load(QSqlDatabase &db) {
    const SettingsRepository settings(db);
    const ReaderAppearance defaults;

    ReaderAppearance stored;
    stored.fontSize = settings.getOr(FONT_SIZE, QString::number(defaults.fontSize)).toInt();
    stored.lineSpacing = settings.getOr(LINE_SPACING, QString::number(defaults.lineSpacing)).toDouble();
    stored.textWidth = settings.getOr(TEXT_WIDTH, QString::number(defaults.textWidth)).toInt();
    stored.justify = settings.getOr(JUSTIFY, QStringLiteral("0")) == QLatin1String("1");
    stored.font = settings.getOr(FONT, defaults.font);
    stored.page = settings.getOr(PAGE, defaults.page);
    return clamped(stored);
}

void ReaderAppearance::save(QSqlDatabase &db) const {
    SettingsRepository settings(db);
    put(settings, FONT_SIZE, QString::number(fontSize));
    put(settings, LINE_SPACING, QString::number(lineSpacing));
    put(settings, TEXT_WIDTH, QString::number(textWidth));
    put(settings, JUSTIFY, justify ? QStringLiteral("1") : QStringLiteral("0"));
    put(settings, FONT, font);
    put(settings, PAGE, page);
}
