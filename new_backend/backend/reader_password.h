#pragma once
#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <QString>

namespace library {
inline QString encodeReaderPassword(const QString &password, QByteArray salt = {})
{
    if (salt.isEmpty()) {
        for (int i = 0; i < 4; ++i) {
            const quint32 random = QRandomGenerator::system()->generate();
            salt.append(reinterpret_cast<const char *>(&random), sizeof random);
        }
    }
    const auto key = QPasswordDigestor::deriveKeyPbkdf2(
        QCryptographicHash::Sha256, password.toUtf8(), salt, 600000, 32);
    return QStringLiteral("$pbkdf2-sha256$600000$") + QString::fromLatin1(salt.toHex())
        + "$" + QString::fromLatin1(key.toHex());
}

inline bool matchesReaderPassword(const QString &stored, const QString &password)
{
    // 兼容一次性演示脚本中的旧账号。
    if (!stored.startsWith("$pbkdf2-sha256$")) return stored == password;
    const auto salt = QByteArray::fromHex(stored.section('$', 3, 3).toLatin1());
    return salt.size() == 16 && encodeReaderPassword(password, salt) == stored;
}
}
