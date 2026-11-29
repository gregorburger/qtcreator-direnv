#include "direnvexport.h"

#include "direnvtr.h"

#include <utils/algorithm.h>

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtEndian>

using namespace Utils;

namespace Direnv::Internal {

Result<EnvironmentItems> parseExport(const QByteArray &json)
{
    if (json.trimmed().isEmpty())
        return EnvironmentItems{};

    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
    if (error.error != QJsonParseError::NoError) {
        return ResultError(
            Tr::tr("failed to parse the output of direnv: %1").arg(error.errorString()));
    }
    if (!doc.isObject())
        return ResultError(Tr::tr("failed to parse the output of direnv: not a JSON object"));

    EnvironmentItems items;
    const QJsonObject object = doc.object();
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (it.value().isNull())
            items.append({it.key(), {}, EnvironmentItem::Unset});
        else
            items.append({it.key(), it.value().toString(), EnvironmentItem::SetEnabled});
    }
    return items;
}

FilePaths decodeWatches(const QString &watches)
{
    // direnv stores the list as JSON that is compressed with zlib and then encoded
    // with URL-safe base64. qUncompress() expects the size of the result in front of
    // the zlib data. It takes the size only as a hint, so an estimate is enough.
    const QByteArray compressed = QByteArray::fromBase64(watches.toLatin1(),
                                                         QByteArray::Base64UrlEncoding);
    if (compressed.isEmpty())
        return {};
    QByteArray withSize(4, Qt::Uninitialized);
    qToBigEndian<quint32>(quint32(compressed.size()) * 8, withSize.data());
    withSize.append(compressed);

    const QJsonDocument doc = QJsonDocument::fromJson(qUncompress(withSize));
    FilePaths paths;
    for (const QJsonValue &entry : doc.array()) {
        const QString path = entry.toObject().value("path").toString();
        if (!path.isEmpty())
            paths.append(FilePath::fromUserInput(path));
    }
    return paths;
}

Watch Watch::capture(const FilePath &path)
{
    const bool exists = path.exists();
    return {path, exists, exists ? path.lastModified() : QDateTime()};
}

bool Watch::isOutdated() const
{
    const Watch current = capture(path);
    return current.exists != exists || current.modified != modified;
}

bool differ(const EnvironmentItems &a, const EnvironmentItems &b)
{
    const auto relevant = [](const EnvironmentItems &items) {
        return Utils::filtered(items, [](const EnvironmentItem &item) {
            return item.name != "DIRENV_DIFF" && item.name != "DIRENV_WATCHES";
        });
    };
    return relevant(a) != relevant(b);
}

EnvironmentItems revertItems(const Environment &base, const EnvironmentItems &items)
{
    EnvironmentItems revert;
    for (const EnvironmentItem &item : items) {
        if (base.hasKey(item.name))
            revert.append({item.name, base.value(item.name), EnvironmentItem::SetEnabled});
        else
            revert.append({item.name, {}, EnvironmentItem::Unset});
    }
    return revert;
}

bool isApplied(const Environment &env, const EnvironmentItems &items)
{
    for (const EnvironmentItem &item : items) {
        if (item.operation == EnvironmentItem::Unset) {
            if (env.hasKey(item.name))
                return false;
        } else if (!env.hasKey(item.name) || env.value(item.name) != item.value) {
            return false;
        }
    }
    return true;
}

QString valueOf(const EnvironmentItems &items, const QString &name)
{
    for (const EnvironmentItem &item : items) {
        if (item.name == name && item.operation == EnvironmentItem::SetEnabled)
            return item.value;
    }
    return {};
}

} // namespace Direnv::Internal
