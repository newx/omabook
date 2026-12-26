// ReaderSettings -- the reader's typography, exposed to QML.
//
// Writable properties, unlike most here: every one is a user's choice, and
// QML is where the user makes it. Each write is clamped, stored and announced
// through one `changed` signal, because the page takes the whole set at once.
#pragma once

#include "core/models/readerappearance.h"

#include <QObject>
#include <QString>

class ReaderSettings : public QObject {
    Q_OBJECT
    Q_PROPERTY(int font_size READ fontSize WRITE setFontSize NOTIFY changed)
    Q_PROPERTY(double line_spacing READ lineSpacing WRITE setLineSpacing NOTIFY changed)
    Q_PROPERTY(int text_width READ textWidth WRITE setTextWidth NOTIFY changed)
    Q_PROPERTY(bool justify READ justify WRITE setJustify NOTIFY changed)
    Q_PROPERTY(QString font READ font WRITE setFont NOTIFY changed)
    Q_PROPERTY(QString page READ page WRITE setPage NOTIFY changed)

public:
    explicit ReaderSettings(QObject *parent = nullptr);

    int fontSize() const { return m_appearance.fontSize; }
    double lineSpacing() const { return m_appearance.lineSpacing; }
    int textWidth() const { return m_appearance.textWidth; }
    bool justify() const { return m_appearance.justify; }
    QString font() const { return m_appearance.font; }
    QString page() const { return m_appearance.page; }

    void setFontSize(int fontSize);
    void setLineSpacing(double lineSpacing);
    void setTextWidth(int textWidth);
    void setJustify(bool justify);
    void setFont(const QString &font);
    void setPage(const QString &page);

    Q_INVOKABLE void reset();

signals:
    void changed();

private:
    void apply(const ReaderAppearance &appearance);

    ReaderAppearance m_appearance;
};
