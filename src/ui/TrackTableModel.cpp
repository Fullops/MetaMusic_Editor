#include "ui/TrackTableModel.h"

#include <QColor>
#include <QFont>

TrackTableModel::TrackTableModel(QList<Track> *tracks, QObject *parent)
    : QAbstractTableModel(parent), m_tracks(tracks)
{
}

int TrackTableModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid() || !m_tracks)
        return 0;
    return static_cast<int>(m_tracks->size());
}

int TrackTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

QString TrackTableModel::statusText(const Track &t)
{
    const bool jp = TrackUtil::hasJapaneseInConvertible(t.current);
    if (t.isModified()) {
        if (jp)
            return QStringLiteral("あ Japonés");
        if (t.converted)
            return QStringLiteral("Convertido");
        return QStringLiteral("Modificado");
    }
    if (t.savedOnce)
        return QStringLiteral("Guardado");
    if (jp)
        return QStringLiteral("あ Japonés");
    if (t.converted)
        return QStringLiteral("Convertido");
    return QStringLiteral("—");
}

QVariant TrackTableModel::data(const QModelIndex &index, int role) const
{
    if (!m_tracks || !index.isValid() || index.row() < 0 || index.row() >= m_tracks->size())
        return {};
    const Track &t = m_tracks->at(index.row());

    switch (role) {
    case Qt::DisplayRole:
        switch (index.column()) {
        case ColState: return statusText(t);
        case ColFile:  return t.fileName();
        case ColTitle: return t.current.title;
        case ColArtist: return t.current.artist;
        case ColAlbum: return t.current.album;
        default: return {};
        }

    case Qt::ToolTipRole: {
        QString tip = t.filePath;
        tip += QStringLiteral("\nEstado: ") + statusText(t);
        if (!t.original.title.isEmpty() || !t.original.artist.isEmpty()) {
            const QStringList changed = changedFieldLabels(t.original, t.current);
            if (!changed.isEmpty())
                tip += QStringLiteral("\nCambios sin guardar: ") + changed.join(QStringLiteral(", "));
        }
        if (!t.warnings.isEmpty())
            tip += QStringLiteral("\nAvisos: ") + t.warnings.join(QStringLiteral(", "));
        return tip;
    }

    case Qt::ForegroundRole:
        if (index.column() == ColState) {
            if (TrackUtil::hasJapaneseInConvertible(t.current))
                return QColor(0xB4, 0x53, 0x09); // ambar
            if (t.converted || t.savedOnce)
                return QColor(0x15, 0x80, 0x3D); // verde
            if (t.isModified())
                return QColor(0x1D, 0x4E, 0xD8); // azul
            return QColor(0x6B, 0x72, 0x80);     // gris
        }
        return {};

    case Qt::FontRole:
        if (index.column() == ColState) {
            QFont f;
            f.setBold(statusText(t) != QStringLiteral("—"));
            return f;
        }
        return {};

    default:
        return {};
    }
}

QVariant TrackTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case ColState:  return QStringLiteral("Estado");
    case ColFile:   return QStringLiteral("Archivo");
    case ColTitle:  return QStringLiteral("Título");
    case ColArtist: return QStringLiteral("Artista");
    case ColAlbum:  return QStringLiteral("Álbum");
    default:        return {};
    }
}

void TrackTableModel::refreshRow(int row)
{
    if (!m_tracks || row < 0 || row >= m_tracks->size())
        return;
    emit dataChanged(index(row, 0), index(row, ColCount - 1));
}

void TrackTableModel::refreshAll()
{
    beginResetModel();
    endResetModel();
}

void TrackTableModel::beginAppendRows(int first, int count)
{
    if (count > 0)
        beginInsertRows(QModelIndex(), first, first + count - 1);
}

void TrackTableModel::endAppendRows()
{
    endInsertRows();
}

void TrackTableModel::removeRowAt(int row)
{
    if (!m_tracks || row < 0 || row >= m_tracks->size())
        return;
    beginRemoveRows(QModelIndex(), row, row);
    m_tracks->removeAt(row);
    endRemoveRows();
}
