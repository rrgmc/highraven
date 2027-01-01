// Copied from src/layout/DragMime.cpp of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#include "dashboard/layout/DragMime.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>

namespace highraven
{

namespace
{

const QString kNewType = QStringLiteral("newType");
const QString kDashboard = QStringLiteral("dashboard");
const QString kPath = QStringLiteral("path");
const QString kPanel = QStringLiteral("panel");

} // namespace

std::unique_ptr<QMimeData> dragMimeData(const DragPayload &payload)
{
    QJsonObject json;
    if (payload.source) {
        QJsonArray path;
        for (int index : payload.source->path)
            path.append(index);
        json = {{kDashboard, payload.source->dashboard},
                {kPath, path},
                {kPanel, payload.source->panel}};
    } else {
        json = {{kNewType, payload.newType}};
    }
    auto mime = std::make_unique<QMimeData>();
    mime->setData(QString::fromLatin1(dragMimeType),
                  QJsonDocument(json).toJson(QJsonDocument::Compact));
    return mime;
}

std::optional<DragPayload> dragPayload(const QMimeData *mime)
{
    const QString type = QString::fromLatin1(dragMimeType);
    if (!mime || !mime->hasFormat(type))
        return std::nullopt;
    const QJsonObject json = QJsonDocument::fromJson(mime->data(type)).object();

    if (const QString newType = json.value(kNewType).toString(); !newType.isEmpty())
        return DragPayload{newType, std::nullopt};

    DragSource source;
    source.dashboard = json.value(kDashboard).toString();
    source.panel = json.value(kPanel).toString();
    if (source.dashboard.isEmpty() || !json.value(kPath).isArray())
        return std::nullopt;
    const QJsonArray path = json.value(kPath).toArray();
    for (const QJsonValue &index : path) {
        if (!index.isDouble() || index.toDouble() < 0 || index.toDouble() != index.toInt())
            return std::nullopt;
        source.path.push_back(index.toInt());
    }
    return DragPayload{QString(), source};
}

} // namespace highraven
