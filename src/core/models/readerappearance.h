// How a reflowable book is set on the page: the choices behind the reader's
// "Aa" panel. Plain data plus the rules that keep it sane; persistence is one
// settings row per field, so an older build reading a newer database simply
// ignores the fields it has never heard of.
#pragma once

#include <QSqlDatabase>
#include <QString>

struct ReaderAppearance {
    int fontSize = 100;        // percent of the book's own size
    double lineSpacing = 1.6;
    int textWidth = 720;       // widest a line of text may be, in pixels
    bool justify = false;
    QString font;              // "" is the book's own; otherwise "serif" or "sans"
    QString page = QStringLiteral("auto"); // "auto" follows the app; "light", "sepia", "dark"

    bool operator==(const ReaderAppearance &other) const;
    bool operator!=(const ReaderAppearance &other) const { return !(*this == other); }

    // Every field forced into range, and an unknown font or page back to its
    // default. Applied on the way in and on the way out: a stored value was
    // written by some build, not necessarily this one.
    static ReaderAppearance clamped(const ReaderAppearance &appearance);

    static ReaderAppearance load(QSqlDatabase &db);
    void save(QSqlDatabase &db) const;
};
