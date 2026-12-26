// Keys to other people's services, kept apart from the library.
//
// Not in the settings table on purpose. The database is what gets backed up,
// copied to another machine and attached to a bug report, and a key that costs
// money does not belong in any of those. This is one small file beside it,
// readable by its owner only.
#pragma once

#include "core/result.h"

#include <QString>

class KeyStore {
public:
    explicit KeyStore(const QString &path = defaultPath()) : m_path(path) { }

    // {data dir}/keys.json
    static QString defaultPath();

    // Empty when there is none, or the file cannot be read.
    QString get(const QString &name) const;
    // An empty key removes the entry.
    Result<void> set(const QString &name, const QString &key);

private:
    QString m_path;
};
