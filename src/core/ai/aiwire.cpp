#include "aiwire.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

QJsonObject message(const QString &role, const QString &content) {
    return { { QStringLiteral("role"), role }, { QStringLiteral("content"), content } };
}

// Prices come as strings, in dollars for one token.
double perMillion(const QJsonValue &value) {
    bool ok = false;
    const double price = value.toVariant().toString().toDouble(&ok);
    return ok && price >= 0 ? price * 1e6 : -1;
}

QString dollars(double amount) {
    return QStringLiteral("$") + QString::number(amount, 'f', amount > 0 && amount < 0.095 ? 3 : 2);
}

} // namespace

QString AiModel::priceLine() const {
    if (promptPrice < 0)
        return QString();
    if (promptPrice == 0 && answerPrice <= 0)
        return QStringLiteral("free");
    // An embedding model has no answer to charge for.
    if (answerPrice <= 0)
        return QStringLiteral("%1 per million tokens").arg(dollars(promptPrice));
    return QStringLiteral("%1 in, %2 out per million tokens").arg(dollars(promptPrice), dollars(answerPrice));
}

QByteArray AiWire::chatBody(const QString &model, const QString &instructions, const QString &text, int maxTokens) {
    const QJsonObject body {
        { QStringLiteral("model"), model },
        { QStringLiteral("max_tokens"), maxTokens },
        { QStringLiteral("messages"), QJsonArray { message(QStringLiteral("system"), instructions),
                                                   message(QStringLiteral("user"), text) } },
    };
    return QJsonDocument(body).toJson(QJsonDocument::Compact);
}

QByteArray AiWire::embeddingBody(const QString &model, const QStringList &texts) {
    const QJsonObject body {
        { QStringLiteral("model"), model },
        { QStringLiteral("input"), QJsonArray::fromStringList(texts) },
        { QStringLiteral("encoding_format"), QStringLiteral("float") },
    };
    return QJsonDocument(body).toJson(QJsonDocument::Compact);
}

QByteArray AiWire::speechBody(const QString &model, const QString &voice, const QString &text) {
    const QJsonObject body {
        { QStringLiteral("model"), model },
        { QStringLiteral("input"), text },
        { QStringLiteral("voice"), voice },
        { QStringLiteral("response_format"), QStringLiteral("mp3") },
    };
    return QJsonDocument(body).toJson(QJsonDocument::Compact);
}

Result<QByteArray> AiWire::readSpeech(int status, const QByteArray &body, const QString &provider) {
    const QString problem = errorIn(status, body, provider);
    if (!problem.isEmpty())
        return Error::net(problem);
    // Saved, this would be a file that never plays.
    if (body.isEmpty() || body.startsWith('{') || body.startsWith('<'))
        return Error::decode(QStringLiteral("%1 answered with something that is not sound.").arg(provider));
    return Result<QByteArray>::ok(body);
}

Result<QStringList> AiWire::readVoices(int status, const QByteArray &body, const QString &provider) {
    const QString problem = errorIn(status, body, provider);
    if (!problem.isEmpty())
        return Error::net(problem);
    QStringList voices;
    for (const QJsonValue &entry : QJsonDocument::fromJson(body).object().value(QStringLiteral("voices")).toArray()) {
        const QString name = entry.isString() ? entry.toString() : entry[QStringLiteral("id")].toString();
        if (!name.isEmpty())
            voices.append(name);
    }
    if (voices.isEmpty())
        return Error::net(QStringLiteral("%1 did not list any voices.").arg(provider));
    return Result<QStringList>::ok(voices);
}

bool AiWire::isPassing(int status) {
    return status == 429 || status == 502 || status == 503;
}

QString AiWire::errorIn(int status, const QByteArray &body, const QString &provider) {
    const QJsonObject object = QJsonDocument::fromJson(body).object();
    QJsonObject error = object.value(QStringLiteral("error")).toObject();
    if (error.isEmpty())
        error = object.value(QStringLiteral("choices")).toArray().at(0).toObject()
                    .value(QStringLiteral("error")).toObject();
    if (status >= 200 && status < 300 && error.isEmpty())
        return QString();

    const int code = status >= 200 && status < 300 ? error.value(QStringLiteral("code")).toVariant().toInt() : status;
    switch (code) {
    case 401:
        return QStringLiteral("%1 does not accept the key. Check it in Settings.").arg(provider);
    case 402:
        return QStringLiteral("The %1 account is out of credit.").arg(provider);
    case 429:
        return QStringLiteral("%1 is asking for fewer requests. Try again in a minute.").arg(provider);
    default:
        break;
    }
    const QString said = error.value(QStringLiteral("message")).toString().simplified().left(200);
    return said.isEmpty() ? QStringLiteral("%1 answered with an error (%2).").arg(provider).arg(code)
                          : QStringLiteral("%1 says: %2").arg(provider, said);
}

Result<QString> AiWire::readChat(int status, const QByteArray &body, const QString &provider) {
    const QString problem = errorIn(status, body, provider);
    if (!problem.isEmpty())
        return Error::net(problem);

    const QJsonObject choice = QJsonDocument::fromJson(body).object()
                                   .value(QStringLiteral("choices")).toArray().at(0).toObject();
    const QString text = choice.value(QStringLiteral("message")).toObject()
                             .value(QStringLiteral("content")).toString().trimmed();
    if (!text.isEmpty())
        return Result<QString>::ok(text);
    // A model that thinks before it speaks can spend the whole allowance on it.
    if (choice.value(QStringLiteral("finish_reason")).toString() == QLatin1String("length"))
        return Error::net(QStringLiteral("The model ran out of room before it answered. Try another model."));
    return Error::net(QStringLiteral("The model gave no answer."));
}

Result<QList<QVector<float>>> AiWire::readEmbeddings(int status, const QByteArray &body, const QString &provider,
                                                     qsizetype expected) {
    const QString problem = errorIn(status, body, provider);
    if (!problem.isEmpty())
        return Error::net(problem);

    const Error incomplete = Error::net(QStringLiteral("%1 sent back an incomplete answer.").arg(provider));
    const QJsonArray data = QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray();
    if (data.size() != expected)
        return incomplete;

    QList<QVector<float>> vectors(expected);
    for (qsizetype i = 0; i < data.size(); ++i) {
        const QJsonObject entry = data.at(i).toObject();
        const qsizetype index = entry.value(QStringLiteral("index")).toInteger(i);
        const QJsonArray numbers = entry.value(QStringLiteral("embedding")).toArray();
        if (index < 0 || index >= expected || numbers.isEmpty() || !vectors.at(index).isEmpty())
            return incomplete;
        QVector<float> &vector = vectors[index];
        vector.reserve(numbers.size());
        for (const QJsonValue &number : numbers)
            vector.append(static_cast<float>(number.toDouble()));
    }
    return Result<QList<QVector<float>>>::ok(vectors);
}

Result<QList<AiModel>> AiWire::readModels(int status, const QByteArray &body, const QString &provider) {
    const QString problem = errorIn(status, body, provider);
    if (!problem.isEmpty())
        return Error::net(problem);

    QList<AiModel> models;
    for (const QJsonValue &value : QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray()) {
        const QJsonObject entry = value.toObject();
        AiModel model;
        model.id = entry.value(QStringLiteral("id")).toString();
        // Half the price, and the answer comes hours later.
        if (model.id.isEmpty() || model.id.endsWith(QLatin1String(":batch")))
            continue;
        const QJsonObject pricing = entry.value(QStringLiteral("pricing")).toObject();
        model.promptPrice = perMillion(pricing.value(QStringLiteral("prompt")));
        model.answerPrice = perMillion(pricing.value(QStringLiteral("completion")));
        model.context = entry.value(QStringLiteral("context_length")).toInteger();
        for (const QJsonValue &voice : entry.value(QStringLiteral("supported_voices")).toArray())
            model.voices.append(voice.toString());
        models.append(model);
    }
    if (models.isEmpty())
        return Error::net(QStringLiteral("%1 did not list any models.").arg(provider));
    return Result<QList<AiModel>>::ok(models);
}

QByteArray AiWire::jsonIn(const QString &answer, QChar open) {
    const QChar close = open == QLatin1Char('{') ? QLatin1Char('}') : QLatin1Char(']');
    for (qsizetype start = answer.indexOf(open); start >= 0; start = answer.indexOf(open, start + 1)) {
        int depth = 0;
        bool inString = false;
        for (qsizetype i = start; i < answer.size(); ++i) {
            const QChar c = answer.at(i);
            if (inString) {
                if (c == QLatin1Char('\\'))
                    ++i;
                else if (c == QLatin1Char('"'))
                    inString = false;
            } else if (c == QLatin1Char('"')) {
                inString = true;
            } else if (c == open) {
                ++depth;
            } else if (c == close && --depth == 0) {
                const QByteArray candidate = answer.mid(start, i - start + 1).toUtf8();
                if (!QJsonDocument::fromJson(candidate).isNull())
                    return candidate;
                break; // "[sic]", say; the real one may follow
            }
        }
    }
    return QByteArray();
}
