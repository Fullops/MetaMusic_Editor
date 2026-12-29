#pragma once

#include <QDialog>
#include <QList>
#include <QStringList>

#include "core/Converter.h"

class QComboBox;
class QDialogButtonBox;
class QLabel;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QStackedWidget;
class Settings;
class Track;

// Dialogo de opciones del conversor de formato: perfil simplificado (maxima
// calidad / equilibrado / reducido, o sin perdida para FLAC/WAV) u opciones
// avanzadas por formato. Excluye las pistas que ya estan en el formato destino
// y desactiva Continuar si no queda ninguna.
class ConverterDialog : public QDialog {
    Q_OBJECT
public:
    ConverterDialog(const QList<Track> &tracks, const QList<int> &scopeRows, Settings *settings,
                    QWidget *parent = nullptr);

    QString targetFormat() const;
    ConvertOptions options() const;
    // Filas del ambito (en el orden original) que se pueden convertir al destino.
    QList<int> eligibleRows() const;
    QList<int> scopeRows() const { return m_rows; }

signals:
    void ffmpegPathChanged(const QString &path);

private slots:
    void onTargetChanged();
    void onProfileChanged();
    void onBrowseFfmpeg();
    void accept() override;

private:
    void loadIntoAdvanced(const ConvertOptions &opt);
    void updateState();
    QString target() const;

    QList<int> m_rows;
    QStringList m_suffixes;
    Settings *m_settings = nullptr;

    QComboBox *m_target = nullptr;
    QRadioButton *m_simpleRadio = nullptr;
    QRadioButton *m_advancedRadio = nullptr;
    QComboBox *m_profile = nullptr;
    QLabel *m_modeHint = nullptr;
    QLabel *m_profileSummary = nullptr;
    QLabel *m_scopeLabel = nullptr;
    QLabel *m_excludedLabel = nullptr;
    QLabel *m_lossyWarning = nullptr;
    QLabel *m_effectiveLabel = nullptr;
    QLabel *m_ffmpegStatus = nullptr;
    QPushButton *m_browseFfmpeg = nullptr;
    QStackedWidget *m_advStack = nullptr;
    QWidget *m_advPanel = nullptr;
    QComboBox *m_mp3Mode = nullptr;
    QComboBox *m_mp3Bitrate = nullptr;
    QComboBox *m_mp3VbrQuality = nullptr;
    QSpinBox *m_oggQuality = nullptr;
    QSpinBox *m_opusBitrate = nullptr;
    QSpinBox *m_m4aBitrate = nullptr;
    QSpinBox *m_flacLevel = nullptr;
    QComboBox *m_wavBits = nullptr;
    QComboBox *m_sampleRate = nullptr;
    QComboBox *m_channels = nullptr;
    QPushButton *m_continue = nullptr;
    QDialogButtonBox *m_buttons = nullptr;
};
