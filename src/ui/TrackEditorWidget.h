#pragma once

#include <QHash>
#include <QImage>
#include <QStringList>
#include <QWidget>

#include "core/Track.h"

class QVBoxLayout;
class CoverLabel;
class QLabel;
class QLineEdit;
class QMenu;
class QPlainTextEdit;
class QAction;
class QSpinBox;
class QTabWidget;
class QToolButton;

// Panel de edicion de una pista: todos los campos son editables y los campos
// de texto muestran un boton "あ→A" cuando contienen japonés. Cada campo
// modificado muestra ademas un boton para volver a su valor original.
class TrackEditorWidget : public QWidget {
    Q_OBJECT
public:
    explicit TrackEditorWidget(QWidget *parent = nullptr);

    // Recarga completa (null = sin pista). index/total se usan para el
    // indicador "Pista X de Y" (index < 0 lo oculta). La portada se fija
    // aparte con setCover()/setCoverLoading().
    void setTrack(const Track *track, int index = -1, int total = 0);
    void updateButtons(const Track &track); // solo visibilidad de botones

    // Portada bajo demanda: `cacheKey` permite reutilizar la miniatura ya
    // decodificada sin volver a leer/decodificar la imagen. Si data esta vacio
    // y la clave esta en cache se usa la cache; si no, "Sin portada".
    void setCover(const QByteArray &data, const QString &mime, const QString &cacheKey = QString());
    void setCoverLoading();
    bool hasCachedCover(const QString &cacheKey) const;
    void clearCoverCache();

    // Menu del clic derecho en Artista, Artista del album y Compositor: el habitual mas
    // anadir el nombre que esta en position a Nombres o a Correcciones.
    QMenu *artistMenu(Field field, int position);

    // Aplica la escala de fuente/iconos vigente (UiTheme) a la portada, los
    // botones de icono y las alturas de los campos de texto.
    void applyAppearance();

protected:
    // Un clic sobre la portada abre el selector de imagen.
    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    void fieldEdited(Field field, const QString &value);
    void numberEdited(Field field, int value);
    void convertFieldRequested(Field field);
    void revertFieldRequested(Field field);
    void coverChanged(const QByteArray &data, const QString &mime);
    void coverCleared();
    void revertCoverRequested();
    void addNameRequested(const QString &name);
    void addCorrectionRequested(const QString &japanese, const QString &romaji);

private:
    struct LineControls {
        QLineEdit *edit = nullptr;
        QToolButton *convert = nullptr;
        QToolButton *revert = nullptr;
        QLabel *previous = nullptr; // valor original si el campo cambio
    };
    struct CoverCacheEntry {
        QImage image;        // ya escalada a 320 px como maximo
        bool hasCover = false;
    };

    QToolButton *makeSmallButton(const QString &text, const QString &objectName, const QString &tip);
    QToolButton *makeRevertButton(Field field);
    // header: campo grande y centrado de la cabecera, sin etiqueta encima.
    QLineEdit *addLineRow(QVBoxLayout *layout, Field field, bool header = false);
    void chooseCover();
    void renderCover();
    void cacheCover(const QString &key, const CoverCacheEntry &entry);
    void touchCoverKey(const QString &key);
    void showHelp();
    bool isConvertibleField(Field field) const;

    QHash<int, LineControls> m_lines;
    QPlainTextEdit *m_commentEdit = nullptr;
    QToolButton *m_commentConvert = nullptr;
    QToolButton *m_commentRevert = nullptr;
    QToolButton *m_lyricsRevert = nullptr;
    QToolButton *m_yearRevert = nullptr;
    QToolButton *m_trackRevert = nullptr;
    QToolButton *m_discRevert = nullptr;
    QPlainTextEdit *m_lyricsEdit = nullptr;
    QSpinBox *m_year = nullptr;
    QSpinBox *m_track = nullptr;
    QSpinBox *m_trackTotal = nullptr;
    QSpinBox *m_disc = nullptr;
    QSpinBox *m_discTotal = nullptr;
    QTabWidget *m_tabs = nullptr;
    QLabel *m_headerFile = nullptr;
    CoverLabel *m_coverPreview = nullptr;
    QToolButton *m_coverEdit = nullptr; // lapiz sobre la portada
    QAction *m_coverClear = nullptr;
    QAction *m_coverRevert = nullptr;
    QLabel *m_positionLabel = nullptr;
    QToolButton *m_helpButton = nullptr;
    QLabel *m_hint = nullptr;
    QWidget *m_content = nullptr;

    // Portada mostrada actualmente y cache LRU de miniaturas ya decodificadas.
    QImage m_coverImage;
    bool m_coverHasCover = false;
    bool m_coverLoading = false;
    QHash<QString, CoverCacheEntry> m_coverCache;
    QStringList m_coverCacheOrder;
    static constexpr int kCoverCacheMax = 16;

    Track m_trackCopy;
    bool m_hasTrack = false;
    bool m_loading = false;
};
