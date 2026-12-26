// What is asked of the model, in one place so it can be read as a set.
//
// The shared instinct: work from the text supplied, and say so when it does
// not hold an answer. A reading companion that makes something up about a book
// is worse than one that admits it cannot tell.
#pragma once

#include <QString>
#include <QStringList>

struct Prompt {
    QString instructions;
    QString text;
};

// Where a passage comes from. Any of them can be empty.
struct Whereabouts {
    QString title;
    QString author;
    QString chapter;
};

namespace Prompts {

// `mode` is "explain", "context" or "define"; anything else explains.
Prompt aboutSelection(const QString &mode, const QString &selection, const QString &surrounding,
                      const Whereabouts &where);
Prompt pageSummary(const QString &text, const Whereabouts &where);
Prompt chapterSummary(const QString &text, const Whereabouts &where);
// `soFar`: the reader has not finished, and must not be told what comes.
Prompt askBook(const QString &question, const QStringList &passages, const Whereabouts &where, bool soFar);

// The answer without the Markdown some models write anyway: headings, **bold**,
// *italics*, `code`. A star that is not marking anything up stays.
QString plain(const QString &answer);

// A long drag must not turn into a book-sized question.
constexpr qsizetype kMaxSelection = 2000;
constexpr qsizetype kMaxSurrounding = 3000;
constexpr qsizetype kMaxChapter = 200000;

} // namespace Prompts
