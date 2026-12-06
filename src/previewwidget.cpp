#include "previewwidget.h"
#include "filesearcher.h"
#include "visuals.h"
#include <QFile>
#include <QImageReader>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QScrollArea>
#include <QTextStream>
#include <QStringConverter>

namespace {
QPixmap documentCard(const SearchResult &result, const QString &type) {
    constexpr int width = 192;
    constexpr int height = 238;
    QPixmap card(width * 2, height * 2);
    card.setDevicePixelRatio(2);
    card.fill(Qt::transparent);
    QPainter painter(&card);
    painter.setRenderHint(QPainter::Antialiasing);

    QPainterPath page;
    page.addRoundedRect(QRectF(0, 0, width, height), 8, 8);
    painter.setClipPath(page);
    QLinearGradient paper(0, 0, width, height);
    paper.setColorAt(0, Qt::white);
    paper.setColorAt(1, QColor("#e7e8f2"));
    painter.fillPath(page, paper);

    QPainterPath accent;
    accent.moveTo(56, height);
    accent.cubicTo(108, 213, 132, 183, width, 194);
    accent.lineTo(width, height);
    accent.closeSubpath();
    QLinearGradient violet(62, height, width, 195);
    violet.setColorAt(0, QColor("#7651e4"));
    violet.setColorAt(1, QColor("#b59af6"));
    painter.fillPath(accent, violet);

    const QIcon brand(":/app-icon");
    brand.paint(&painter, QRect(17, 20, 25, 25));
    QFont font = painter.font();
    font.setPixelSize(14);
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(QColor("#4326ba"));
    painter.drawText(QRect(46, 20, 82, 25), Qt::AlignVCenter, "Stellar");
    Visuals::fileIcon(result).paint(&painter, QRect(width - 48, 11, 38, 36));

    font.setPixelSize(16);
    painter.setFont(font);
    painter.setPen(QColor("#17182a"));
    const QString name = result.isDir ? result.fileName : QFileInfo(result.fileName).completeBaseName();
    static const QRegularExpression titleSeparator("\\s[–—-]\\s");
    const qsizetype separator = name.indexOf(titleSeparator);
    const QString title = separator < 0 ? name : name.left(separator);
    const QString subtitle = separator < 0 ? type : name.mid(separator + 3);
    painter.drawText(QRect(18, 66, width - 36, 23), Qt::AlignVCenter,
                     painter.fontMetrics().elidedText(title, Qt::ElideRight, width - 36));
    font.setPixelSize(12);
    font.setBold(false);
    painter.setFont(font);
    painter.drawText(QRect(18, 92, width - 36, 22), Qt::AlignVCenter,
                     painter.fontMetrics().elidedText(subtitle, Qt::ElideRight, width - 36));
    painter.fillRect(18, 123, width - 36, 4, QColor("#6b41e4"));
    for (int row = 0; row < 5; ++row) {
        static const int lineLengths[] = {145, 131, 151, 115, 74};
        painter.fillRect(18, 140 + row * 9, lineLengths[row], 3, QColor("#c4c5d6"));
    }
    return card;
}

QLabel *metadataRow(QVBoxLayout *layout, const QString &icon, QWidget *parent) {
    auto *row = new QHBoxLayout();
    row->setSpacing(13);
    auto *image = new QLabel(parent);
    image->setPixmap(Visuals::icon(icon).pixmap(20, 20));
    image->setFixedSize(22, 22);
    auto *value = new QLabel(parent);
    value->setTextFormat(Qt::PlainText);
    value->setWordWrap(true);
    value->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    value->setMinimumHeight(24);
    row->addWidget(image);
    row->addWidget(value, 1);
    layout->addLayout(row);
    return value;
}
}

PreviewWidget::PreviewWidget(QWidget *parent) : QFrame(parent) {
    setObjectName("previewPanel");
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(1, 1, 1, 1);
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setAutoFillBackground(false);
    outer->addWidget(scroll);

    auto *content = new QWidget(scroll);
    content->setObjectName("previewContent");
    scroll->setWidget(content);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(15, 30, 15, 18);
    emptyLabel = new QLabel("Selecciona un resultado\npara ver sus detalles.", content);
    emptyLabel->setObjectName("previewEmpty");
    emptyLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(emptyLabel, 1);

    details = new QWidget(content);
    auto *detailLayout = new QVBoxLayout(details);
    detailLayout->setContentsMargins(0, 0, 0, 0);
    detailLayout->setSpacing(9);
    layout->addWidget(details);
    layout->addStretch();

    iconLabel = new QLabel(details);
    iconLabel->setAlignment(Qt::AlignCenter);
    iconLabel->setFixedHeight(238);
    iconLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    detailLayout->addWidget(iconLabel);
    detailLayout->addSpacing(9);

    nameLabel = new QLabel(details);
    nameLabel->setObjectName("previewName");
    nameLabel->setTextFormat(Qt::PlainText);
    nameLabel->setWordWrap(true);
    nameLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    detailLayout->addWidget(nameLabel);
    detailLayout->addSpacing(4);
    pathLabel = metadataRow(detailLayout, "folder", details);
    sizeLabel = metadataRow(detailLayout, "document", details);
    dateLabel = metadataRow(detailLayout, "calendar", details);
    typeLabel = metadataRow(detailLayout, "document", details);

    previewLabel = new QLabel(details);
    previewLabel->setObjectName("previewText");
    previewLabel->setWordWrap(true);
    previewLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    detailLayout->addWidget(previewLabel);
    detailLayout->addSpacing(8);

    auto *rule = new QFrame(details);
    rule->setObjectName("previewRule");
    rule->setFrameShape(QFrame::HLine);
    detailLayout->addWidget(rule);
    detailLayout->addSpacing(5);

    openButton = new QPushButton(Visuals::icon("open"), "  Abrir archivo", details);
    openButton->setProperty("primary", true);
    auto *location = new QPushButton(Visuals::icon("folder"), "  Abrir ubicación", details);
    for (auto *button : {openButton, location}) {
        button->setIconSize(QSize(22, 22));
        button->setFixedHeight(44);
        detailLayout->addWidget(button);
    }
    connect(openButton, &QPushButton::clicked, this, &PreviewWidget::openRequested);
    connect(location, &QPushButton::clicked, this, &PreviewWidget::locationRequested);
    clear();
}

void PreviewWidget::clear() {
    iconLabel->clear();
    previewLabel->clear();
    details->hide();
    emptyLabel->show();
}

void PreviewWidget::showPreview(const SearchResult &result) {
    const QString type = Visuals::typeName(result);
    const QString suffix = QFileInfo(result.fileName).suffix().toLower();
    nameLabel->setText(result.fileName);
    pathLabel->setText(Visuals::displayPath(result.dirPath));
    pathLabel->setToolTip(result.dirPath);
    sizeLabel->setText(result.isDir ? "—" : QString("%1 (%2 bytes)").arg(
        result.sizeString(), QLocale(QLocale::Spanish).toString(result.fileSize)));
    dateLabel->setText(Visuals::displayDate(result.lastModified));
    typeLabel->setText(type);
    openButton->setText(result.isDir ? "  Abrir carpeta" : "  Abrir archivo");

    QPixmap image;
    if (!result.isDir && type.startsWith("Imagen ")) {
        QImageReader reader(result.filePath);
        reader.setAutoTransform(true);
        if (reader.size().isValid()) {
            reader.setScaledSize(reader.size().scaled(QSize(205, 238), Qt::KeepAspectRatio));
            image = QPixmap::fromImage(reader.read());
        }
    }
    iconLabel->setPixmap(image.isNull() ? documentCard(result, type) : image);
    iconLabel->setToolTip(image.isNull() ? "Ficha del resultado" : "Vista previa de la imagen");
    previewLabel->setTextFormat(Qt::PlainText);
    previewLabel->clear();
    if (!result.snippet.isEmpty()) {
        const qsizetype start = result.snippetMatchStart;
        const qsizetype end = start + result.snippetMatchLength;
        previewLabel->setTextFormat(Qt::RichText);
        previewLabel->setText(QString("<b>Coincidencia en el contenido</b><p>%1"
                                      "<b style=\"background-color: #ffe389; color: #151522\">%2</b>%3</p>")
            .arg(result.snippet.left(start).toHtmlEscaped(),
                 result.snippet.mid(start, result.snippetMatchLength).toHtmlEscaped(),
                 result.snippet.mid(end).toHtmlEscaped()));
    } else if (!result.isDir && FileSearcher::supportsContent(suffix)) {
        QFile file(result.filePath);
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QTextStream in(&file);
            in.setEncoding(QStringConverter::Utf8);
            previewLabel->setText(in.read(1800));
        }
    }
    previewLabel->setVisible(!previewLabel->text().isEmpty());
    emptyLabel->hide();
    details->show();
}
