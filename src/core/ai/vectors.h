// Vectors as they are stored and compared.
#pragma once

#include "core/result.h"

#include <QByteArray>
#include <QVector>

namespace Vectors {

// Little-endian floats scaled to length one. A vector with no length stays as
// it is and is like nothing.
QByteArray pack(const QVector<float> &vector);
Result<QVector<float>> unpack(const QByteArray &bytes);

// How alike two packed vectors are, up to 1. Zero for lengths that differ:
// they came from different models.
float likeness(const QVector<float> &a, const QVector<float> &b);

} // namespace Vectors
