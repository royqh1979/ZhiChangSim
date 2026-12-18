#pragma once

#include <core/Document.h>

#include <QColor>
#include <QImage>
#include <QRectF>
#include <QSet>

namespace qds::render {

struct DiagramRenderOptions {
    core::ViewId viewId = core::kDefaultViewId;
    QSet<core::EntityId> elementIds;
    double scale = 2.0;
    int width = 0;
    int height = 0;
    double padding = 20.0;
    QRectF boundsOverride;
    QColor background = QColor(250, 250, 250);
};

struct DiagramRenderResult {
    QImage image;
    QRectF contentBounds;
    int elementCount = 0;
    int routeCount = 0;
};

DiagramRenderResult renderDocument(const core::Document &document, const DiagramRenderOptions &options = {});
bool writeImage(const QImage &image, const QString &path, const QString &format, int quality, QString *errorMessage);

} // namespace qds::render
