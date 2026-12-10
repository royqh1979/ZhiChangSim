#pragma once

#include <core/Document.h>

class QByteArray;
class QString;

namespace qds::io {

struct ViewWorkspace {
    core::ViewId viewId = 0;
    bool hasViewport = false;
    double zoom = 1.0;
    core::Vec2 center;
    bool hasScrollValues = false;
    int scrollX = 0;
    int scrollY = 0;

    bool operator==(const ViewWorkspace &other) const
    {
        return viewId == other.viewId && hasViewport == other.hasViewport && zoom == other.zoom
            && center == other.center && hasScrollValues == other.hasScrollValues
            && scrollX == other.scrollX && scrollY == other.scrollY;
    }
    bool operator!=(const ViewWorkspace &other) const { return !(*this == other); }
};

struct Workspace {
    core::ViewId activeViewId = core::kDefaultViewId;
    QVector<ViewWorkspace> views;
    bool customRunDirectory = false;
    QString runDirectory;

    bool operator==(const Workspace &other) const
    {
        return activeViewId == other.activeViewId && views == other.views
            && customRunDirectory == other.customRunDirectory && runDirectory == other.runDirectory;
    }
    bool operator!=(const Workspace &other) const { return !(*this == other); }
};

class DocumentFile
{
public:
    static QByteArray toXml(const core::Document &document, const Workspace &workspace = {},
        QString *errorMessage = nullptr);
    static bool fromXml(const QByteArray &xml, core::Document &document, Workspace &workspace,
        QString *errorMessage = nullptr);
    static bool save(const QString &fileName, const core::Document &document, const Workspace &workspace,
        QString *errorMessage = nullptr);
    static bool open(const QString &fileName, core::Document &document, Workspace &workspace,
        QString *errorMessage = nullptr, bool *nativeFormat = nullptr);
};

} // namespace qds::io
