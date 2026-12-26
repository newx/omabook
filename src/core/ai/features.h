// The AI features, each with a switch of its own under the one for all of them.
#pragma once

#include "core/repo/settingsrepository.h"

#include <QHash>
#include <QList>
#include <QString>

struct AiFeature {
    QString id;
    QString name;
    // What it does, and what it sends. Shown beside the switch.
    QString hint;
    // On once AI as a whole is. Only for what waits to be asked: anything that
    // spends the reader's money by itself starts off.
    bool onByDefault;
    // Whether it is no use without a key. Reading aloud can stay on this machine.
    bool needsKey = true;
};

class AiFeatures {
public:
    static const QList<AiFeature> &all();

    // Everything off, until read.
    AiFeatures() = default;
    static AiFeatures load(const SettingsRepository &settings);

    bool enabled() const { return m_enabled; }
    // The feature's own switch, whatever the one above it says.
    bool isChosen(const QString &id) const { return m_chosen.value(id, false); }
    static bool needsKey(const QString &id);
    // Both switches. The question everything but Settings should ask.
    bool allows(const QString &id) const { return m_enabled && isChosen(id); }

    Result<void> setEnabled(SettingsRepository &settings, bool enabled);
    Result<void> choose(SettingsRepository &settings, const QString &id, bool on);

private:
    bool m_enabled = false;
    QHash<QString, bool> m_chosen;
};
