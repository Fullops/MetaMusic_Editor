#pragma once

#include <QHash>
#include <QWidget>

#include "core/Track.h"

class QGridLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QToolButton;

// Panel de edicion de una pista: todos los campos son editables y los campos
// de texto muestran un boton "あ→A" cuando contienen japonés.
class TrackEditorWidget : public QWidget {
    Q_OBJECT
public:
    explicit TrackEditorWidget(QWidget *parent = nullptr);

    // Recarga completa (null = sin pista). index/total se usan para el
    // indicador "Pista X de Y" (index < 0 lo oculta).
    void setTrack(const Track *track, int index = -1, int total = 0);
    void updateButtons(const Track &track); // solo visibilidad de botones

signals:
    void fieldEdited(Field field, const QString &value);
    void numberEdited(Field field, int value);
    void convertFieldRequested(Field field);
    void revertFieldRequested(Field field);
    void coverChanged(const QByteArray &data, const QString &mime);
    void coverCleared();

private:
    struct LineControls {
        QLineEdit *edit = nullptr;
        QToolButton *convert = nullptr;
        QToolButton *revert = nullptr;
    };

    QToolButton *makeSmallButton(const QString &text, const QString &objectName, const QString &tip);
    QWidget *makeButtonBox(QToolButton *convert, QToolButton *revert);
    QLineEdit *addLineRow(QGridLayout *grid, int row, Field field);
    void chooseCover();
    void showCover(const QByteArray &data);
    bool isConvertibleField(Field field) const;

    QHash<int, LineControls> m_lines;
    QPlainTextEdit *m_commentEdit = nullptr;
    QToolButton *m_commentConvert = nullptr;
    QToolButton *m_commentRevert = nullptr;
    QPlainTextEdit *m_lyricsEdit = nullptr;
    QSpinBox *m_year = nullptr;
    QSpinBox *m_track = nullptr;
    QSpinBox *m_trackTotal = nullptr;
    QSpinBox *m_disc = nullptr;
    QSpinBox *m_discTotal = nullptr;
    QLabel *m_coverPreview = nullptr;
    QPushButton *m_coverLoad = nullptr;
    QPushButton *m_coverClear = nullptr;
    QLabel *m_positionLabel = nullptr;
    QLabel *m_hint = nullptr;
    QWidget *m_content = nullptr;

    Track m_trackCopy;
    bool m_hasTrack = false;
    bool m_loading = false;
};
