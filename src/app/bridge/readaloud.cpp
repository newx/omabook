#include "readaloud.h"

#include "core/db/database.h"
#include "core/import/pdf.h"
#include "core/repo/bookrepository.h"
#include "core/repo/settingsrepository.h"
#include "core/tts/chunker.h"
#include "core/tts/speechcache.h"

#include <QFile>
#include <QFutureWatcher>
#include <QtConcurrent>

namespace {

const QString kReadAloud = QStringLiteral("read_aloud");
const QString kProvider = QStringLiteral("provider");
const QString kLocal = QStringLiteral("local");
const QString kSystem = QStringLiteral("system");
const QString kSourceKey = QStringLiteral("read_aloud_source");
const QString kSpeedKey = QStringLiteral("read_aloud_speed");
const QString kLocalModel = QStringLiteral("kokoro");
// The pick of the American male voices in Kokoro's own published grades. The
// provider's usual model is the same one, so it has it too.
const QString kUsualVoice = QStringLiteral("am_michael");
constexpr qint64 kCacheBytes = 200LL * 1024 * 1024;
// Plates and blank versos are turned past; a scan has nothing but.
constexpr int kMostBlankPages = 8;

SettingsRepository settings() {
    return SettingsRepository(Database::forCurrentThread().connection());
}

void keep(const QString &key, const QString &value) {
    SettingsRepository repository = settings();
    const Result<void> saved = repository.set(key, value);
    if (saved.isErr())
        qWarning("read aloud: %s", qUtf8Printable(saved.error().message));
}

SpeechCache cache() {
    return SpeechCache(Db::cacheDir() + QStringLiteral("/tts"));
}

} // namespace

ReadAloud::ReadAloud(QObject *parent) : QObject(parent) {
    QString address = qEnvironmentVariable("KOKORO_URL", QStringLiteral("http://localhost:8880"));
    while (address.endsWith(QLatin1Char('/')))
        address.chop(1);
    AiProvider local;
    local.id = kLocal;
    local.name = QStringLiteral("The speech server on this computer");
    local.baseUrl = address + QStringLiteral("/v1");
    m_local.setProvider(local, QString());

    const SettingsRepository stored = settings();
    m_source = stored.getOr(kSourceKey, kProvider);
    bool number = false;
    const double speed = stored.getOr(kSpeedKey, QString()).toDouble(&number);
    m_speed = number ? qBound(0.5, speed, 2.0) : 1.0;
    cache().trim(kCacheBytes);
}

void ReadAloud::setAi(AiSettings *ai) {
    if (m_ai == ai)
        return;
    m_ai = ai;
    if (ai)
        connect(ai, &AiSettings::changed, this, [this] {
            if (m_speaking && !m_ai->allows(kReadAloud))
                stop();
            emit settingsChanged();
        });
    emit aiChanged();
    emit settingsChanged();
}

AiClient &ReadAloud::client() {
    return m_source == kLocal ? m_local : m_ai->client();
}

// --- Which voice -----------------------------------------------------------

QString ReadAloud::localAddress() const {
    return QUrl(qEnvironmentVariable("KOKORO_URL", QStringLiteral("http://localhost:8880"))).authority();
}

QString ReadAloud::settingName(const QString &what) const {
    // Voices are a model's own, and models a provider's.
    return QStringLiteral("read_aloud_%1.%2").arg(what, m_source == kProvider && m_ai ? m_ai->provider() : m_source);
}

void ReadAloud::setSource(const QString &source) {
    if (source == m_source || !QStringList { kProvider, kLocal, kSystem }.contains(source))
        return;
    stop();
    m_source = source;
    keep(kSourceKey, source);
    m_voicesProblem.clear();
    emit settingsChanged();
    emit voicesChanged();
    loadVoices();
}

QString ReadAloud::model() const {
    if (m_source != kProvider || !m_ai)
        return m_source == kLocal ? kLocalModel : QString();
    const QString chosen = settings().getOr(settingName(QStringLiteral("model")), QString());
    return chosen.isEmpty() ? AiProviders::byId(m_ai->provider()).speechModel : chosen;
}

void ReadAloud::setModel(const QString &model) {
    if (m_source != kProvider)
        return;
    stop();
    keep(settingName(QStringLiteral("model")), model.trimmed());
    keep(settingName(QStringLiteral("voice")), QString());
    emit settingsChanged();
    emit voicesChanged();
}

QString ReadAloud::voice() const {
    const QString chosen = settings().getOr(settingName(QStringLiteral("voice")), QString());
    if (!chosen.isEmpty())
        return chosen;
    const QStringList known = voices();
    if (known.isEmpty() || known.contains(kUsualVoice))
        return kUsualVoice;
    return known.first();
}

void ReadAloud::setVoice(const QString &voice) {
    stop();
    keep(settingName(QStringLiteral("voice")), voice.trimmed());
    emit settingsChanged();
}

void ReadAloud::setSpeed(double speed) {
    const double bounded = qBound(0.5, speed, 2.0);
    if (qFuzzyCompare(bounded, m_speed))
        return;
    m_speed = bounded;
    keep(kSpeedKey, QString::number(bounded));
    emit settingsChanged();
}

void ReadAloud::loadVoices() {
    if (!m_ai || !m_ai->enabled() || m_source == kSystem)
        return;
    if (m_source == kLocal) {
        m_local.voices(this, [this](const Result<QStringList> &answer) {
            m_localVoices = answer.isOk() ? answer.value() : QStringList();
            m_voicesProblem = answer.isErr() ? answer.error().message : QString();
            emit voicesChanged();
            emit settingsChanged();
        });
        return;
    }
    if (!m_models.isEmpty())
        return;
    m_ai->client().models(AiClient::Models::Speech, this, [this](const Result<QList<AiModel>> &answer) {
        m_models = answer.isOk() ? answer.value() : QList<AiModel>();
        m_voicesProblem = answer.isErr() ? answer.error().message : QString();
        emit voicesChanged();
        emit settingsChanged();
    });
}

QStringList ReadAloud::models() const {
    QStringList names;
    for (const AiModel &known : m_models)
        names.append(known.id);
    return names;
}

QStringList ReadAloud::voices() const {
    if (m_source == kLocal)
        return m_localVoices;
    const QString current = model();
    for (const AiModel &known : m_models) {
        if (known.id == current)
            return known.voices;
    }
    return {};
}

QString ReadAloud::voicesNote() const {
    if (!m_voicesProblem.isEmpty() || m_source != kProvider)
        return m_voicesProblem;
    const QString current = model();
    for (const AiModel &known : m_models) {
        if (known.id == current)
            return known.priceLine();
    }
    return m_models.isEmpty() ? QString() : QStringLiteral("not one that is listed");
}

// --- The loop --------------------------------------------------------------

QString ReadAloud::pathAt(qsizetype index) const {
    return cache().pathFor(m_source + QLatin1Char('/') + model(), voice(), textAt(index));
}

void ReadAloud::start(const QString &text, int pdfPage, bool onward) {
    end(QString());
    if (!m_ai)
        return;
    if (!m_ai->allows(kReadAloud) || (m_source == kProvider && !m_ai->hasKey())) {
        end(m_ai->allows(kReadAloud) ? QStringLiteral("Add your %1 key in Settings, or choose another voice there.")
                                           .arg(m_ai->providerName())
                                     : m_ai->refusal(kReadAloud));
        return;
    }
    m_speaking = true;
    m_onward = onward;
    m_blankPages = 0;
    readPage(text, pdfPage);
}

void ReadAloud::nextPage(const QString &text, int pdfPage) {
    if (m_speaking)
        readPage(text, pdfPage);
}

void ReadAloud::readPage(const QString &text, int pdfPage) {
    m_status = QStringLiteral("Preparing the voice…");
    emit changed();
    if (!text.trimmed().isEmpty() || pdfPage <= 0) {
        speakPage(text);
        return;
    }
    const Result<std::optional<Book>> book =
        BookRepository(Database::forCurrentThread().connection()).find(m_bookId);
    if (book.isErr() || !book.value()) {
        fail(book.isErr() ? book.error().message : QStringLiteral("The book is no longer in the library."));
        return;
    }
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, run = m_generation] {
        watcher->deleteLater();
        if (run == m_generation)
            speakPage(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([path = book.value()->readablePath(), pdfPage] {
        return Pdf::extractText(path, pdfPage, pdfPage).value_or(QString());
    }));
}

void ReadAloud::speakPage(const QString &text) {
    m_pieces = Tts::chunk(text);
    m_at = 0;
    if (!m_pieces.isEmpty()) {
        m_blankPages = 0;
        speak();
        return;
    }
    if (!m_onward || ++m_blankPages > kMostBlankPages)
        end(QStringLiteral("There is no text here to read."));
    else
        emit pageWanted();
}

void ReadAloud::speak() {
    if (m_source == kSystem) {
        m_status.clear();
        emit changed();
        emit sayText(textAt(m_at));
        return;
    }
    const QString path = pathAt(m_at);
    m_waiting = !cache().has(path);
    if (m_waiting) {
        m_status = QStringLiteral("Preparing the voice…");
        emit changed();
        fetch(m_at);
        return;
    }
    m_status.clear();
    emit changed();
    emit playFile(path);
    // While this one plays: making a piece takes less time than saying it.
    fetch(m_at + 1);
}

void ReadAloud::fetch(qsizetype index) {
    if (index >= m_pieces.size() || m_fetching == index || cache().has(pathAt(index)))
        return;
    if (m_call)
        m_call->stop();
    m_fetching = index;
    m_call = client().speech(model(), voice(), textAt(index), this,
                             [this, path = pathAt(index), run = m_generation](const Result<QByteArray> &audio) {
        if (run != m_generation)
            return;
        m_fetching = -1;
        const Result<void> kept = audio.isErr() ? Result<void>(audio.error()) : cache().put(path, audio.value());
        // One made ahead is asked for again when its turn comes, and it is
        // time enough then to give up.
        if (kept.isErr() && m_waiting)
            fail(kept.error().message);
        else if (kept.isErr())
            qWarning("read aloud: %s", qUtf8Printable(kept.error().message));
        else if (m_waiting)
            speak();
    });
}

void ReadAloud::pieceFinished() {
    if (!m_speaking || m_waiting)
        return;
    if (++m_at < m_pieces.size()) {
        speak();
        return;
    }
    m_pieces.clear();
    if (m_onward)
        emit pageWanted();
    else
        end(QString());
}

void ReadAloud::playerFailed(const QString &message) {
    if (!m_speaking)
        return;
    // A file that will not play would not play the next time either.
    if (m_source != kSystem && !m_pieces.isEmpty())
        QFile::remove(pathAt(m_at));
    fail(message);
}

void ReadAloud::endOfBook() {
    if (m_speaking)
        end(QStringLiteral("That was the end of the book."));
}

void ReadAloud::togglePause() {
    if (!m_speaking)
        return;
    m_paused = !m_paused;
    emit changed();
    emit pauseWanted(m_paused);
}

void ReadAloud::fail(const QString &message) {
    end(message);
}

void ReadAloud::stop() {
    if (m_speaking)
        end(QString());
}

void ReadAloud::end(const QString &status) {
    ++m_generation;
    if (m_call)
        m_call->stop();
    m_fetching = -1;
    m_waiting = false;
    m_pieces.clear();
    m_at = 0;
    const bool was = m_speaking;
    m_speaking = false;
    m_paused = false;
    m_status = status;
    emit changed();
    if (was)
        emit silenceWanted();
}
