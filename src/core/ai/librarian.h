// Questions about the whole library, and where a book belongs in it: what is
// asked, and what is made of the answers (SPEC §5.8). No network, no database.
#pragma once

#include "core/ai/prompts.h"
#include "core/models/book.h"
#include "core/result.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace Librarian {

constexpr int kMaxSearches = 6;
constexpr int kMaxTitles = 8;
constexpr int kMaxCandidates = 60;
constexpr int kMaxPicks = 25;

// A question is a poor search: looking for "what are the best LLM books I
// have?" finds books about best practice. So the first step is to have it
// turned into phrases, and into titles one would expect on the subject.
struct Plan {
    QStringList searches;
    QStringList titles;
};
Prompt planPrompt(const QString &question);
// The question itself, when nothing better came back.
Plan readPlan(const QString &answer, const QString &question);

// Several ranked lists into one: a book near the top of many beats a book at
// the top of one.
QList<qint64> fuse(const QList<QList<qint64>> &lists, int limit);

struct Candidate {
    Book book;
    QString category;
};
struct Pick {
    qint64 bookId = 0;
    QString reason;
};
struct Selection {
    QList<Pick> picks; // best first
    QString explanation;
    QString shelfName;
};
Prompt selectPrompt(const QString &question, const QList<Candidate> &candidates);
// Only books that were offered, each once.
Result<Selection> readSelection(const QString &answer, const QList<Candidate> &candidates);

struct Filing {
    QString category;
    QStringList tags;
};
// `opening` is the start of the book, for one with no description.
Prompt filingPrompt(const Candidate &book, const QString &opening, const QStringList &categories,
                    const QStringList &tags);
// Names already in use come back spelled the way they are in use, and what the
// book has already is left out.
Result<Filing> readFiling(const QString &answer, const QStringList &categories, const QStringList &tags,
                          const QString &ownCategory, const QStringList &ownTags);

} // namespace Librarian
