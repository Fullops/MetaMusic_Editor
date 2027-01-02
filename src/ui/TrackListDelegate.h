#pragma once

#include <QHash>
#include <QList>
#include <QPixmap>
#include <QStyledItemDelegate>
#include <QStringList>

#include "core/Track.h"

class QAbstractItemView;
class QTimer;

// Fila de la lista en dos lineas: portada, titulo, «artista · album» y una
// marca de estado. Las miniaturas se leen solo para las filas que se dibujan,
// de una en una para no detener la interfaz.
class TrackListDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    TrackListDelegate(const QList<Track> *tracks, QAbstractItemView *view);

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
    void clearThumbnails();

private:
    struct Request {
        QString key;
        QString path;
        QString suffix;
        QByteArray data; // portada cambiada en memoria
        bool stored = false;
    };
    QPixmap thumbnail(const Track &track) const;
    void loadNext();

    const QList<Track> *m_tracks = nullptr;
    QAbstractItemView *m_view = nullptr;
    QTimer *m_timer = nullptr;
    mutable QHash<QString, QPixmap> m_cache; // pixmap nulo = sin portada
    mutable QList<Request> m_pending;
};
