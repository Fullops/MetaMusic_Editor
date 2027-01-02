#include "ui/TrackListDelegate.h"

#include <QAbstractItemView>
#include <QHashFunctions>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>

#include "core/TagIO.h"
#include "ui/UiIcons.h"

namespace {
constexpr int kThumbPixels = 96; // nitidas tambien con escalado de pantalla
constexpr int kCacheMax = 2000;
} // namespace

TrackListDelegate::TrackListDelegate(const QList<Track> *tracks, QAbstractItemView *view)
    : QStyledItemDelegate(view), m_tracks(tracks), m_view(view)
{
    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &TrackListDelegate::loadNext);
}

void TrackListDelegate::clearThumbnails()
{
    m_cache.clear();
    m_pending.clear();
}

void TrackListDelegate::setShowCovers(bool show)
{
    if (m_showCovers == show)
        return;
    m_showCovers = show;
    clearThumbnails(); // sin portadas no se guarda nada en memoria
    m_view->viewport()->update();
}

bool TrackListDelegate::isOnScreen(const QModelIndex &index) const
{
    // Una fila oculta por el filtro o fuera de la vista no cuenta.
    return index.isValid() && m_view->visualRect(index).intersects(m_view->viewport()->rect());
}

QPixmap TrackListDelegate::thumbnail(const Track &t, const QModelIndex &index) const
{
    const QString key = t.coverStored
                            ? t.filePath + QLatin1Char('#') + QString::number(qHash(t.current.cover))
                            : t.filePath;
    const auto it = m_cache.constFind(key);
    if (it != m_cache.constEnd())
        return it.value();
    for (Request &r : m_pending) {
        if (r.key == key) {
            r.index = index;
            return {};
        }
    }
    m_pending.append({ key, t.filePath, t.suffix, t.coverStored ? t.current.cover : QByteArray(),
                       t.coverStored, index });
    if (!m_timer->isActive())
        m_timer->start(0);
    return {};
}

void TrackListDelegate::loadNext()
{
    // Al desplazarse se piden muchas mas de las que quedan a la vista: las que
    // ya no se ven se descartan (se vuelven a pedir si reaparecen) y de las
    // visibles se lee primero la de mas arriba.
    m_pending.removeIf([this](const Request &r) { return !isOnScreen(r.index); });
    if (m_pending.isEmpty())
        return;
    int first = 0;
    for (int i = 1; i < m_pending.size(); ++i) {
        if (m_pending.at(i).index.row() < m_pending.at(first).index.row())
            first = i;
    }
    const Request request = m_pending.takeAt(first);
    QByteArray data = request.data;
    if (!request.stored) {
        QString mime;
        QString error;
        if (!TagIO::readCover(request.path, request.suffix, &data, &mime, &error))
            data.clear();
    }
    // Igual que en el editor: solo JPEG y PNG, reconocidos por su firma.
    const char *format = data.startsWith("\xFF\xD8\xFF") ? "JPG"
                         : data.startsWith("\x89PNG") ? "PNG" : nullptr;
    QPixmap thumb;
    QImage image;
    if (format && image.loadFromData(data, format)) {
        image = image.scaled(kThumbPixels, kThumbPixels, Qt::KeepAspectRatioByExpanding,
                             Qt::SmoothTransformation);
        thumb = QPixmap::fromImage(image.copy((image.width() - kThumbPixels) / 2,
                                              (image.height() - kThumbPixels) / 2,
                                              kThumbPixels, kThumbPixels));
    }
    if (m_cache.size() >= kCacheMax)
        m_cache.clear();
    m_cache.insert(request.key, thumb);
    m_view->viewport()->update();
    if (!m_pending.isEmpty())
        m_timer->start(0);
}

void TrackListDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                              const QModelIndex &index) const
{
    if (!m_tracks || index.row() < 0 || index.row() >= m_tracks->size())
        return;
    const Track &t = m_tracks->at(index.row());
    const QPalette &palette = option.palette;
    const bool dark = palette.color(QPalette::Base).lightness() < 128;
    const QColor text = palette.color(QPalette::Text);
    const QColor muted = dark ? QColor(0xA8, 0xAF, 0xBA) : QColor(0x4B, 0x55, 0x63);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    const QRect card = option.rect.adjusted(2, 2, -2, -2);
    if (option.state & QStyle::State_Selected) {
        painter->setBrush(QColor(0x3B, 0x82, 0xF6, dark ? 60 : 45));
        painter->drawRoundedRect(card, 8, 8);
    } else if (option.state & QStyle::State_MouseOver) {
        painter->setBrush(QColor(0x80, 0x80, 0x80, 30));
        painter->drawRoundedRect(card, 8, 8);
    }

    const int side = card.height() - 10;
    const QRect cover(card.left() + 8, card.top() + 5, side, side);
    QPainterPath clip;
    clip.addRoundedRect(cover, 6, 6);
    const QPixmap thumb = m_showCovers ? thumbnail(t, index) : QPixmap();
    if (!m_showCovers) {
        // Sin portada, el texto ocupa su sitio.
    } else if (thumb.isNull()) {
        painter->fillPath(clip, QColor(0x80, 0x80, 0x80, 40));
        UiIcons::icon(UiIcons::Glyph::Music, muted)
            .paint(painter, cover.adjusted(side / 4, side / 4, -side / 4, -side / 4));
    } else {
        painter->save();
        painter->setRenderHint(QPainter::SmoothPixmapTransform);
        painter->setClipPath(clip);
        painter->drawPixmap(cover, thumb);
        painter->restore();
    }

    // Marca de estado (la descripcion emergente lo explica con palabras).
    QString mark;
    QColor markColor;
    if (t.hasJapaneseInConvertible()) {
        mark = QStringLiteral("あ");
        markColor = dark ? QColor(0xF5, 0x9E, 0x0B) : QColor(0xB4, 0x53, 0x09);
    } else if (t.isModified()) {
        mark = QStringLiteral("●");
        markColor = dark ? QColor(0x7D, 0xB3, 0xF5) : QColor(0x1D, 0x4E, 0xD8);
    } else if (t.savedOnce || t.converted) {
        mark = QStringLiteral("✓");
        markColor = dark ? QColor(0x4A, 0xDE, 0x80) : QColor(0x15, 0x80, 0x3D);
    }

    const int textLeft = m_showCovers ? cover.right() + 12 : card.left() + 12;
    const QRect texts(textLeft, card.top() + 3, card.right() - textLeft - 32, card.height() - 6);
    const QString title = t.current.title.isEmpty() ? t.fileName() : t.current.title;
    QStringList parts;
    if (!t.current.artist.isEmpty())
        parts << t.current.artist;
    if (!t.current.album.isEmpty())
        parts << t.current.album;
    const QString subtitle = parts.isEmpty() ? t.fileName() : parts.join(QStringLiteral(" · "));

    QFont bold = option.font;
    bold.setBold(true);
    painter->setFont(bold);
    painter->setPen(text);
    painter->drawText(QRect(texts.left(), texts.top(), texts.width(), texts.height() / 2),
                      Qt::AlignLeft | Qt::AlignBottom,
                      QFontMetrics(bold).elidedText(title, Qt::ElideRight, texts.width()));
    painter->setFont(option.font);
    painter->setPen(muted);
    painter->drawText(QRect(texts.left(), texts.top() + texts.height() / 2, texts.width(), texts.height() / 2),
                      Qt::AlignLeft | Qt::AlignTop,
                      option.fontMetrics.elidedText(subtitle, Qt::ElideRight, texts.width()));
    if (!mark.isEmpty()) {
        painter->setPen(markColor);
        painter->drawText(card.adjusted(0, 0, -10, 0), Qt::AlignRight | Qt::AlignVCenter, mark);
    }
    painter->restore();
}
