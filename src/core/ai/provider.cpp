#include "provider.h"

namespace {

// Overridable so that nothing has to be tested against somebody else's server.
QString base(const char *variable, const QString &address) {
    const QString other = qEnvironmentVariable(variable);
    return other.isEmpty() ? address : other;
}

} // namespace

const QList<AiProvider> &AiProviders::all() {
    static const QList<AiProvider> providers {
        { QStringLiteral("openrouter"), QStringLiteral("OpenRouter"),
          base("OMABOOK_OPENROUTER_URL", QStringLiteral("https://openrouter.ai/api/v1")),
          QStringLiteral("openrouter.ai/keys"),
          // Cheap enough to press a button without thinking about it, and reads
          // a long chapter in one go.
          QStringLiteral("anthropic/claude-haiku-5.5"),
          // Many languages, because a library has books in more than one.
          QStringLiteral("baai/bge-m3"),
          // A page for a fifth of a cent, and small enough to run at home too.
          QStringLiteral("hexgrad/kokoro-82m") },
    };
    return providers;
}

const AiProvider &AiProviders::byId(const QString &id) {
    for (const AiProvider &provider : all()) {
        if (provider.id == id)
            return provider;
    }
    return all().first();
}

QString AiProviders::keyName(const AiProvider &provider) {
    return QStringLiteral("ai_") + provider.id;
}
