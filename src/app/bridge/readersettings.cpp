#include "readersettings.h"

#include "core/db/database.h"

ReaderSettings::ReaderSettings(QObject *parent)
    : QObject(parent), m_appearance(ReaderAppearance::load(Database::forCurrentThread().connection())) { }

void ReaderSettings::setFontSize(int fontSize) {
    ReaderAppearance next = m_appearance;
    next.fontSize = fontSize;
    apply(next);
}

void ReaderSettings::setLineSpacing(double lineSpacing) {
    ReaderAppearance next = m_appearance;
    next.lineSpacing = lineSpacing;
    apply(next);
}

void ReaderSettings::setTextWidth(int textWidth) {
    ReaderAppearance next = m_appearance;
    next.textWidth = textWidth;
    apply(next);
}

void ReaderSettings::setJustify(bool justify) {
    ReaderAppearance next = m_appearance;
    next.justify = justify;
    apply(next);
}

void ReaderSettings::setFont(const QString &font) {
    ReaderAppearance next = m_appearance;
    next.font = font;
    apply(next);
}

void ReaderSettings::setPage(const QString &page) {
    ReaderAppearance next = m_appearance;
    next.page = page;
    apply(next);
}

void ReaderSettings::reset() {
    apply(ReaderAppearance());
}

void ReaderSettings::apply(const ReaderAppearance &appearance) {
    const ReaderAppearance next = ReaderAppearance::clamped(appearance);
    if (m_appearance == next)
        return;

    m_appearance = next;
    m_appearance.save(Database::forCurrentThread().connection());
    emit changed();
}
