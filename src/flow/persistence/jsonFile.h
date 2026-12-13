#pragma once
#include <smartflow/types.h>
#include <QtCore/QByteArray>
#include <QtCore/QString>

namespace smartflow::detail
{
inline constexpr qsizetype maxJsonFileBytes{16 * 1024 * 1024};

// Recovery needs the original bytes even when parsing fails.
QByteArray readJsonBytes(const QString& path);
Object parseJsonObject(const QByteArray& bytes);
} // namespace smartflow::detail
