#include "prompts.h"

#include <QRegularExpression>

namespace {

// Answers are shown as they come (SPEC §5.5), so markup would show as markup.
const QString kStyle = QStringLiteral(
    "\n- Write plain text. No Markdown, no headings, no preamble; for a list, start each line with \"- \"."
    "\n- Write in the language of the text.");

QString lines(const Whereabouts &where) {
    QString text;
    const auto add = [&text](const QString &name, const QString &value) {
        if (!value.trimmed().isEmpty())
            text += name + QStringLiteral(": ") + value.trimmed() + QLatin1Char('\n');
    };
    add(QStringLiteral("Book"), where.title);
    add(QStringLiteral("Author"), where.author);
    add(QStringLiteral("Chapter"), where.chapter);
    return text;
}

} // namespace

Prompt Prompts::aboutSelection(const QString &mode, const QString &selection, const QString &surrounding,
                               const Whereabouts &where) {
    QString task;
    if (mode == QLatin1String("define")) {
        task = QStringLiteral(
            "Define the selected word or phrase as it is used in this passage.\n"
            "- Start with a one-line definition.\n"
            "- If the sense here differs from the everyday one, say how.\n"
            "- Add the origin or a usage note only if it helps.\n"
            "- At most 80 words.");
    } else if (mode == QLatin1String("context")) {
        task = QStringLiteral(
            "Give the context needed to understand the selected passage.\n"
            "- Where it fits in the author's argument, or in the story up to this point.\n"
            "- Background on the people, places, events, ideas or works it mentions.\n"
            "- Historical or cultural context a reader today may lack.\n"
            "- You may use general knowledge, but never invent facts about the book, and never tell what "
            "happens later in it. Say so if you are unsure.\n"
            "- At most 200 words.");
    } else {
        task = QStringLiteral(
            "Explain what the selected passage means, in plain language.\n"
            "- Say what the author is claiming or describing.\n"
            "- Unpack difficult wording, references and implications.\n"
            "- Use the surrounding text to tell who or what it refers to.\n"
            "- At most 150 words.");
    }
    return { QStringLiteral("You are a reading companion helping someone understand a book.\n") + task + kStyle,
             lines(where) + QStringLiteral("\nSurrounding text:\n") + surrounding.left(kMaxSurrounding)
                 + QStringLiteral("\n\nSelected passage:\n") + selection.left(kMaxSelection) };
}

Prompt Prompts::pageSummary(const QString &text, const Whereabouts &where) {
    return { QStringLiteral("Summarise this page of a book, using only what is on it.\n"
                            "- The main ideas, with the names and conclusions that matter.\n"
                            "- No interpretation and no outside knowledge.\n"
                            "- 3 to 5 list items, at most 120 words.") + kStyle,
             lines(where) + QStringLiteral("\nPage:\n") + text.left(kMaxSurrounding * 4) };
}

Prompt Prompts::chapterSummary(const QString &text, const Whereabouts &where) {
    return { QStringLiteral("Summarise this chapter of a book, using only what is in it.\n"
                            "- Two or three sentences on what it is about, then 4 to 8 list items with the main "
                            "points or events in order.\n"
                            "- Keep the names, terms and conclusions that later chapters may rely on.\n"
                            "- No interpretation and no outside knowledge.\n"
                            "- At most 350 words.") + kStyle,
             lines(where) + QStringLiteral("\nChapter text:\n") + text.left(kMaxChapter) };
}

Prompt Prompts::askBook(const QString &question, const QStringList &passages, const Whereabouts &where, bool soFar) {
    QString instructions = QStringLiteral(
        "You are a careful reading companion. Answer the question using only the passages given, which come "
        "from the book the reader has open.\n"
        "- If they do not support an answer, say that the text does not say.\n"
        "- At most 200 words.\n"
        "- Write plain text. No Markdown, no headings, no preamble; for a list, start each line with \"- \".\n"
        "- Write in the language of the question.");
    if (soFar)
        instructions += QStringLiteral("\n- The reader has not finished the book. Never mention anything the "
                                       "passages do not, even if you know the book.");
    return { instructions, lines(where) + QStringLiteral("\nPassages:\n")
                 + passages.join(QStringLiteral("\n---\n")) + QStringLiteral("\n\nQuestion:\n") + question };
}

QString Prompts::plain(const QString &answer) {
    // Marks count only when they hug what they mark and stand clear of the
    // words around it, or "2 * 3 * 4" and "a*b*c" would lose their stars.
    static const QRegularExpression heading(QStringLiteral("^#{1,6}[ \\t]+"), QRegularExpression::MultilineOption);
    static const QRegularExpression bullet(QStringLiteral("^([ \\t]*)[*+][ \\t]+"),
                                           QRegularExpression::MultilineOption);
    static const QRegularExpression emphasis(
        QStringLiteral("(?<![\\w*])(\\*{1,3})(?![\\s*])([^*\\n]+?)(?<!\\s)\\1(?![\\w*])"),
        QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression strong(
        QStringLiteral("(?<!\\w)__(?![\\s_])([^\\n]+?)(?<![\\s_])__(?!\\w|\\.\\w)"),
        QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression code(QStringLiteral("(?<!`)`([^`\\n]+)`(?!`)"));

    QString text = answer;
    text.remove(heading);
    text.replace(bullet, QStringLiteral("\\1- "));
    // Twice, for italics inside bold.
    for (int pass = 0; pass < 2; ++pass)
        text.replace(emphasis, QStringLiteral("\\2"));
    text.replace(strong, QStringLiteral("\\1"));
    text.replace(code, QStringLiteral("\\1"));
    return text;
}
