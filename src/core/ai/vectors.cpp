#include "vectors.h"

#include <cmath>
#include <cstring>

QByteArray Vectors::pack(const QVector<float> &vector) {
    double sum = 0;
    for (const float value : vector)
        sum += double(value) * value;
    const float scale = sum > 0 && std::isfinite(sum) ? float(1.0 / std::sqrt(sum)) : 0.0f;

    QVector<float> unit = vector;
    for (float &value : unit)
        value *= scale;
    // Copied out rather than aliased: a blob's alignment is not guaranteed.
    QByteArray bytes(unit.size() * qsizetype(sizeof(float)), Qt::Uninitialized);
    if (!unit.isEmpty())
        std::memcpy(bytes.data(), unit.constData(), size_t(bytes.size()));
    return bytes;
}

Result<QVector<float>> Vectors::unpack(const QByteArray &bytes) {
    if (bytes.size() % qsizetype(sizeof(float)) != 0)
        return Error::decode(QStringLiteral("A stored vector is damaged."));
    QVector<float> vector(bytes.size() / qsizetype(sizeof(float)));
    if (!vector.isEmpty())
        std::memcpy(vector.data(), bytes.constData(), size_t(bytes.size()));
    return Result<QVector<float>>::ok(vector);
}

float Vectors::likeness(const QVector<float> &a, const QVector<float> &b) {
    if (a.size() != b.size())
        return 0.0f;
    // One accumulator and no branches, which is what the compiler vectorises.
    const float *pa = a.constData();
    const float *pb = b.constData();
    float dot = 0.0f;
    for (qsizetype i = 0; i < a.size(); ++i)
        dot += pa[i] * pb[i];
    return dot;
}
