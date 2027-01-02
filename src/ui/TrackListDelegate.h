#pragma once

#include <QHash>
#include <QList>
#include <QPersistentModelIndex>
#include <QPixmap>
#include <QStyledItemDelegate>
#include <QStringList>

#include "core/Track.h"

class QAbstractItemView;
class QTimer;

// Fila de la lista en dos lineas: portada, titulo, «artista · album» y una
// marca de estado. Las miniaturas se leen solo para las filas que estan a la
// vista, de una en una para no detener la interfaz: lo que se deja atras al
// desplazarse no se lee.
class TrackListDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    TrackListDelegate(const QList<Track> *tracks, QAbstractItemView *view);

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
    void clearThumbnails();
    void setShowCovers(bool show);
    bool showCovers() const { return m_showCovers; }
    // Portadas en espera y ya leidas (para las pruebas).
    int pendingThumbnails() const { return m_pending.size(); }
    int cachedThumbnails() const { return m_cache.size(); }

private:
    struct Request {
        QString key;
        QString path;
        QString suffix;
        QByteArray data; // portada cambiada en memoria
        bool stored = false;
        QPersistentModelIndex index; // fila que la pidio
    };
    QPixmap thumbnail(const Track &track, const QModelIndex &index) const;
    bool isOnScreen(const QModelIndex &index) const;
    void loadNext();

    const QList<Track> *m_tracks = nullptr;
    QAbstractItemView *m_view = nullptr;
    QTimer *m_timer = nullptr;
    mutable QHash<QString, QPixmap> m_cache; // pixmap nulo = sin portada
    mutable QList<Request> m_pending;
    bool m_showCovers = true;
};
