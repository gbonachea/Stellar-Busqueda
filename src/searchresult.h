#pragma once

#include <QString>
#include <QDateTime>
#include <QFileInfo>
#include <QIcon>
#include <QMetaType>
#include <QLocale>

struct SearchResult {
    QString filePath;
    QString fileName;
    QString dirPath;
    qint64 fileSize;
    QDateTime lastModified;
    QDateTime created;
    bool isDir;
    QString mimeType;
    QString snippet;
    qsizetype snippetMatchStart = 0;
    qsizetype snippetMatchLength = 0;
    int relevance = 0;

    static SearchResult fromFileInfo(const QFileInfo &fi) {
        SearchResult r;
        r.filePath = fi.absoluteFilePath();
        r.fileName = fi.fileName();
        r.dirPath = fi.absolutePath();
        r.fileSize = fi.size();
        r.lastModified = fi.lastModified();
        r.created = fi.birthTime();
        r.isDir = fi.isDir();
        return r;
    }

    QString sizeString() const {
        const QLocale locale(QLocale::Spanish);
        if (fileSize < 1024) return locale.toString(fileSize) + " B";
        if (fileSize < 1024 * 1024) return locale.toString(fileSize / 1024.0, 'f', 0) + " KB";
        if (fileSize < 1024LL * 1024 * 1024) return locale.toString(fileSize / (1024.0 * 1024.0), 'f', 1) + " MB";
        return locale.toString(fileSize / (1024.0 * 1024.0 * 1024.0), 'f', 1) + " GB";
    }
};

Q_DECLARE_METATYPE(SearchResult)
