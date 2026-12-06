#pragma once

#include <QDateTime>
#include <QFileInfo>
#include <QStringList>
#include <functional>
#include <memory>
#include <sqlite3.h>

class FileIndex {
public:
    explicit FileIndex(QStringList directories);

    bool open();
    bool isFresh() const;
    bool beginRefresh();
    bool addFile(const QFileInfo &file);
    bool finishRefresh();
    bool findCandidates(const QStringList &extensions, const QDateTime &modifiedSince,
                        qint64 minSize, const QStringList &phrases, const QStringList &keywords,
                        bool includeFiles, bool includeFolders,
                        const std::function<bool(const QString &)> &visit) const;

private:
    using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;
    Statement prepare(const QByteArray &sql) const;
    bool execute(const char *sql) const;
    bool enableNameIndex() const;

    QByteArray scope;
    bool hasNameIndex = false;
    std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db{nullptr, &sqlite3_close};
    Statement updateFile{nullptr, &sqlite3_finalize};
    Statement markSeen{nullptr, &sqlite3_finalize};
};
