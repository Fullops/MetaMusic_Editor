#include "ui/ConverterDialog.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QVBoxLayout>

#include "app/Settings.h"
#include "core/Track.h"
#include "ui/UiTheme.h"

ConverterDialog::ConverterDialog(const QList<Track> &tracks, const QList<int> &scopeRows, Settings *settings,
                                 QWidget *parent)
    : QDialog(parent), m_settings(settings)
{
    setObjectName(QStringLiteral("converterDialog"));
    setWindowTitle(QStringLiteral("Convertir formato de audio"));
    setMinimumWidth(620);

    for (int row : scopeRows) {
        if (row >= 0 && row < tracks.size()) {
            m_rows << row;
            m_suffixes << tracks.at(row).suffix.toLower();
        }
    }

    auto *layout = new QVBoxLayout(this);
    auto *intro = new QLabel(QStringLiteral(
        "Convierte el audio con FFmpeg y copia las etiquetas y la portada actuales (editadas o convertidas) "
        "al archivo nuevo. Los archivos originales no se modifican."), this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    m_scopeLabel = new QLabel(this);
    m_scopeLabel->setObjectName(QStringLiteral("converterScopeLabel"));
    m_scopeLabel->setStyleSheet(QStringLiteral("font-weight: 600;"));
    layout->addWidget(m_scopeLabel);

    // ---------------- Formato de destino ----------------
    auto *formatGroup = new QGroupBox(QStringLiteral("Formato de destino"), this);
    auto *formatForm = new QFormLayout(formatGroup);
    m_target = new QComboBox(formatGroup);
    m_target->setObjectName(QStringLiteral("convertTargetCombo"));
    for (const QString &fmt : Converter::targetFormats())
        m_target->addItem(Converter::displayName(fmt), fmt);
    formatForm->addRow(QStringLiteral("Convertir a:"), m_target);
    auto *formatHint = new QLabel(QStringLiteral(
        "Las pistas que ya están en el formato destino no se recomprimen."), formatGroup);
    formatHint->setWordWrap(true);
    formatHint->setStyleSheet(QStringLiteral("color: #6b7280;"));
    formatForm->addRow(formatHint);
    layout->addWidget(formatGroup);

    // ---------------- Calidad ----------------
    auto *qualityGroup = new QGroupBox(QStringLiteral("Calidad"), this);
    auto *qualityLayout = new QVBoxLayout(qualityGroup);
    auto *modeGroup = new QButtonGroup(this);

    m_simpleRadio = new QRadioButton(QStringLiteral("Simplificada (perfiles)"), qualityGroup);
    m_simpleRadio->setObjectName(QStringLiteral("convertSimpleRadio"));
    m_advancedRadio = new QRadioButton(QStringLiteral("Avanzada (opciones por formato)"), qualityGroup);
    m_advancedRadio->setObjectName(QStringLiteral("convertAdvancedRadio"));
    modeGroup->addButton(m_simpleRadio);
    modeGroup->addButton(m_advancedRadio);
    qualityLayout->addWidget(m_simpleRadio);

    auto *profileRow = new QHBoxLayout;
    profileRow->setContentsMargins(24, 0, 0, 0);
    profileRow->addWidget(new QLabel(QStringLiteral("Perfil:"), qualityGroup));
    m_profile = new QComboBox(qualityGroup);
    m_profile->setObjectName(QStringLiteral("convertProfileCombo"));
    m_profile->addItems({ QString(), QString(), QString() });
    profileRow->addWidget(m_profile, 1);
    qualityLayout->addLayout(profileRow);

    m_profileSummary = new QLabel(qualityGroup);
    m_profileSummary->setObjectName(QStringLiteral("converterProfileSummary"));
    m_profileSummary->setContentsMargins(24, 0, 0, 0);
    m_profileSummary->setWordWrap(true);
    m_profileSummary->setStyleSheet(QStringLiteral("color: #1d4ed8; font-weight: 600;"));
    qualityLayout->addWidget(m_profileSummary);

    m_modeHint = new QLabel(qualityGroup);
    m_modeHint->setContentsMargins(24, 0, 0, 0);
    m_modeHint->setWordWrap(true);
    m_modeHint->setStyleSheet(QStringLiteral("color: #6b7280;"));
    qualityLayout->addWidget(m_modeHint);

    qualityLayout->addSpacing(4);
    qualityLayout->addWidget(m_advancedRadio);

    m_advPanel = new QWidget(qualityGroup);
    auto *advForm = new QFormLayout(m_advPanel);
    advForm->setContentsMargins(24, 0, 0, 0);

    m_advStack = new QStackedWidget(m_advPanel);
    const QStringList formats = Converter::targetFormats();
    for (const QString &fmt : formats) {
        QWidget *page = new QWidget(m_advStack);
        auto *h = new QHBoxLayout(page);
        h->setContentsMargins(0, 0, 0, 0);
        if (fmt == QLatin1String("mp3")) {
            m_mp3Mode = new QComboBox(page);
            m_mp3Mode->setObjectName(QStringLiteral("convertMp3Mode"));
            m_mp3Mode->addItem(QStringLiteral("CBR (bitrate fijo)"));
            m_mp3Mode->addItem(QStringLiteral("VBR (calidad variable)"));
            m_mp3Bitrate = new QComboBox(page);
            m_mp3Bitrate->setObjectName(QStringLiteral("convertMp3Bitrate"));
            for (int kbps : { 64, 96, 128, 160, 192, 224, 256, 320 })
                m_mp3Bitrate->addItem(QStringLiteral("%1 kbps").arg(kbps), kbps);
            m_mp3VbrQuality = new QComboBox(page);
            m_mp3VbrQuality->setObjectName(QStringLiteral("convertMp3VbrQuality"));
            for (int q = 0; q <= 9; ++q)
                m_mp3VbrQuality->addItem(QStringLiteral("V%1%2").arg(q).arg(q == 0 ? QStringLiteral(" (mejor)") : QString()), q);
            h->addWidget(new QLabel(QStringLiteral("Modo:"), page));
            h->addWidget(m_mp3Mode);
            h->addWidget(new QLabel(QStringLiteral("Bitrate:"), page));
            h->addWidget(m_mp3Bitrate);
            h->addWidget(new QLabel(QStringLiteral("Calidad:"), page));
            h->addWidget(m_mp3VbrQuality);
        } else if (fmt == QLatin1String("ogg")) {
            m_oggQuality = new QSpinBox(page);
            m_oggQuality->setObjectName(QStringLiteral("convertOggQuality"));
            m_oggQuality->setRange(0, 10);
            m_oggQuality->setSuffix(QStringLiteral(" (10 = máxima)"));
            h->addWidget(new QLabel(QStringLiteral("Calidad Vorbis:"), page));
            h->addWidget(m_oggQuality);
            h->addStretch(1);
        } else if (fmt == QLatin1String("opus")) {
            m_opusBitrate = new QSpinBox(page);
            m_opusBitrate->setObjectName(QStringLiteral("convertOpusBitrate"));
            m_opusBitrate->setRange(16, 510);
            m_opusBitrate->setSingleStep(8);
            m_opusBitrate->setSuffix(QStringLiteral(" kbps"));
            h->addWidget(new QLabel(QStringLiteral("Bitrate:"), page));
            h->addWidget(m_opusBitrate);
            h->addWidget(new QLabel(QStringLiteral("(VBR, 48 kHz)"), page));
            h->addStretch(1);
        } else if (fmt == QLatin1String("m4a")) {
            m_m4aBitrate = new QSpinBox(page);
            m_m4aBitrate->setObjectName(QStringLiteral("convertM4aBitrate"));
            m_m4aBitrate->setRange(64, 320);
            m_m4aBitrate->setSingleStep(16);
            m_m4aBitrate->setSuffix(QStringLiteral(" kbps"));
            h->addWidget(new QLabel(QStringLiteral("Bitrate AAC:"), page));
            h->addWidget(m_m4aBitrate);
            h->addStretch(1);
        } else if (fmt == QLatin1String("flac")) {
            m_flacLevel = new QSpinBox(page);
            m_flacLevel->setObjectName(QStringLiteral("convertFlacLevel"));
            m_flacLevel->setRange(0, 8);
            m_flacLevel->setToolTip(QStringLiteral("0 = más rápido y archivo más grande; 8 = máxima compresión (sin pérdida en todos los niveles)"));
            h->addWidget(new QLabel(QStringLiteral("Nivel de compresión:"), page));
            h->addWidget(m_flacLevel);
            h->addWidget(new QLabel(QStringLiteral("(sin pérdida)"), page));
            h->addStretch(1);
        } else if (fmt == QLatin1String("wav")) {
            m_wavBits = new QComboBox(page);
            m_wavBits->setObjectName(QStringLiteral("convertWavBits"));
            m_wavBits->addItem(QStringLiteral("16 bits (PCM)"), 16);
            m_wavBits->addItem(QStringLiteral("24 bits (PCM)"), 24);
            h->addWidget(new QLabel(QStringLiteral("Profundidad:"), page));
            h->addWidget(m_wavBits);
            h->addStretch(1);
        } else {
            h->addStretch(1);
        }
        m_advStack->addWidget(page);
    }
    advForm->addRow(QStringLiteral("Ajustes:"), m_advStack);

    m_sampleRate = new QComboBox(m_advPanel);
    m_sampleRate->setObjectName(QStringLiteral("convertSampleRate"));
    m_sampleRate->addItem(QStringLiteral("Original"), 0);
    m_sampleRate->addItem(QStringLiteral("44,1 kHz"), 44100);
    m_sampleRate->addItem(QStringLiteral("48 kHz"), 48000);
    advForm->addRow(QStringLiteral("Frecuencia de muestreo:"), m_sampleRate);

    m_channels = new QComboBox(m_advPanel);
    m_channels->setObjectName(QStringLiteral("convertChannels"));
    m_channels->addItem(QStringLiteral("Original"), 0);
    m_channels->addItem(QStringLiteral("Estéreo"), 2);
    m_channels->addItem(QStringLiteral("Mono"), 1);
    advForm->addRow(QStringLiteral("Canales:"), m_channels);
    qualityLayout->addWidget(m_advPanel);

    m_effectiveLabel = new QLabel(qualityGroup);
    m_effectiveLabel->setObjectName(QStringLiteral("converterEffectiveLabel"));
    m_effectiveLabel->setWordWrap(true);
    qualityLayout->addWidget(m_effectiveLabel);

    m_excludedLabel = new QLabel(qualityGroup);
    m_excludedLabel->setObjectName(QStringLiteral("converterExcludedLabel"));
    m_excludedLabel->setWordWrap(true);
    qualityLayout->addWidget(m_excludedLabel);

    m_lossyWarning = new QLabel(qualityGroup);
    m_lossyWarning->setObjectName(QStringLiteral("converterLossyWarning"));
    m_lossyWarning->setWordWrap(true);
    m_lossyWarning->setStyleSheet(QStringLiteral("color: #b45309;"));
    qualityLayout->addWidget(m_lossyWarning);
    layout->addWidget(qualityGroup);

    // ---------------- Motor ----------------
    auto *engineGroup = new QGroupBox(QStringLiteral("Motor de conversión (FFmpeg)"), this);
    auto *engineRow = new QHBoxLayout(engineGroup);
    m_ffmpegStatus = new QLabel(engineGroup);
    m_ffmpegStatus->setObjectName(QStringLiteral("converterFfmpegStatus"));
    m_ffmpegStatus->setWordWrap(true);
    m_ffmpegStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_browseFfmpeg = new QPushButton(QStringLiteral("Examinar…"), engineGroup);
    m_browseFfmpeg->setToolTip(QStringLiteral("Elegir el ejecutable ffmpeg (se guarda en Ajustes → Conversión)"));
    engineRow->addWidget(m_ffmpegStatus, 1);
    engineRow->addWidget(m_browseFfmpeg);
    layout->addWidget(engineGroup);

    m_buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_continue = m_buttons->addButton(QStringLiteral("Continuar"), QDialogButtonBox::AcceptRole);
    m_continue->setObjectName(QStringLiteral("convertAcceptButton"));
    m_buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Cancelar"));
    m_continue->setDefault(true);
    UiTheme::markPrimary(m_continue);
    layout->addWidget(m_buttons);

    // ---------------- Estado inicial ----------------
    const QString wanted = m_settings ? m_settings->convTarget : QStringLiteral("mp3");
    const int targetIdx = m_target->findData(wanted);
    m_target->setCurrentIndex(targetIdx >= 0 ? targetIdx : 0);
    const int profileIdx = m_settings ? qBound(0, m_settings->convProfile, 2) : 0;
    m_profile->setCurrentIndex(profileIdx);
    if (m_settings && m_settings->convAdvanced)
        m_advancedRadio->setChecked(true);
    else
        m_simpleRadio->setChecked(true);
    m_advStack->setCurrentIndex(qMax(0, m_target->currentIndex()));
    loadIntoAdvanced(Converter::profileOptions(target(), profileIdx));

    connect(m_target, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &ConverterDialog::onTargetChanged);
    connect(m_profile, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &ConverterDialog::onProfileChanged);
    connect(m_simpleRadio, &QRadioButton::toggled, this, &ConverterDialog::updateState);
    connect(m_advancedRadio, &QRadioButton::toggled, this, &ConverterDialog::updateState);
    connect(m_browseFfmpeg, &QPushButton::clicked, this, &ConverterDialog::onBrowseFfmpeg);
    connect(m_buttons, &QDialogButtonBox::accepted, this, &ConverterDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    if (m_mp3Mode) {
        connect(m_mp3Mode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
            updateState();
        });
    }
    for (QComboBox *combo : { m_mp3Bitrate, m_mp3VbrQuality, m_wavBits, m_sampleRate, m_channels }) {
        if (combo)
            connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &ConverterDialog::updateState);
    }
    for (QSpinBox *spin : { m_oggQuality, m_opusBitrate, m_m4aBitrate, m_flacLevel }) {
        if (spin)
            connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), this, &ConverterDialog::updateState);
    }

    updateState();
}

QString ConverterDialog::target() const
{
    return m_target->currentData().toString().toLower();
}

QString ConverterDialog::targetFormat() const
{
    return target();
}

void ConverterDialog::loadIntoAdvanced(const ConvertOptions &opt)
{
    if (m_mp3Mode)
        m_mp3Mode->setCurrentIndex(opt.vbr ? 1 : 0);
    if (m_mp3Bitrate) {
        int idx = m_mp3Bitrate->findData(opt.bitrateKbps);
        if (idx < 0)
            idx = m_mp3Bitrate->findData(128);
        m_mp3Bitrate->setCurrentIndex(idx);
    }
    if (m_mp3VbrQuality)
        m_mp3VbrQuality->setCurrentIndex(qBound(0, opt.vbrQuality, 9));
    if (m_oggQuality)
        m_oggQuality->setValue(qBound(0, opt.vorbisQuality, 10));
    if (m_opusBitrate)
        m_opusBitrate->setValue(qBound(16, opt.bitrateKbps, 510));
    if (m_m4aBitrate)
        m_m4aBitrate->setValue(qBound(64, opt.bitrateKbps, 320));
    if (m_flacLevel)
        m_flacLevel->setValue(qBound(0, opt.flacLevel, 8));
    if (m_wavBits) {
        const int idx = m_wavBits->findData(opt.wavBits == 24 ? 24 : 16);
        m_wavBits->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    if (m_sampleRate) {
        const int idx = m_sampleRate->findData(opt.sampleRate);
        m_sampleRate->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    if (m_channels) {
        const int idx = m_channels->findData(opt.channels);
        m_channels->setCurrentIndex(idx >= 0 ? idx : 0);
    }
}

void ConverterDialog::onTargetChanged()
{
    m_advStack->setCurrentIndex(qMax(0, m_target->currentIndex()));
    loadIntoAdvanced(Converter::profileOptions(target(), m_profile->currentIndex()));
    updateState();
}

void ConverterDialog::onProfileChanged()
{
    loadIntoAdvanced(Converter::profileOptions(target(), m_profile->currentIndex()));
    updateState();
}

QList<int> ConverterDialog::eligibleRows() const
{
    QList<int> out;
    const QString t = target();
    for (int i = 0; i < m_rows.size(); ++i) {
        if (i < m_suffixes.size() && !Converter::isSameFormat(m_suffixes.at(i), t))
            out << m_rows.at(i);
    }
    return out;
}

ConvertOptions ConverterDialog::options() const
{
    const QString t = target();
    const int profileIdx = m_profile->currentIndex();
    if (m_simpleRadio->isChecked())
        return Converter::profileOptions(t, profileIdx);

    ConvertOptions o = Converter::profileOptions(t, profileIdx);
    o.advanced = true;
    o.profile = profileIdx;
    o.sampleRate = m_sampleRate->currentData().toInt();
    o.channels = m_channels->currentData().toInt();
    if (t == QLatin1String("mp3")) {
        o.vbr = m_mp3Mode->currentIndex() == 1;
        o.bitrateKbps = m_mp3Bitrate->currentData().toInt();
        o.vbrQuality = m_mp3VbrQuality->currentIndex();
    } else if (t == QLatin1String("ogg")) {
        o.vorbisQuality = m_oggQuality->value();
    } else if (t == QLatin1String("opus")) {
        o.bitrateKbps = m_opusBitrate->value();
        o.sampleRate = 48000; // libopus siempre trabaja a 48 kHz
        o.vbr = true;
    } else if (t == QLatin1String("m4a")) {
        o.bitrateKbps = m_m4aBitrate->value();
    } else if (t == QLatin1String("flac")) {
        o.flacLevel = m_flacLevel->value();
    } else if (t == QLatin1String("wav")) {
        o.wavBits = m_wavBits->currentData().toInt();
    }
    return o;
}

void ConverterDialog::updateState()
{
    const QString t = target();
    const bool simple = m_simpleRadio->isChecked();
    const int profileIdx = m_profile->currentIndex();

    const QStringList labels = Converter::profileLabels(t);
    for (int i = 0; i < m_profile->count() && i < labels.size(); ++i)
        m_profile->setItemText(i, labels.at(i));
    m_profile->setEnabled(simple);
    m_profileSummary->setText(Converter::profileSummary(t, profileIdx));
    m_modeHint->setText(Converter::isLosslessFormat(t)
                            ? QStringLiteral("Sin pérdida: la calidad del audio no cambia; el perfil solo ajusta compresión y tamaño.")
                            : QStringLiteral("Con pérdida: el perfil fija la calidad y el bitrate resultante."));
    m_advPanel->setEnabled(!simple);

    const bool isOpus = (t == QLatin1String("opus"));
    m_sampleRate->setEnabled(!simple && !isOpus);
    m_channels->setEnabled(!simple);
    if (m_mp3Mode) {
        const bool vbr = m_mp3Mode->currentIndex() == 1;
        m_mp3Bitrate->setEnabled(!vbr);
        m_mp3VbrQuality->setEnabled(vbr);
        m_mp3Mode->setEnabled(!simple);
    }

    int eligible = 0;
    int excluded = 0;
    bool hasLossy = false;
    for (int i = 0; i < m_suffixes.size(); ++i) {
        if (Converter::isSameFormat(m_suffixes.at(i), t)) {
            ++excluded;
        } else {
            ++eligible;
            if (Converter::isLossyFormat(m_suffixes.at(i)))
                hasLossy = true;
        }
    }

    m_scopeLabel->setText(QStringLiteral("Pistas en el ámbito: %1 · se convertirán %2").arg(m_rows.size()).arg(eligible));

    if (eligible == 0) {
        m_excludedLabel->setVisible(true);
        m_excludedLabel->setStyleSheet(QStringLiteral("color: #b91c1c; font-weight: 600;"));
        m_excludedLabel->setText(QStringLiteral("El formato de destino debe ser distinto del de origen: todas las pistas ya están en formato %1.")
                                     .arg(Converter::displayName(t)));
    } else if (excluded > 0) {
        m_excludedLabel->setVisible(true);
        m_excludedLabel->setStyleSheet(QStringLiteral("color: #b45309;"));
        m_excludedLabel->setText(QStringLiteral("%1 pista(s) ya están en formato %2: no se recomprimen y al continuar podrás copiarlas.")
                                     .arg(excluded).arg(Converter::displayName(t)));
    } else {
        m_excludedLabel->setVisible(false);
    }

    const bool lossyWarning = eligible > 0 && Converter::isLosslessFormat(t) && hasLossy;
    m_lossyWarning->setVisible(lossyWarning);
    if (lossyWarning) {
        m_lossyWarning->setText(QStringLiteral("Aviso: algunas pistas de origen ya tienen pérdida (MP3/OGG/Opus/M4A); convertirlas a %1 no recupera la calidad perdida.")
                                    .arg(Converter::displayName(t)));
    }

    const ConvertOptions opt = options();
    m_effectiveLabel->setText(QStringLiteral("Configuración efectiva: %1").arg(Converter::summary(opt)));

    const QString configured = m_settings ? m_settings->ffmpegPath : QString();
    const QString resolved = Converter::resolveFfmpeg(configured);
    const bool ffmpegOk = !resolved.isEmpty();
    if (ffmpegOk) {
        m_ffmpegStatus->setText(QStringLiteral("FFmpeg: %1").arg(QDir::toNativeSeparators(resolved)));
        m_ffmpegStatus->setStyleSheet(QStringLiteral("color: #15803d;"));
        m_ffmpegStatus->setToolTip(resolved);
    } else {
        m_ffmpegStatus->setText(QStringLiteral("No se encontró FFmpeg. Instálalo o indica su ruta con «Examinar…»."));
        m_ffmpegStatus->setStyleSheet(QStringLiteral("color: #b91c1c; font-weight: 600;"));
    }

    if (m_continue)
        m_continue->setEnabled(eligible > 0 && ffmpegOk);
}

void ConverterDialog::onBrowseFfmpeg()
{
    QString start;
    if (m_settings && !m_settings->ffmpegPath.trimmed().isEmpty())
        start = QFileInfo(m_settings->ffmpegPath.trimmed()).absolutePath();
    else
        start = QDir::homePath();
#ifdef Q_OS_WIN
    const QString filter = QStringLiteral("FFmpeg (ffmpeg.exe);;Ejecutables (*.exe);;Todos los archivos (*)");
#else
    const QString filter = QStringLiteral("Todos los archivos (*)");
#endif
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Elegir el ejecutable de FFmpeg"), start, filter);
    if (path.isEmpty())
        return;
    QString version;
    QString err;
    if (!Converter::checkFfmpeg(path, &version, &err)) {
        QMessageBox::warning(this, QStringLiteral("FFmpeg no válido"), err);
        return;
    }
    if (m_settings) {
        m_settings->ffmpegPath = QDir::cleanPath(path);
        emit ffmpegPathChanged(m_settings->ffmpegPath);
    }
    updateState();
    if (!version.isEmpty())
        m_ffmpegStatus->setToolTip(version);
}

void ConverterDialog::accept()
{
    if (eligibleRows().isEmpty()) {
        QMessageBox::warning(this, windowTitle(),
                             QStringLiteral("El formato de destino debe ser distinto del de origen."));
        return;
    }
    const QString configured = m_settings ? m_settings->ffmpegPath : QString();
    if (Converter::resolveFfmpeg(configured).isEmpty()) {
        QMessageBox::warning(this, windowTitle(),
                             QStringLiteral("No se encontró FFmpeg. Instálalo o indica su ruta con «Examinar…»."));
        return;
    }
    if (m_settings) {
        m_settings->convTarget = target();
        m_settings->convProfile = m_profile->currentIndex();
        m_settings->convAdvanced = m_advancedRadio->isChecked();
    }
    QDialog::accept();
}
