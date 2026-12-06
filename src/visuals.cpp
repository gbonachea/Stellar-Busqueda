#include "visuals.h"
#include "queryparser.h"
#include <QDir>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>

namespace {
void strokeIcon(QPainter &painter, const QString &name, const QColor &color) {
    painter.setPen(QPen(color, 1.65, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    QPainterPath path;
    if (name == "search") {
        painter.drawEllipse(QRectF(2.5, 2.5, 15, 15));
        painter.drawLine(QPointF(15.7, 15.7), QPointF(22, 22));
    } else if (name == "folder") {
        path.moveTo(2, 20);
        path.lineTo(2, 5);
        path.quadTo(2, 4, 3, 4);
        path.lineTo(8, 4);
        path.lineTo(11, 7);
        path.lineTo(21, 7);
        path.quadTo(22, 7, 22, 8);
        path.lineTo(22, 20);
        path.closeSubpath();
    } else if (name == "image") {
        painter.drawRoundedRect(QRectF(2.5, 2.5, 19, 19), 2, 2);
        painter.drawEllipse(QRectF(6, 6, 4, 4));
        path.moveTo(3, 18);
        path.lineTo(9, 12);
        path.lineTo(13, 16);
        path.lineTo(17, 11);
        path.lineTo(21, 15);
    } else if (name == "video" || name == "other" || name == "info") {
        painter.drawEllipse(QRectF(2, 2, 20, 20));
        if (name == "video") {
            path.moveTo(10, 7);
            path.lineTo(16, 12);
            path.lineTo(10, 17);
            path.closeSubpath();
        } else if (name == "info") {
            painter.drawPoint(12, 7);
            painter.drawLine(12, 11, 12, 17);
        } else {
            for (int x : {7, 12, 17}) painter.drawPoint(x, 12);
        }
    } else if (name == "audio") {
        painter.drawEllipse(QRectF(2, 16, 6, 5));
        painter.drawEllipse(QRectF(14, 13, 6, 5));
        path.moveTo(8, 18);
        path.lineTo(8, 6);
        path.lineTo(20, 3);
        path.lineTo(20, 15);
        path.moveTo(8, 10);
        path.lineTo(20, 7);
    } else if (name == "filters") {
        for (int y : {5, 12, 19}) {
            const int x = y == 12 ? 8 : 16;
            painter.drawLine(2, y, x - 2, y);
            painter.drawEllipse(QRectF(x - 2, y - 2, 4, 4));
            painter.drawLine(x + 2, y, 22, y);
        }
    } else if (name == "open") {
        path.moveTo(20, 13);
        path.lineTo(20, 21);
        path.lineTo(3, 21);
        path.lineTo(3, 4);
        path.lineTo(11, 4);
        path.moveTo(15, 3);
        path.lineTo(22, 3);
        path.lineTo(22, 10);
        path.moveTo(22, 3);
        path.lineTo(11, 14);
    } else if (name == "calendar") {
        painter.drawRoundedRect(QRectF(3, 5, 18, 16), 2, 2);
        painter.drawLine(3, 10, 21, 10);
        painter.drawLine(7, 3, 7, 7);
        painter.drawLine(17, 3, 17, 7);
    } else if (name == "clear") {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QRectF(2, 2, 20, 20));
        painter.setPen(QPen(QColor("#191b2b"), 1.35));
        painter.drawLine(8, 8, 16, 16);
        painter.drawLine(16, 8, 8, 16);
    } else if (name == "down") {
        path.moveTo(5, 9);
        path.lineTo(12, 16);
        path.lineTo(19, 9);
    } else {
        path.moveTo(5, 2);
        path.lineTo(13, 2);
        path.lineTo(20, 9);
        path.lineTo(20, 22);
        path.lineTo(5, 22);
        path.closeSubpath();
        path.moveTo(13, 2);
        path.lineTo(13, 9);
        path.lineTo(20, 9);
    }
    painter.drawPath(path);
}
}

QIcon Visuals::icon(const QString &name, const QColor &color) {
    QPixmap pixmap(48, 48);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(2, 2);
    strokeIcon(painter, name, color);
    return QIcon(pixmap);
}

QString Visuals::typeName(const SearchResult &result) {
    if (result.isDir) return "Carpeta";
    const QString ext = QFileInfo(result.fileName).suffix().toLower();
    if (ext == "pdf") return "Documento PDF";
    if (ext == "doc" || ext == "docx" || ext == "odt") return "Documento Word";
    if (ext == "xls" || ext == "xlsx" || ext == "ods") return "Hoja de cálculo";
    if (ext == "ppt" || ext == "pptx" || ext == "odp") return "Presentación";
    if (ext == "txt" || ext == "md" || ext == "log") return "Archivo de texto";
    if (QueryParser::detectExtensions("image").contains(ext)) return "Imagen " + ext.toUpper();
    if (QueryParser::detectExtensions("video").contains(ext)) return "Vídeo " + ext.toUpper();
    if (QueryParser::detectExtensions("audio").contains(ext)) return "Audio " + ext.toUpper();
    return ext.isEmpty() ? "Archivo" : "Archivo " + ext.toUpper();
}

QIcon Visuals::fileIcon(const SearchResult &result) {
    const QString ext = QFileInfo(result.fileName).suffix().toLower();
    QString glyph = "document";
    QString letter;
    QColor color("#525a70");
    if (result.isDir) { glyph = "folder"; color = QColor("#499fed"); }
    else if (ext == "pdf") { letter = "PDF"; color = QColor("#e73748"); }
    else if (ext == "doc" || ext == "docx") { letter = "W"; color = QColor("#2185ec"); }
    else if (ext == "xls" || ext == "xlsx") { letter = "X"; color = QColor("#29a66b"); }
    else if (ext == "ppt" || ext == "pptx") { letter = "P"; color = QColor("#f48239"); }
    else if (QueryParser::detectExtensions("image").contains(ext)) { glyph = "image"; color = QColor("#7048e4"); }
    else if (QueryParser::detectExtensions("video").contains(ext)) { glyph = "video"; color = QColor("#7048e4"); }
    else if (QueryParser::detectExtensions("audio").contains(ext)) { glyph = "audio"; color = QColor("#824ed4"); }

    QPixmap pixmap(64, 64);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    QLinearGradient fill(0, 0, 64, 64);
    fill.setColorAt(0, color.lighter(118));
    fill.setColorAt(1, color);
    painter.setBrush(fill);
    painter.setPen(Qt::NoPen);
    if (result.isDir) {
        QPainterPath folder;
        folder.addRoundedRect(QRectF(3, 16, 58, 39), 8, 8);
        folder.addRoundedRect(QRectF(3, 9, 28, 23), 7, 7);
        painter.drawPath(folder.simplified());
    } else {
        painter.drawRoundedRect(QRectF(4, 2, 56, 60), 10, 10);
        if (!letter.isEmpty()) {
            painter.setPen(Qt::white);
            QFont font = painter.font();
            font.setBold(true);
            font.setPixelSize(letter.size() == 1 ? 36 : 18);
            painter.setFont(font);
            painter.drawText(pixmap.rect(), Qt::AlignCenter, letter);
        } else {
            painter.setBrush(Qt::NoBrush);
            painter.translate(12, 12);
            painter.scale(1.7, 1.7);
            strokeIcon(painter, glyph, Qt::white);
        }
    }
    return QIcon(pixmap);
}

QString Visuals::displayPath(const QString &path) {
    const QString home = QDir::homePath();
    return path == home || path.startsWith(home + '/') ? "~" + path.mid(home.size()) : path;
}

QString Visuals::displayDate(const QDateTime &date) {
    return date.isValid() ? QLocale(QLocale::Spanish).toString(date, "d MMM yyyy, HH:mm") : "—";
}
