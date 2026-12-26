// Reading and writing books.
#pragma once

#include "core/models/book.h"
#include "core/result.h"

#include <QList>
#include <QSqlDatabase>
#include <QString>
#include <optional>

// Which slice of the library to show. Mirrors the sidebar (SPEC §5.1).
//
// Two of the kinds need an id to go with them (Category and Tag) and the rest
// do not. A C++ enum cannot carry a payload, so this is a small struct instead
// -- `id` is meaningful only for those two.
struct LibraryFilter {
    enum class Kind { All, Favorites, Reading, Queue, Completed, Archived, Category, Tag, Shelf };

    Kind kind = Kind::All;
    qint64 id = 0;

    static LibraryFilter all() { return LibraryFilter{Kind::All, 0}; }
    static LibraryFilter favorites() { return LibraryFilter{Kind::Favorites, 0}; }
    static LibraryFilter reading() { return LibraryFilter{Kind::Reading, 0}; }
    static LibraryFilter queue() { return LibraryFilter{Kind::Queue, 0}; }
    static LibraryFilter completed() { return LibraryFilter{Kind::Completed, 0}; }
    static LibraryFilter archived() { return LibraryFilter{Kind::Archived, 0}; }
    static LibraryFilter category(qint64 categoryId) { return LibraryFilter{Kind::Category, categoryId}; }
    static LibraryFilter tag(qint64 tagId) { return LibraryFilter{Kind::Tag, tagId}; }
    static LibraryFilter shelf(qint64 shelfId) { return LibraryFilter{Kind::Shelf, shelfId}; }

    // "all", "favorites", "category:<id>" and so on. Unknown input falls back
    // to All rather than showing nothing, which would look like data loss.
    static LibraryFilter parse(const QString &text);
};

// How a library listing is ordered.
enum class BookSort { RecentlyAdded, Title, Author, Progress };

// How a text query was matched. Semantic search arrives in Phase 6, once
// embeddings exist; until then this is the full-text index (SPEC §5.1).
enum class SearchStrategy { FullText, Substring, Empty };

// Sidebar badge counts, computed in one pass.
struct FilterCounts {
    qint64 all = 0;
    qint64 favorites = 0;
    qint64 reading = 0;
    qint64 queue = 0;
    qint64 completed = 0;
    qint64 archived = 0;
};

// The matches plus how they were found -- a search box may want to tell the
// user their query fell back to a plain substring match.
struct SearchResult {
    QList<Book> books;
    SearchStrategy strategy = SearchStrategy::Empty;
};

// Where a book counts as read to the end. SPEC §5.8 -- books rarely reach a
// true 1.0 because of trailing matter.
constexpr double COMPLETION_THRESHOLD = 0.98;

// Reading and writing the books table and everything joined to it.
//
// Takes a QSqlDatabase & rather than owning one: a connection belongs to one
// thread (CLAUDE.md, "Threading"), so this repository must never outlive the call that
// constructed it, and must never copy the reference into a stored
// QSqlDatabase.
class BookRepository {
public:
    explicit BookRepository(QSqlDatabase &db) : m_db(db) { }

    // Every non-archived book matching `filter`, in `sort` order -- except
    // the Queue filter, which always uses its own hand-ordered sequence, and
    // the Archived filter, which is the one place archived books appear.
    Result<QList<Book>> list(const LibraryFilter &filter, BookSort sort) const;

    // Exactly these books, in exactly this order -- used where the id
    // ordering itself is the answer and re-sorting would discard it.
    Result<QList<Book>> listIds(const QList<qint64> &ids) const;

    // Free-text search. FTS5 first; any parse error falls back to a
    // substring match rather than surfacing, and is reported through
    // `SearchResult::strategy` rather than distinguishing success/failure.
    Result<SearchResult> search(const QString &query, BookSort sort) const;

    Result<bool> isQueued(qint64 bookId) const;
    // Add to the end of the queue, or remove if already there. Returns the
    // new state.
    Result<bool> toggleQueued(qint64 bookId);
    // Rewrite the queue's order to exactly this sequence of book ids,
    // renumbering positions gaplessly from 1.
    Result<void> reorderQueue(const QList<qint64> &ordered);

    // Remove a book and everything the schema cascades from it. Named
    // deleteBook, not delete, because the latter is a C++ keyword.
    Result<void> deleteBook(qint64 bookId);
    Result<bool> toggleFavorite(qint64 bookId);
    Result<FilterCounts> counts() const;

    Result<std::optional<Book>> find(qint64 id) const;
    // The lookup that makes re-scanning idempotent (SPEC §5.2).
    Result<std::optional<Book>> findByHash(const QString &fileHash) const;
    Result<qint64> count() const;

    // Insert a book, returning its id. Returns the existing id when a book
    // with the same content hash is already present, so a re-scan is a
    // no-op.
    Result<qint64> insert(const NewBook &book);

    // Record where the reader got to. Also advances unread -> reading on
    // first sight, and -> finished past COMPLETION_THRESHOLD (SPEC §5.8).
    Result<void> saveProgress(qint64 bookId, const QString &position, double fraction);

    // Everything stored about one book, for its details page.
    Result<std::optional<BookDetails>> details(qint64 bookId) const;

    // Rewrite the editable fields. An empty title is refused; any other empty
    // field clears what was there.
    Result<void> updateDetails(qint64 bookId, const BookEdit &edit);

    // Set where a book sits in the reading lifecycle by hand. Finishing takes
    // it out of the queue; going back to unread forgets the reading dates but
    // keeps the position, so "read again" does not lose the place.
    Result<void> setStatus(qint64 bookId, BookStatus status);

    // One to five, or zero to take the rating off.
    Result<void> setRating(qint64 bookId, int rating);

    // Hide a book from every listing except Archived, or bring it back.
    // Nothing about it is lost, and re-importing its folder leaves it hidden.
    Result<void> setArchived(qint64 bookId, bool archived);

    // What the online catalogues can add that is not in BookEdit.
    Result<void> setCover(qint64 bookId, const QString &coverPath);
    Result<void> setPageCount(qint64 bookId, qint64 pages);

    // Re-record how usable a book's text is. Import is idempotent by
    // content hash, so a smarter assessment does not reach books already
    // imported -- they have to be refreshed deliberately.
    Result<void> setTextQuality(qint64 bookId, TextQuality quality);

    // Where the reader stopped, if it ever started.
    Result<std::optional<QString>> progressPosition(qint64 bookId) const;

    // Turns free text into an FTS5 MATCH expression: each whitespace-
    // separated term is stripped to alphanumerics and apostrophes, empty
    // terms dropped, and the rest quoted and prefix-starred so "moby" finds
    // "Moby-Dick" before the word is complete, and punctuation in a title
    // cannot be read as FTS operator syntax. Static and tested on its own
    // (CLAUDE.md, "Pure logic goes in static member functions").
    static QString ftsQuery(const QString &query);

private:
    // Soft-remove from the queue because the book is done, which history can
    // tell apart from having changed one's mind (SPEC §5.10).
    Result<void> finishQueued(qint64 bookId);

    Result<QList<Book>> searchFts(const QString &query, BookSort sort) const;
    Result<QList<Book>> searchSubstring(const QString &query, BookSort sort) const;

    QSqlDatabase &m_db;
};
