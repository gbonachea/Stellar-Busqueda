#pragma once

#include "searchresult.h"
#include <QColor>
#include <QIcon>

namespace Visuals {
QIcon icon(const QString &name, const QColor &color = QColor("#edf0ff"));
QIcon fileIcon(const SearchResult &result);
QString typeName(const SearchResult &result);
QString displayPath(const QString &path);
QString displayDate(const QDateTime &date);
}
