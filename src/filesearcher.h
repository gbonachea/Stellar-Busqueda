#pragma once

#include <QObject>
#include <QSet>
#include <QStringList>
#include <functional>
#include "searchresult.h"

class FileSearcher : public QObject {
    Q_OBJECT
public:
    explicit FileSearcher(QObject *parent = nullptr);

    void setSearchDirs(const QStringList &dirs);
    void setExtensions(const QStringList &exts);
    void setKeywords(const QStringList &keywords);
    void setExactPhrases(const QStringList &phrases);
    void setSearchContent(bool searchContent);
    void setMaxResults(int max);
    void setMinFileSize(qint64 minBytes);
    void setModifiedSince(const QDate &date);
    void setRefreshIndex(bool refresh);
    void setEntryTypes(bool files, bool folders);
    void setExcludedExtensions(const QStringList &exts);
    static bool supportsContent(const QString &extension);

public slots:
    void startSearch();

signals:
    void resultFound(const SearchResult &result);
    void searchPhase(const QString &description);
    void searchProgress(int filesScanned, int dirsScanned, bool indexing);
    void searchFinished(int totalResults, bool cancelled, bool limitReached, bool indexed);

private:
    bool searchIndex();
    bool visitDirectory(const QString &dirPath, const std::function<bool(const QFileInfo &)> &visit,
                        bool indexing);
    bool considerFile(const QFileInfo &file);
    bool matchesQuery(SearchResult &result);
    bool matchesContent(SearchResult &result);
    bool shouldExcludeDir(const QString &dirName);
    bool shouldStop() const;

    QStringList searchDirs;
    QStringList extensions;
    QStringList excludedExtensions;
    QStringList keywords;
    QStringList exactPhrases;
    bool searchContent;
    int maxResults;
    qint64 minFileSize;
    QDate modifiedSince;
    bool refreshIndex = false;
    bool includeFiles = true;
    bool includeFolders = false;
    QSet<QString> emittedPaths;

    int fileCount = 0;
    int dirCount = 0;
    int resultCount = 0;
};
