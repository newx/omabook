// ReaderBridge -- the single seam between the foliate-js reader page and
// C++, exposed to QML and, through it, to the page over QWebChannel.
//
// SPEC 5.3: JavaScript owns rendering, pagination, CFI, and visible-range
// text extraction. C++ owns persistence, TTS orchestration and AI. Every
// call across this boundary is one of the small set below.
//
// Nothing here calls into the page. The handshake completes after page
// load, so the page announces itself with readerReady() first -- calling in
// before that evaluates against an undefined function and fails silently
// (CLAUDE.md, "The reader bridge").
#pragma once

#include <QObject>
#include <QString>

class ReaderBridge : public QObject {
    Q_OBJECT
    // Every property below is exposed to QML under the exact identifier
    // Reader.qml reads (e.g. `bridgeObject.last_cfi`, `bridgeObject.pdf_page`).
    // Those tokens are the contract, so they have to match here, even though
    // the C++ accessors below stay idiomatic (lastCfi(), pdfPage(), ...).
    Q_PROPERTY(QString last_cfi READ lastCfi NOTIFY lastCfiChanged)
    Q_PROPERTY(double last_fraction READ lastFraction NOTIFY lastFractionChanged)
    Q_PROPERTY(QString chapter READ chapter NOTIFY chapterChanged)
    // Not named `page`: a property named `page` would generate a
    // `pageChanged` notifier, colliding with the `pageChanged` invokable
    // below in a way moc resolves ambiguously. Hence pdf_page.
    Q_PROPERTY(int pdf_page READ pdfPage NOTIFY pdfPageChanged)
    // Non-empty means the book failed to open.
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    // The table of contents as [{label, href, depth}], and the entry the page
    // on screen falls under. JSON for the reason SidebarModel's lists are:
    // small, read-only, replaced wholesale.
    Q_PROPERTY(QString toc_json READ tocJson NOTIFY tocJsonChanged)
    Q_PROPERTY(QString toc_href READ tocHref NOTIFY tocHrefChanged)
    // The spine section on screen, or the page of a PDF, from zero. -1 until
    // there is one.
    Q_PROPERTY(int section READ section NOTIFY sectionMoved)
    // A PDF or a pre-paginated EPUB, whose type cannot be restyled.
    Q_PROPERTY(bool fixed_layout READ fixedLayout NOTIFY fixedLayoutChanged)
    // True once readerReady() has arrived from the page.
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)

public:
    explicit ReaderBridge(QObject *parent = nullptr);

    QString lastCfi() const { return m_lastCfi; }
    double lastFraction() const { return m_lastFraction; }
    QString chapter() const { return m_chapter; }
    int pdfPage() const { return m_pdfPage; }
    QString error() const { return m_error; }
    bool connected() const { return m_connected; }
    QString tocJson() const { return m_tocJson; }
    QString tocHref() const { return m_tocHref; }
    bool fixedLayout() const { return m_fixedLayout; }
    int section() const { return m_section; }

    // Called by the page on every relocate: stores all five, then emits
    // relocated().
    Q_INVOKABLE void pageChanged(const QString &cfi, double fraction, const QString &text,
                                  const QString &chapter, int page);

    // Called once the book is open, before readerReady().
    Q_INVOKABLE void bookOpened(const QString &tocJson, bool fixedLayout);

    // Called when the page on screen falls under a different contents entry.
    Q_INVOKABLE void sectionChanged(const QString &href);

    // Called on every relocate, with the position of the section on screen.
    Q_INVOKABLE void sectionShown(int section) {
        if (m_section == section)
            return;
        m_section = section;
        emit sectionMoved();
    }

    // The reader clicked a passage the model marked.
    Q_INVOKABLE void pickMark(int id) { emit markPicked(id); }

    // The answer to omabookKeepMark(): where the mark is, or an empty CFI when
    // its words could not be found.
    Q_INVOKABLE void sendMarkAnchor(int id, const QString &cfi, double fraction) {
        emit markAnchored(id, cfi, fraction);
    }

    // Called once the page has defined everything C++ may call.
    Q_INVOKABLE void readerReady();

    // Called when the book could not be opened at all.
    Q_INVOKABLE void readerFailed(const QString &message);

    // The text of the page currently on screen, cached from the last
    // pageChanged() call.
    Q_INVOKABLE QString pageText() const { return m_pageText; }

    // The reader highlighted a passage. This persists nothing -- it
    // re-emits highlightRequested() and QML (through NotesModel) owns the
    // save.
    Q_INVOKABLE void saveHighlight(const QString &cfi, const QString &text, double fraction);

    // The reader asked to write a note about a passage. Re-emits
    // noteRequested(); QML owns opening the dialog and nothing is stored
    // until it is accepted.
    Q_INVOKABLE void requestNote(const QString &cfi, const QString &text, double fraction);

    // The reader asked about a selection. `mode` is "explain", "context" or
    // "define". Re-emits assistRequested().
    Q_INVOKABLE void requestAssist(const QString &mode, const QString &text, const QString &surrounding) {
        emit assistRequested(mode, text, surrounding);
    }

    // The answer to omabookSendChapter(). A PDF gives pages instead of text;
    // an empty key says the book does not mark its chapters.
    Q_INVOKABLE void sendChapter(const QString &key, const QString &title, const QString &text, int firstPage,
                                 int lastPage) {
        emit chapterSent(key, title, text, firstPage, lastPage);
    }

signals:
    // Emitted whenever the page moves, so QML can debounce a progress save.
    // Deliberately not named pageChanged: that would collide with the
    // invokable of the same name -- see the pdf_page property comment above,
    // the same constraint applies to this signal's name.
    void relocated();

    void highlightRequested(const QString &cfi, const QString &quote, double fraction);
    void noteRequested(const QString &cfi, const QString &quote, double fraction);
    void assistRequested(const QString &mode, const QString &text, const QString &surrounding);
    void chapterSent(const QString &key, const QString &title, const QString &text, int firstPage, int lastPage);

    void sectionMoved();
    void markPicked(int id);
    void markAnchored(int id, const QString &cfi, double fraction);

    void lastCfiChanged();
    void lastFractionChanged();
    void chapterChanged();
    void pdfPageChanged();
    void errorChanged();
    void tocJsonChanged();
    void tocHrefChanged();
    void fixedLayoutChanged();
    void connectedChanged();

private:
    void setLastCfi(const QString &cfi);
    void setLastFraction(double fraction);
    void setChapter(const QString &chapter);
    void setPdfPage(int page);
    void setError(const QString &error);
    void setConnected(bool connected);

    QString m_lastCfi;
    double m_lastFraction = 0.0;
    QString m_chapter;
    int m_pdfPage = 0;
    QString m_error;
    bool m_connected = false;
    QString m_tocJson = QStringLiteral("[]");
    QString m_tocHref;
    bool m_fixedLayout = false;
    int m_section = -1;
    // Held for the TTS loop and AI page questions; not persisted.
    QString m_pageText;
};
