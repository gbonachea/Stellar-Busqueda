#pragma once

#include <QMainWindow>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QLabel>
#include <QProgressBar>
#include <QComboBox>
#include <QListWidget>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QSettings>
#include <QThread>
#include <QMouseEvent>
#include "filesearcher.h"
#include "previewwidget.h"

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

protected:
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void changeEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void onSearch();
    void onStop();
    void onResultFound(const SearchResult &result);
    void onSearchProgress(int files, int dirs, bool indexing);
    void onSearchFinished(int total, bool cancelled, bool limitReached, bool indexed);
    void onItemClicked(QTreeWidgetItem *item, int column);
    void onOpenFile();
    void onOpenFolder();
    void onAbout();
    void onMinimize();
    void onMaximize();
    void onClose();

private:
    void setupUI();
    void setupConnections();
    void loadSettings();
    void saveSettings();
    QStringList getSearchDirectories();
    void startSearch(bool refreshIndex);
    void cleanupSearch();
    void updateResizeHandles();
    bool handleTitleEvent(QEvent *event);

    QLineEdit *searchInput;
    QStackedWidget *searchActions;
    QPushButton *searchButton;
    QPushButton *stopButton;
    QPushButton *aboutButton;
    QPushButton *minButton;
    QPushButton *maxButton = nullptr;
    QPushButton *closeButton;
    QWidget *titleBar;
    QLabel *titleLabel;
    QListWidget *typeFilter;
    QLineEdit *folderFilter;
    QLineEdit *extensionFilter;
    QComboBox *dateFilter;
    QComboBox *sortFilter;
    QTreeWidget *resultTree;
    PreviewWidget *previewWidget;
    QProgressBar *progressBar;
    QLabel *statusLabel;
    QLabel *resultCount;
    QSplitter *splitter;
    QVector<QWidget *> resizeHandles;

    QThread *searchThread;
    QVector<SearchResult> results;
    bool isSearching;
    bool isStopping = false;
    QPoint titlePressPosition;
    QPoint titleDragOffset;
    bool titlePressed = false;
    bool movingTitle = false;
};
