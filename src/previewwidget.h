#pragma once

#include <QFrame>
#include <QLabel>
#include <QVBoxLayout>
#include <QPushButton>
#include "searchresult.h"

class PreviewWidget : public QFrame {
    Q_OBJECT
public:
    explicit PreviewWidget(QWidget *parent = nullptr);

    void showPreview(const SearchResult &result);
    void clear();

signals:
    void openRequested();
    void locationRequested();

private:
    QLabel *iconLabel;
    QLabel *nameLabel;
    QLabel *pathLabel;
    QLabel *sizeLabel;
    QLabel *dateLabel;
    QLabel *typeLabel;
    QLabel *emptyLabel;
    QLabel *previewLabel;
    QWidget *details;
    QPushButton *openButton;
};
