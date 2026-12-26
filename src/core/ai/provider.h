// Who answers. The reader brings their own key.
//
// OpenRouter is the only one so far, and carries most of the others' models.
// The list is the seam for more: anything that speaks the same endpoints,
// /chat/completions, /embeddings and /audio/speech, is one more entry here and nothing else.
#pragma once

#include <QList>
#include <QString>

struct AiProvider {
    QString id;
    QString name;
    QString baseUrl;   // no trailing slash
    QString keysPage;  // where a key is made, for the hint in Settings
    QString chatModel; // until another is chosen
    QString embeddingModel;
    QString speechModel;
};

namespace AiProviders {

const QList<AiProvider> &all();
// The first one for an id nobody knows, such as one from a newer build.
const AiProvider &byId(const QString &id);
// What the key is filed under in KeyStore.
QString keyName(const AiProvider &provider);

} // namespace AiProviders
