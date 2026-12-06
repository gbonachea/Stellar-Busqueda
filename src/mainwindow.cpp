#include "mainwindow.h"
#include "queryparser.h"
#include "visuals.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QDesktopServices>
#include <QUrl>
#include <QDir>
#include <QMenu>
#include <QAction>
#include <QApplication>
#include <QIcon>
#include <QFileInfo>
#include <QStyle>
#include <QFileDialog>
#include <QRegularExpression>
#include <QFile>
#include <QPainter>
#include <QResizeEvent>
#include <QStyleOptionViewItem>
#include <QStackedWidget>
#include <QToolButton>
#include <QWindow>
#include <algorithm>

namespace {
constexpr int relevanceColumn = 5;
constexpr int sortValueRole = Qt::UserRole + 1;

class ResultItem : public QTreeWidgetItem {
    bool operator<(const QTreeWidgetItem &other) const override {
        const int column = treeWidget()->sortColumn();
        if (column == relevanceColumn || column == 2 || column == 3) {
            const auto value = data(column, sortValueRole).toLongLong();
            const auto otherValue = other.data(column, sortValueRole).toLongLong();
            if (value != otherValue) return value < otherValue;
            return text(0).localeAwareCompare(other.text(0)) > 0;
        }
        return QTreeWidgetItem::operator<(other);
    }
};

class ResultsTree : public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget;

protected:
    void resizeEvent(QResizeEvent *event) override {
        QTreeWidget::resizeEvent(event);
        const int width = viewport()->width();
        setColumnWidth(0, qMax(160, width * 35 / 100));
        setColumnWidth(1, qMax(115, width * 25 / 100));
        setColumnWidth(2, qMax(80, width * 9 / 100));
        setColumnWidth(3, qMax(128, width * 16 / 100));
    }

    void drawRow(QPainter *painter, const QStyleOptionViewItem &option,
                 const QModelIndex &index) const override {
        const bool selected = selectionModel()->isSelected(index);
        if (selected) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            QLinearGradient fill(option.rect.topLeft(), option.rect.bottomRight());
            fill.setColorAt(0, QColor("#1d3747"));
            fill.setColorAt(1, QColor("#1d2e42"));
            painter->setBrush(fill);
            painter->setPen(QColor("#56bfcf"));
            painter->drawRoundedRect(QRectF(option.rect).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
            painter->restore();
        }
        QStyleOptionViewItem row = option;
        if (selected) row.features &= ~QStyleOptionViewItem::Alternate;
        QTreeWidget::drawRow(painter, row, index);
        if (!selected) {
            painter->save();
            painter->setPen(QColor("#37394e"));
            painter->drawLine(option.rect.bottomLeft(), option.rect.bottomRight());
            painter->restore();
        }
    }
};

class ResizeHandle : public QWidget {
public:
    ResizeHandle(Qt::Edges edges, Qt::CursorShape cursor, QWidget *parent)
        : QWidget(parent), edges(edges), resizeCursor(cursor) {
        setMouseTracking(true);
        setFocusPolicy(Qt::NoFocus);
    }

    bool beginNativeResize() {
        auto *handle = window()->windowHandle();
        if (!handle || !handle->startSystemResize(edges)) return false;
        unsetCursor();
        return true;
    }

protected:
    void enterEvent(QEnterEvent *event) override {
        showResizeCursor();
        QWidget::enterEvent(event);
    }

    void leaveEvent(QEvent *event) override {
        if (!resizing) unsetCursor();
        QWidget::leaveEvent(event);
    }

    void hideEvent(QHideEvent *event) override {
        resizing = false;
        unsetCursor();
        QWidget::hideEvent(event);
    }

    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() != Qt::LeftButton) {
            event->ignore();
            return;
        }
        auto *owner = window();
        if (beginNativeResize()) {
            event->accept();
            return;
        }
        if (QGuiApplication::platformName().startsWith("wayland")) {
            event->ignore();
            return;
        }
        pressPosition = event->globalPosition().toPoint();
        initialGeometry = owner->geometry();
        resizing = true;
        showResizeCursor();
        event->accept();
    }

    void mouseMoveEvent(QMouseEvent *event) override {
        if (!resizing || !(event->buttons() & Qt::LeftButton)) {
            if (event->buttons() == Qt::NoButton && rect().contains(event->position().toPoint()))
                showResizeCursor();
            return;
        }
        auto *owner = window();
        const QPoint delta = event->globalPosition().toPoint() - pressPosition;
        const QSize minimum = owner->minimumSizeHint().expandedTo(owner->minimumSize());
        const QSize maximum = owner->maximumSize();
        QRect geometry = initialGeometry;
        if (edges.testFlag(Qt::LeftEdge)) {
            const int width = qBound(minimum.width(), initialGeometry.width() - delta.x(), maximum.width());
            geometry.setLeft(initialGeometry.right() - width + 1);
        } else if (edges.testFlag(Qt::RightEdge)) {
            geometry.setWidth(qBound(minimum.width(), initialGeometry.width() + delta.x(), maximum.width()));
        }
        if (edges.testFlag(Qt::TopEdge)) {
            const int height = qBound(minimum.height(), initialGeometry.height() - delta.y(), maximum.height());
            geometry.setTop(initialGeometry.bottom() - height + 1);
        } else if (edges.testFlag(Qt::BottomEdge)) {
            geometry.setHeight(qBound(minimum.height(), initialGeometry.height() + delta.y(), maximum.height()));
        }
        owner->setGeometry(geometry);
        event->accept();
    }

    void mouseReleaseEvent(QMouseEvent *event) override {
        if (event->button() != Qt::LeftButton) return;
        resizing = false;
        if (rect().contains(event->position().toPoint())) showResizeCursor();
        else unsetCursor();
        event->accept();
    }

private:
    void showResizeCursor() {
        if (!testAttribute(Qt::WA_SetCursor)) setCursor(resizeCursor);
    }

    Qt::Edges edges;
    Qt::CursorShape resizeCursor;
    QPoint pressPosition;
    QRect initialGeometry;
    bool resizing = false;
};
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), searchThread(nullptr), isSearching(false) {
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, false);
    QFile theme(":/stellar-theme");
    if (theme.open(QIODevice::ReadOnly)) qApp->setStyleSheet(QString::fromUtf8(theme.readAll()));
    setupUI();
    setupConnections();
    resize(1585, 992);
    loadSettings();
    setWindowTitle("Stellar Búsqueda");
    setWindowIcon(QIcon(":/app-icon"));
}

MainWindow::~MainWindow() {
    cleanupSearch();
}

void MainWindow::setupUI() {
    QWidget *central = new QWidget(this);
    central->setObjectName("central");
    setCentralWidget(central);
    QVBoxLayout *mainLayout = new QVBoxLayout(central);
    mainLayout->setSpacing(0);
    mainLayout->setContentsMargins(0, 0, 0, 0);

    // --- Custom title bar ---
    titleBar = new QWidget(this);
    titleBar->setObjectName("titleBar");
    titleBar->setFixedHeight(48);
    titleBar->setCursor(Qt::OpenHandCursor);
    titleBar->installEventFilter(this);

    QHBoxLayout *titleLayout = new QHBoxLayout(titleBar);
    titleLayout->setContentsMargins(19, 0, 14, 0);
    titleLayout->setSpacing(10);

    QLabel *iconLabel = new QLabel(titleBar);
    iconLabel->setPixmap(QIcon(":/app-icon").pixmap(27, 27));
    iconLabel->setFixedSize(27, 27);
    iconLabel->setAttribute(Qt::WA_TransparentForMouseEvents);

    titleLabel = new QLabel("Stellar Búsqueda", titleBar);
    titleLabel->setObjectName("windowTitle");
    titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);

    auto makeTitleBtn = [this](const QString &text, const QString &label) {
        auto *btn = new QPushButton(text, titleBar);
        btn->setObjectName("windowControl");
        btn->setFixedSize(45, 36);
        btn->setCursor(Qt::ArrowCursor);
        btn->setAccessibleName(label);
        btn->setToolTip(label);
        return btn;
    };

    minButton = makeTitleBtn("−", "Minimizar");
    maxButton = makeTitleBtn("□", "Maximizar o restaurar");
    closeButton = makeTitleBtn("×", "Cerrar");
    closeButton->setObjectName("closeWindow");

    titleLayout->addWidget(iconLabel);
    titleLayout->addWidget(titleLabel, 1);
    titleLayout->addWidget(minButton);
    titleLayout->addWidget(maxButton);
    titleLayout->addWidget(closeButton);

    mainLayout->addWidget(titleBar);

    auto *body = new QHBoxLayout();
    body->setSpacing(0);
    auto *sidebar = new QWidget(central);
    sidebar->setObjectName("sidebar");
    sidebar->setFixedWidth(237);
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(12, 39, 10, 12);
    sidebarLayout->setSpacing(12);
    auto *sidebarHeading = new QLabel("BÚSQUEDA", sidebar);
    sidebarHeading->setObjectName("sidebarHeading");
    sidebarHeading->setContentsMargins(11, 0, 0, 0);
    sidebarLayout->addWidget(sidebarHeading);
    typeFilter = new QListWidget(sidebar);
    typeFilter->setObjectName("categories");
    typeFilter->setAccessibleName("Tipos de resultados");
    typeFilter->setIconSize(QSize(25, 25));
    typeFilter->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    const auto addCategory = [this](const QString &label, const QString &type, const QString &icon) {
        QIcon categoryIcon = Visuals::icon(icon);
        categoryIcon.addPixmap(Visuals::icon(icon, QColor("#bfeaff")).pixmap(48, 48), QIcon::Selected);
        auto *item = new QListWidgetItem(categoryIcon, "  " + label, typeFilter);
        item->setData(Qt::UserRole, type);
        item->setSizeHint(QSize(0, 46));
    };
    addCategory("Todos", "all", "folder");
    addCategory("Imágenes", "image", "image");
    addCategory("Documentos", "document", "document");
    addCategory("Vídeos", "video", "video");
    addCategory("Audio", "audio", "audio");
    addCategory("Carpetas", "folder", "folder");
    addCategory("Otros", "other", "other");
    typeFilter->setCurrentRow(0);
    sidebarLayout->addWidget(typeFilter, 1);
    aboutButton = new QPushButton(Visuals::icon("info", QColor("#baa6f8")), QString(), sidebar);
    aboutButton->setObjectName("aboutButton");
    aboutButton->setAccessibleName("Acerca de Stellar Búsqueda");
    aboutButton->setToolTip("Acerca de Stellar Búsqueda");
    aboutButton->setFixedSize(30, 30);
    aboutButton->setIconSize(QSize(18, 18));
    sidebarLayout->addWidget(aboutButton, 0, Qt::AlignLeft);
    body->addWidget(sidebar);

    QWidget *content = new QWidget(this);
    content->setObjectName("workspace");
    QVBoxLayout *contentLayout = new QVBoxLayout(content);
    contentLayout->setSpacing(0);
    contentLayout->setContentsMargins(13, 18, 12, 18);

    QHBoxLayout *searchLayout = new QHBoxLayout();
    searchLayout->setContentsMargins(7, 0, 3, 0);
    searchLayout->setSpacing(20);

    searchInput = new QLineEdit(content);
    searchInput->setObjectName("searchInput");
    searchInput->setAccessibleName("Consulta de búsqueda");
    searchInput->setPlaceholderText("Busca archivos, carpetas o contenido…");
    searchInput->setFixedHeight(54);
    searchInput->setTextMargins(17, 0, 12, 0);
    searchInput->setToolTip("Usa comillas para una frase exacta. «Contiene» busca dentro de archivos "
                            "de texto compatibles (hasta 1.000 líneas o segmentos; no incluye PDF ni DOCX).");

    searchInput->addAction(Visuals::icon("search"), QLineEdit::LeadingPosition);
    auto *clearSearch = searchInput->addAction(Visuals::icon("clear", QColor("#8d8da8")),
                                               QLineEdit::TrailingPosition);
    clearSearch->setText("Borrar búsqueda");
    clearSearch->setVisible(false);
    connect(clearSearch, &QAction::triggered, searchInput, &QLineEdit::clear);
    connect(searchInput, &QLineEdit::textChanged, clearSearch,
            [clearSearch](const QString &text) { clearSearch->setVisible(!text.isEmpty()); });
    for (auto *button : searchInput->findChildren<QToolButton *>())
        button->setIconSize(QSize(23, 23));
    searchActions = new QStackedWidget(content);
    searchActions->setFixedSize(154, 54);
    searchButton = new QPushButton(Visuals::icon("search"), "  Buscar", searchActions);
    stopButton = new QPushButton("Detener", searchActions);
    for (auto *button : {searchButton, stopButton}) {
        button->setObjectName("searchAction");
        button->setProperty("primary", true);
        button->setFixedSize(154, 54);
        button->setIconSize(QSize(22, 22));
    }
    searchActions->addWidget(searchButton);
    searchActions->addWidget(stopButton);

    searchLayout->addWidget(searchInput, 1);
    searchLayout->addWidget(searchActions);

    auto *heading = new QFrame(content);
    heading->setObjectName("resultHeading");
    heading->setFixedHeight(58);
    auto *headingLayout = new QHBoxLayout(heading);
    headingLayout->setContentsMargins(10, 6, 9, 6);
    auto *headingText = new QLabel("Resultados de búsqueda", heading);
    headingText->setObjectName("resultHeadingText");
    auto *advancedButton = new QPushButton(Visuals::icon("filters"), "  Filtros avanzados", heading);
    advancedButton->setIconSize(QSize(22, 22));
    advancedButton->setFixedSize(210, 43);
    advancedButton->setCheckable(true);
    headingLayout->addWidget(headingText, 1);
    headingLayout->addWidget(advancedButton);

    auto *advancedPanel = new QFrame(content);
    advancedPanel->setObjectName("advancedPanel");
    auto *filtersLayout = new QGridLayout(advancedPanel);
    filtersLayout->setContentsMargins(12, 9, 12, 9);
    folderFilter = new QLineEdit(advancedPanel);
    folderFilter->setPlaceholderText("Carpeta (opcional)");
    folderFilter->setClearButtonEnabled(true);
    auto *browseButton = new QPushButton(Visuals::icon("folder"), "Elegir carpeta…", advancedPanel);
    connect(browseButton, &QPushButton::clicked, this, [this] {
        const QString folder = QFileDialog::getExistingDirectory(
            this, "Elegir carpeta de búsqueda",
            folderFilter->text().isEmpty() ? QDir::homePath() : folderFilter->text());
        if (!folder.isEmpty()) folderFilter->setText(folder);
    });
    extensionFilter = new QLineEdit(advancedPanel);
    extensionFilter->setPlaceholderText("Extensión (ej.: pdf)");
    extensionFilter->setClearButtonEnabled(true);
    extensionFilter->setToolTip("Limita la búsqueda a esta extensión exacta y reemplaza el filtro de tipo.");
    dateFilter = new QComboBox(advancedPanel);
    dateFilter->addItem("Cualquier fecha", 0);
    dateFilter->addItem("Modificado hoy", 1);
    dateFilter->addItem("Últimos 7 días", 7);
    dateFilter->addItem("Últimos 30 días", 30);
    dateFilter->addItem("Último año", 365);
    sortFilter = new QComboBox(advancedPanel);
    sortFilter->addItem("Más recientes", 3);
    sortFilter->addItem("Por relevancia", relevanceColumn);
    auto *refreshIndexButton = new QPushButton("Actualizar índice", advancedPanel);
    refreshIndexButton->setToolTip("Vuelve a recorrer las carpetas seleccionadas para incluir cambios recientes. "
                                   "El índice local se renueva al buscar después de 10 minutos.");
    connect(refreshIndexButton, &QPushButton::clicked, this, [this] { startSearch(true); });
    filtersLayout->addWidget(folderFilter, 0, 0, 1, 2);
    filtersLayout->addWidget(browseButton, 0, 2);
    filtersLayout->addWidget(refreshIndexButton, 0, 3);
    filtersLayout->addWidget(extensionFilter, 1, 0);
    filtersLayout->addWidget(dateFilter, 1, 1);
    filtersLayout->addWidget(sortFilter, 1, 2);
    filtersLayout->setColumnStretch(0, 1);
    advancedPanel->hide();
    connect(advancedButton, &QPushButton::toggled, advancedPanel, &QWidget::setVisible);

    splitter = new QSplitter(Qt::Horizontal, content);
    splitter->setHandleWidth(12);
    splitter->setChildrenCollapsible(false);

    auto *tablePanel = new QFrame(splitter);
    tablePanel->setObjectName("tablePanel");
    auto *tableLayout = new QVBoxLayout(tablePanel);
    tableLayout->setContentsMargins(1, 1, 1, 1);
    resultTree = new ResultsTree(tablePanel);
    resultTree->setObjectName("results");
    resultTree->setColumnCount(6);
    resultTree->setHeaderLabels({"Nombre", "Ruta", "Tamaño", "Modificado", "Tipo", "Coincidencia"});
    resultTree->setRootIsDecorated(false);
    resultTree->setAlternatingRowColors(true);
    resultTree->setUniformRowHeights(true);
    resultTree->setIconSize(QSize(32, 32));
    resultTree->setSelectionBehavior(QAbstractItemView::SelectRows);
    resultTree->setIndentation(0);
    resultTree->setSelectionMode(QAbstractItemView::SingleSelection);
    resultTree->setSortingEnabled(true);
    resultTree->setColumnHidden(relevanceColumn, true);
    resultTree->sortByColumn(3, Qt::DescendingOrder);
    resultTree->header()->setFixedHeight(57);
    resultTree->header()->setSectionResizeMode(QHeaderView::Interactive);
    resultTree->header()->setSectionResizeMode(4, QHeaderView::Stretch);
    resultTree->header()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    tableLayout->addWidget(resultTree);
    connect(sortFilter, qOverload<int>(&QComboBox::activated), this, [this] {
        resultTree->sortByColumn(sortFilter->currentData().toInt(), Qt::DescendingOrder);
    });

    previewWidget = new PreviewWidget(splitter);
    previewWidget->setMinimumWidth(240);
    splitter->addWidget(tablePanel);
    splitter->addWidget(previewWidget);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 0);
    splitter->setSizes({1015, 296});

    progressBar = new QProgressBar(content);
    progressBar->setRange(0, 0);
    progressBar->setTextVisible(false);
    progressBar->setFixedSize(110, 6);
    progressBar->hide();

    statusBar()->setFixedHeight(45);
    statusBar()->setSizeGripEnabled(false);
    auto *statusDot = new QLabel(statusBar());
    statusDot->setFixedSize(29, 13);
    auto *dot = new QWidget(statusDot);
    dot->setGeometry(17, 1, 11, 11);
    dot->setStyleSheet("background: #80e684; border-radius: 5px;");
    statusLabel = new QLabel("Listo para buscar", statusBar());
    resultCount = new QLabel("0 resultados", statusBar());
    resultCount->setContentsMargins(8, 0, 15, 0);
    statusBar()->addWidget(statusDot);
    statusBar()->addWidget(statusLabel, 1);
    statusBar()->addPermanentWidget(progressBar, 0);
    statusBar()->addPermanentWidget(resultCount);

    contentLayout->addLayout(searchLayout);
    contentLayout->addSpacing(17);
    contentLayout->addWidget(heading);
    contentLayout->addWidget(advancedPanel);
    contentLayout->addSpacing(26);

    contentLayout->addWidget(splitter, 1);

    body->addWidget(content, 1);
    mainLayout->addLayout(body, 1);

    resultTree->setContextMenuPolicy(Qt::CustomContextMenu);

    resizeHandles = {
        new ResizeHandle(Qt::TopEdge, Qt::SizeVerCursor, this),
        new ResizeHandle(Qt::BottomEdge, Qt::SizeVerCursor, this),
        new ResizeHandle(Qt::LeftEdge, Qt::SizeHorCursor, this),
        new ResizeHandle(Qt::RightEdge, Qt::SizeHorCursor, this),
        new ResizeHandle(Qt::TopEdge | Qt::LeftEdge, Qt::SizeFDiagCursor, this),
        new ResizeHandle(Qt::TopEdge | Qt::RightEdge, Qt::SizeBDiagCursor, this),
        new ResizeHandle(Qt::BottomEdge | Qt::LeftEdge, Qt::SizeBDiagCursor, this),
        new ResizeHandle(Qt::BottomEdge | Qt::RightEdge, Qt::SizeFDiagCursor, this)
    };
    updateResizeHandles();
}

void MainWindow::setupConnections() {
    connect(searchButton, &QPushButton::clicked, this, &MainWindow::onSearch);
    connect(stopButton, &QPushButton::clicked, this, &MainWindow::onStop);
    connect(searchInput, &QLineEdit::returnPressed, this, &MainWindow::onSearch);
    connect(folderFilter, &QLineEdit::returnPressed, this, &MainWindow::onSearch);
    connect(extensionFilter, &QLineEdit::returnPressed, this, &MainWindow::onSearch);
    connect(resultTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
        onItemClicked(item, 0);
    });
    connect(resultTree, &QTreeWidget::itemActivated, this, &MainWindow::onOpenFile);
    connect(previewWidget, &PreviewWidget::openRequested, this, &MainWindow::onOpenFile);
    connect(previewWidget, &PreviewWidget::locationRequested, this, &MainWindow::onOpenFolder);
    connect(typeFilter, &QListWidget::itemClicked, this, [this] {
        if (!searchInput->text().trimmed().isEmpty()) onSearch();
    });
    connect(aboutButton, &QPushButton::clicked, this, &MainWindow::onAbout);
    connect(minButton, &QPushButton::clicked, this, &MainWindow::onMinimize);
    connect(maxButton, &QPushButton::clicked, this, &MainWindow::onMaximize);
    connect(closeButton, &QPushButton::clicked, this, &MainWindow::onClose);

    connect(resultTree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QTreeWidgetItem *item = resultTree->itemAt(pos);
        if (!item) return;
        resultTree->setCurrentItem(item);

        QMenu menu(this);
        QAction *openAct = menu.addAction("Abrir archivo");
        QAction *folderAct = menu.addAction("Abrir carpeta contenedora");
        connect(openAct, &QAction::triggered, this, &MainWindow::onOpenFile);
        connect(folderAct, &QAction::triggered, this, &MainWindow::onOpenFolder);
        menu.exec(resultTree->viewport()->mapToGlobal(pos));
    });
}

// --- Window control ---
bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
    if (watched == windowHandle()) {
        // Route native Wayland interactions before QWidget grabs the mouse: the
        // compositor can consume the release while moving or resizing the surface.
        switch (event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick: {
            const auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() != Qt::LeftButton) break;
            auto *target = childAt(mouse->position().toPoint());
            if (event->type() == QEvent::MouseButtonPress) {
                auto *edge = dynamic_cast<ResizeHandle *>(target);
                if (edge && edge->beginNativeResize()) return true;
            }
            if (target == titleBar) return handleTitleEvent(event);
            break;
        }
        case QEvent::MouseMove:
        case QEvent::MouseButtonRelease:
            if (titlePressed) return handleTitleEvent(event);
            break;
        default:
            break;
        }
    }
    if (watched == titleBar && handleTitleEvent(event)) return true;
    return QMainWindow::eventFilter(watched, event);
}

bool MainWindow::handleTitleEvent(QEvent *event) {
    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton) break;
        titlePressPosition = mouse->globalPosition().toPoint();
        titleDragOffset = titlePressPosition - frameGeometry().topLeft();
        titlePressed = true;
        movingTitle = false;
        return true;
    }
    case QEvent::MouseMove: {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (!titlePressed || !(mouse->buttons() & Qt::LeftButton)) break;
        if (!movingTitle) {
            if ((mouse->globalPosition().toPoint() - titlePressPosition).manhattanLength() <
                QApplication::startDragDistance()) return true;

            if (windowHandle() && windowHandle()->startSystemMove()) {
                titlePressed = false;
                return true;
            }
            if (QGuiApplication::platformName().startsWith("wayland")) {
                titlePressed = false;
                return true;
            }

            if (isMaximized()) {
                const qreal anchor = qBound(0.0, titleDragOffset.x() / qreal(width()), 1.0);
                const int restoredWidth = normalGeometry().width();
                showNormal();
                titleDragOffset.setX(qRound(anchor * (restoredWidth > 0 ? restoredWidth : width())));
            }
            movingTitle = true;
            titleBar->setCursor(Qt::ClosedHandCursor);
        }
        move(mouse->globalPosition().toPoint() - titleDragOffset);
        return true;
    }
    case QEvent::MouseButtonDblClick: {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton) break;
        titlePressed = false;
        movingTitle = false;
        titleBar->setCursor(Qt::OpenHandCursor);
        onMaximize();
        return true;
    }
    case QEvent::MouseButtonRelease:
        if (static_cast<QMouseEvent *>(event)->button() != Qt::LeftButton) break;
        titlePressed = false;
        movingTitle = false;
        titleBar->setCursor(Qt::OpenHandCursor);
        return true;
    default:
        break;
    }
    return false;
}

void MainWindow::showEvent(QShowEvent *event) {
    QMainWindow::showEvent(event);
    if (windowHandle() && QGuiApplication::platformName().startsWith("wayland"))
        windowHandle()->installEventFilter(this);
}

void MainWindow::onMinimize() {
    showMinimized();
}

void MainWindow::onMaximize() {
    if (isMaximized()) showNormal();
    else showMaximized();
}

void MainWindow::changeEvent(QEvent *event) {
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        if (maxButton) maxButton->setText(isMaximized() ? "❐" : "□");
        updateResizeHandles();
    }
}

void MainWindow::resizeEvent(QResizeEvent *event) {
    QMainWindow::resizeEvent(event);
    updateResizeHandles();
}

void MainWindow::updateResizeHandles() {
    if (resizeHandles.isEmpty()) return;
    constexpr int border = 6;
    constexpr int corner = 14;
    const int right = width() - border;
    const int bottom = height() - border;
    const QRect areas[] = {
        {corner, 0, width() - 2 * corner, border},
        {corner, bottom, width() - 2 * corner, border},
        {0, corner, border, height() - 2 * corner},
        {right, corner, border, height() - 2 * corner},
        {0, 0, corner, corner},
        {width() - corner, 0, corner, corner},
        {0, height() - corner, corner, corner},
        {width() - corner, height() - corner, corner, corner}
    };
    const bool showHandles = !isMaximized() && !isFullScreen();
    for (int i = 0; i < resizeHandles.size(); ++i) {
        auto *handle = resizeHandles.at(i);
        handle->setGeometry(areas[i]);
        handle->setVisible(showHandles);
        if (showHandles) handle->raise();
    }
}

void MainWindow::onClose() {
    close();
}

// --- Search ---
void MainWindow::onSearch() {
    startSearch(false);
}

void MainWindow::startSearch(bool refreshIndex) {
    if (isSearching) return;

    const QString query = searchInput->text().trimmed();
    const QString folder = folderFilter->text().trimmed();
    QString extension = extensionFilter->text().trimmed().toLower();
    if (extension.startsWith('.')) extension.remove(0, 1);
    const int days = dateFilter->currentData().toInt();
    const QString manualType = typeFilter->currentItem()->data(Qt::UserRole).toString();
    if (!refreshIndex && query.isEmpty() && folder.isEmpty() && extension.isEmpty() &&
        days == 0 && manualType == "all") {
        QMessageBox::information(this, "Stellar Busqueda",
                                 "Por favor describe lo que quieres buscar.\n"
                                 "Ejemplos:\n"
                                 "• 'una foto de un barco'\n"
                                 "• 'documento que dice gus'\n"
                                 "• 'videos de vacaciones'\n"
                                 "• 'pdf \"informe anual\"'");
        return;
    }

    static const QRegularExpression validExtension(R"(^[a-z0-9][a-z0-9_+-]*$)");
    if (!extensionFilter->text().trimmed().isEmpty() && !validExtension.match(extension).hasMatch()) {
        statusLabel->setText("Escribe una sola extensión, por ejemplo «pdf» o «.pdf».");
        return;
    }
    if (!folder.isEmpty() && (!QFileInfo(folder).isDir() || !QFileInfo(folder).isReadable())) {
        statusLabel->setText("No se puede leer la carpeta seleccionada.");
        return;
    }

    const ParsedQuery parsed = QueryParser::parse(query);
    if (parsed.searchContent && parsed.keywords.isEmpty() && parsed.exactPhrases.isEmpty()) {
        statusLabel->setText("Escribe qué texto debe contener el archivo.");
        return;
    }
    QStringList extensions = parsed.fileExtensions;
    if (manualType != "all") extensions = QueryParser::detectExtensions(manualType);
    if (!extension.isEmpty()) extensions = QStringList{extension};
    if (manualType == "folder" && (parsed.searchContent || !extension.isEmpty())) {
        statusLabel->setText("Para buscar carpetas, usa un nombre sin extensión ni filtro de contenido.");
        return;
    }
    if (parsed.searchContent && !extensions.isEmpty() &&
        std::none_of(extensions.cbegin(), extensions.cend(), FileSearcher::supportsContent)) {
        statusLabel->setText("La búsqueda por contenido solo admite archivos de texto compatibles; "
                             "no lee el contenido de PDF ni DOCX.");
        return;
    }

    resultTree->clear();
    results.clear();
    resultCount->setText("0 resultados");
    previewWidget->clear();

    statusLabel->setText("Preparando la búsqueda…");
    stopButton->setEnabled(true);
    searchActions->setCurrentWidget(stopButton);
    progressBar->show();
    isSearching = true;
    isStopping = false;

    cleanupSearch();

    auto *searcher = new FileSearcher();
    searcher->setSearchDirs(folder.isEmpty() ? getSearchDirectories()
                                             : QStringList{QDir(folder).absolutePath()});
    searcher->setExtensions(extensions);
    const bool foldersOnly = manualType == "folder";
    searcher->setEntryTypes(!foldersOnly, foldersOnly ||
        (manualType == "all" && extensions.isEmpty() && !parsed.searchContent));
    if (manualType == "other" && extension.isEmpty()) {
        QStringList knownExtensions;
        for (const QString &type : {QString("image"), QString("document"), QString("video"), QString("audio")})
            knownExtensions += QueryParser::detectExtensions(type);
        searcher->setExcludedExtensions(knownExtensions);
    }
    if (days > 0) searcher->setModifiedSince(QDate::currentDate().addDays(1 - days));

    searcher->setKeywords(parsed.keywords);
    searcher->setExactPhrases(parsed.exactPhrases);
    searcher->setSearchContent(parsed.searchContent);
    searcher->setMaxResults(500);
    searcher->setRefreshIndex(refreshIndex);

    searchThread = new QThread(this);
    searcher->moveToThread(searchThread);

    connect(searcher, &FileSearcher::resultFound, this, &MainWindow::onResultFound, Qt::QueuedConnection);
    connect(searcher, &FileSearcher::searchPhase, this, [this](const QString &description) {
        if (!isStopping) statusLabel->setText(description);
    });
    connect(searcher, &FileSearcher::searchProgress, this, &MainWindow::onSearchProgress, Qt::QueuedConnection);
    connect(searcher, &FileSearcher::searchFinished, this, &MainWindow::onSearchFinished, Qt::QueuedConnection);

    connect(searchThread, &QThread::started, searcher, &FileSearcher::startSearch);
    connect(searcher, &FileSearcher::searchFinished, searchThread, &QThread::quit, Qt::DirectConnection);
    connect(searchThread, &QThread::finished, searcher, &QObject::deleteLater);

    searchThread->start();
}

void MainWindow::onStop() {
    if (!isSearching || isStopping) return;
    isStopping = true;
    searchThread->requestInterruption();
    stopButton->setEnabled(false);
    statusLabel->setText("Deteniendo…");
}

void MainWindow::cleanupSearch() {
    if (searchThread) {
        searchThread->requestInterruption();
        searchThread->quit();
        searchThread->wait();
        delete searchThread;
        searchThread = nullptr;
    }
}

void MainWindow::onResultFound(const SearchResult &result) {
    auto *item = new ResultItem();
    item->setText(0, result.fileName);
    item->setIcon(0, Visuals::fileIcon(result));
    item->setSizeHint(0, QSize(0, 53));
    item->setText(1, Visuals::displayPath(result.dirPath));
    item->setText(2, result.isDir ? "—" : result.sizeString());
    item->setText(3, Visuals::displayDate(result.lastModified));
    item->setText(4, Visuals::typeName(result));
    item->setData(2, sortValueRole, result.isDir ? -1 : result.fileSize);
    item->setData(3, sortValueRole, result.lastModified.toMSecsSinceEpoch());
    item->setData(relevanceColumn, sortValueRole, result.relevance);
    static const QStringList matchLabels = {"Filtro", "Contenido", "Nombre parcial", "Nombre exacto"};
    item->setText(relevanceColumn, matchLabels.at(result.relevance));

    item->setData(0, Qt::UserRole, results.size());
    item->setToolTip(0, result.filePath);
    item->setToolTip(1, result.dirPath);

    results.append(result);
    resultTree->addTopLevelItem(item);
    resultCount->setText(results.size() == 1 ? "1 resultado" : QString("%1 resultados").arg(results.size()));
}

void MainWindow::onSearchProgress(int files, int dirs, bool indexing) {
    if (isStopping) return;
    statusLabel->setText(QString(indexing ? "Indexando: %1 archivos, %2 carpetas…"
                                         : "Escaneados: %1 archivos, %2 carpetas…")
                         .arg(files).arg(dirs));
}

void MainWindow::onSearchFinished(int total, bool cancelled, bool limitReached, bool indexed) {
    searchActions->setCurrentWidget(searchButton);
    progressBar->hide();
    isSearching = false;
    isStopping = false;

    if (cancelled) {
        statusLabel->setText(QString("Búsqueda cancelada: %1 resultados").arg(total));
    } else if (limitReached) {
        statusLabel->setText(QString("Límite de %1 resultados alcanzado. Afina la búsqueda para ver otros.").arg(total));
    } else if (total == 0) {
        statusLabel->setText("No se encontraron resultados. Intenta con otras palabras.");
    } else {
        statusLabel->setText("Búsqueda completada");
    }
    if (total > 0 && !resultTree->currentItem()) resultTree->setCurrentItem(resultTree->topLevelItem(0));
    if (indexed && !cancelled) statusLabel->setText(statusLabel->text() + " · Índice local");
}

void MainWindow::onItemClicked(QTreeWidgetItem *item, int) {
    if (!item) {
        previewWidget->clear();
        return;
    }
    const qsizetype idx = item->data(0, Qt::UserRole).toLongLong();
    if (idx >= 0 && idx < results.size()) {
        previewWidget->showPreview(results[idx]);
    }
}

void MainWindow::onOpenFile() {
    QTreeWidgetItem *item = resultTree->currentItem();
    if (!item) return;
    const qsizetype idx = item->data(0, Qt::UserRole).toLongLong();
    if (idx >= 0 && idx < results.size()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(results[idx].filePath));
    }
}

void MainWindow::onOpenFolder() {
    QTreeWidgetItem *item = resultTree->currentItem();
    if (!item) return;
    const qsizetype idx = item->data(0, Qt::UserRole).toLongLong();
    if (idx >= 0 && idx < results.size()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(results[idx].dirPath));
    }
}

void MainWindow::onAbout() {
    QMessageBox about(this);
    about.setWindowTitle("Acerca de Stellar Búsqueda");
    about.setIconPixmap(QPixmap(":/app-icon").scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    about.setText(QStringLiteral(
        "<h2>Stellar Búsqueda</h2>"
        "<p><b>Versión:</b> 2.0.0</p>"
        "<p><b>Descripción:</b></p>"
        "<p>Buscador inteligente de archivos que permite encontrar "
        "cualquier archivo en tu sistema mediante descripciones "
        "en lenguaje natural.</p>"
        "<p><b>Características:</b></p>"
        "<ul>"
        "<li>Búsqueda por nombre y frases entre comillas</li>"
        "<li>Filtros de carpeta, tipo, extensión y fecha de modificación</li>"
        "<li>Índice local de archivos para acelerar búsquedas repetidas</li>"
        "<li>Búsqueda de contenido con «contiene» en formatos de texto compatibles "
        "(no incluye PDF ni DOCX)</li>"
        "<li>Vista previa de imágenes, texto y video</li>"
        "<li>Tema oscuro fresco con ventana personalizada</li>"
        "</ul>"
        "<p><b>Tecnologías:</b> Qt %1, C++20 y SQLite</p>")
        .arg(QLatin1String(qVersion())));
    about.setStandardButtons(QMessageBox::Ok);
    about.exec();
}

QStringList MainWindow::getSearchDirectories() {
    QStringList dirs;
    QString home = QDir::homePath();
    dirs << home;

    QDir media("/media");
    if (media.exists()) dirs << "/media";

    QDir mnt("/mnt");
    if (mnt.exists()) dirs << "/mnt";

    QDir opt("/opt");
    if (opt.exists()) dirs << "/opt";

    static const QStringList excludePrefixes = {
        "/proc", "/sys", "/dev", "/run", "/lost+found",
        "/boot", "/etc", "/usr", "/var", "/root", "/snap"
    };

    QStringList result;
    for (const QString &d : dirs) {
        bool excluded = false;
        for (const QString &pref : excludePrefixes) {
            if (d.startsWith(pref)) { excluded = true; break; }
        }
        if (!excluded) result << d;
    }

    return result;
}

void MainWindow::loadSettings() {
    QSettings settings("StellarBusqueda", "StellarBusqueda");
    QByteArray geo = settings.value("geometry").toByteArray();
    if (!geo.isEmpty()) {
        restoreGeometry(geo);
    }
    if (settings.value("maximized", false).toBool()) setWindowState(windowState() | Qt::WindowMaximized);
    int typeIdx = settings.value("typeFilter", 0).toInt();
    typeFilter->setCurrentRow(qBound(0, typeIdx, typeFilter->count() - 1));
}

void MainWindow::saveSettings() {
    QSettings settings("StellarBusqueda", "StellarBusqueda");
    settings.setValue("geometry", saveGeometry());
    settings.setValue("maximized", isMaximized());
    settings.setValue("typeFilter", typeFilter->currentRow());
}

void MainWindow::closeEvent(QCloseEvent *event) {
    saveSettings();
    QMainWindow::closeEvent(event);
}
