#pragma once

#include <QAbstractTableModel>
#include <QList>

#include "core/Track.h"

class TrackTableModel : public QAbstractTableModel {
    Q_OBJECT
public:
    enum Column {
        ColState = 0,
        ColFile,
        ColTitle,
        ColArtist,
        ColAlbum,
        ColCount
    };

    explicit TrackTableModel(QList<Track> *tracks, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

    // Reordena la lista por la columna indicada; la seleccion sigue a sus
    // pistas. column < 0 deja el orden como esta.
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

    void refreshRow(int row);
    void refreshAll();

    void beginAppendRows(int first, int count);
    void endAppendRows();

    // Quita la pista de la lista (solo del modelo en memoria; no toca archivos).
    void removeRowAt(int row);

    static QString statusText(const Track &track);

private:
    QList<Track> *m_tracks = nullptr;
    int m_lastLoadOrder = 0;
    void stampLoadOrder(); // numera las pistas recien llegadas
};
