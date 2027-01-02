#include <QHash>
#include <QRegularExpression>
#include <QDirIterator>
#include <QDialogButtonBox>
#include <QtTest>

#include <QAbstractButton>
#include <QAbstractItemModel>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QEnterEvent>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QMessageBox>
#include <QItemSelectionModel>
#include <QJsonDocument>
#include <QLabel>
#include <QHeaderView>
#include <QFileDialog>
#include <QLineEdit>
#include <QPalette>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QProgressDialog>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QDate>
#include <QTableView>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>

#include "app/AppPaths.h"
#include "app/ConfigTransfer.h"
#include "app/Settings.h"
#include "core/Converter.h"
#include "core/Exporter.h"
#include "core/ProjectFile.h"
#include "core/TagIO.h"
#include "core/Track.h"
#include "core/TrackFields.h"
#include "ui/ConverterDialog.h"
#include "ui/MainWindow.h"
#include "ui/NormalizeDialog.h"
#include "ui/ProgressCount.h"
#include "ui/SettingsDialog.h"
#include <memory>
#include <QSignalSpy>
#include <QMenu>
#include "ui/LetterIndex.h"
#include "ui/TrackEditorWidget.h"
#include "ui/TrackTableModel.h"
#include "ui/TrackListDelegate.h"
#include "ui/CoverLabel.h"
#include "app/I18n.h"
#include "app/LanguageController.h"
#include "ui/UiTheme.h"

namespace {

QString audioFixture(const QString &name)
{
    return QStringLiteral(MM_TEST_DATA_DIR "/audio/") + name;
}

QString copyFixture(const QString &name, const QString &destDir)
{
    const QString dst = QDir(destDir).filePath(name);
    QFile::remove(dst);
    if (!QFile::copy(audioFixture(name), dst))
        return {};
    return dst;
}

QByteArray readAll(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

QByteArray sha(const QByteArray &data)
{
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256);
}

QByteArray tinyPng()
{
    return QByteArray::fromBase64(
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNkYPhfDwAChwGA60e6kgAAAABJRU5ErkJggg==");
}

QAction *findActionByPrefix(QWidget *w, const QString &prefix)
{
    for (QAction *a : w->findChildren<QAction *>()) {
        if (a->text().startsWith(prefix))
            return a;
    }
    return nullptr;
}

QAction *findActionByName(QWidget *w, const QString &name)
{
    for (QAction *a : w->findChildren<QAction *>()) {
        if (a->objectName() == name)
            return a;
    }
    return nullptr;
}

// Acepta (o rechaza) automaticamente los avisos de confirmacion al quitar
// pistas de la lista.
struct RemoveDialogAuto {
    QTimer timer;
    int count = 0;
    bool checkDontAsk = false;
    bool rejectMode = false;
    bool pending = false;

    RemoveDialogAuto()
    {
        timer.setInterval(15);
        QObject::connect(&timer, &QTimer::timeout, [this]() {
            QWidget *m = QApplication::activeModalWidget();
            if (!m || m->objectName() != QLatin1String("removeConfirmDialog"))
                return;
            if (pending)
                return;
            pending = true;
            ++count;
            if (!rejectMode && checkDontAsk) {
                if (auto *cb = m->findChild<QCheckBox *>(QStringLiteral("dontAskAgainCheck")))
                    cb->setChecked(true);
            }
            QMetaObject::invokeMethod(m, rejectMode ? "reject" : "accept", Qt::QueuedConnection);
            QTimer::singleShot(80, &timer, [this]() { pending = false; });
        });
        timer.start();
    }
};

} // namespace

class TestGui : public QObject {
    Q_OBJECT

private slots:
    void engineOrderInSettings()
    {
        Settings s;
        SettingsDialog dlg(s);
        auto *list = dlg.findChild<QListWidget *>(QStringLiteral("engineList"));
        auto *up = dlg.findChild<QPushButton *>(QStringLiteral("engineUpButton"));
        QVERIFY(list && up);
        QVERIFY(!up->isEnabled()); // el primero ya esta arriba
        list->setCurrentRow(1);
        list->currentItem()->setCheckState(Qt::Checked);
        up->click();
        QCOMPARE(list->currentRow(), 0);
        const QList<EngineSetting> engines = dlg.settings().engines;
        QCOMPARE(engines.first().engine, RomanizationEngine::GoogleWeb);
        QVERIFY(engines.first().enabled);
        // Sin ninguno marcado queda MeCab.
        for (int i = 0; i < list->count(); ++i)
            list->item(i)->setCheckState(Qt::Unchecked);
        for (const EngineSetting &e : dlg.settings().engines)
            QCOMPARE(e.enabled, e.engine == RomanizationEngine::Local);
    }

    void convertCopiesSameFormat()
    {
        if (!Converter::checkFfmpeg(Converter::resolveFfmpeg()))
            QSKIP("FFmpeg no disponible");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString outRoot = QDir::cleanPath(dir.path() + QStringLiteral("/salida"));
        const Settings previous = Settings::load();
        Settings s = previous;
        s.ffmpegPath = Converter::resolveFfmpeg();
        s.convTarget = QStringLiteral("flac");
        s.convAdvanced = false;
        s.exportMode = int(Export::OutputFolder);
        s.exportFolder = outRoot;
        s.exportFolderMode = int(Export::NoFolders);
        s.exportNameMode = int(Export::OriginalName);
        s.save();

        MainWindow w;
        w.appendPaths({ copyFixture(QStringLiteral("Lemon.flac"), dir.path()),
                        copyFixture(QStringLiteral("hanani.mp3"), dir.path()) });
        QTRY_COMPARE_WITH_TIMEOUT(w.tracks().size(), 2, 10000);
        QAction *convert = findActionByPrefix(&w, QStringLiteral("Convertir formato"));
        QVERIFY(convert);

        int asked = 0;
        int reports = 0;
        QTimer autoAccept;
        autoAccept.setInterval(30);
        QObject::connect(&autoAccept, &QTimer::timeout, [&]() {
            QWidget *m = QApplication::activeModalWidget();
            if (!m)
                return;
            const QByteArray cls = m->metaObject()->className();
            if (m->objectName() == QLatin1String("sameFormatBox")) {
                ++asked;
                m->findChild<QPushButton *>(QStringLiteral("copySameButton"))->click();
            } else if (cls == "ConverterDialog" || cls == "SaveDialog") {
                QMetaObject::invokeMethod(m, "accept", Qt::QueuedConnection);
            } else if (cls == "ReportDialog") {
                ++reports;
                QMetaObject::invokeMethod(m, "accept", Qt::QueuedConnection);
            }
        });
        autoAccept.start();
        convert->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(reports >= 1, 20000);
        autoAccept.stop();
        previous.save();
        QCOMPARE(asked, 1);
        QCOMPARE(QDir(outRoot).entryList(QDir::Files, QDir::Name),
                 (QStringList{ QStringLiteral("Lemon.flac"), QStringLiteral("hanani.flac") }));
    }
    void ctrlFFocusesSearch()
    {
        MainWindow w;
        w.show();
        w.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        auto *search = w.findChild<QLineEdit *>(QStringLiteral("trackSearch"));
        QTest::keyClick(w.findChild<QTableView *>(), Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(search->hasFocus());
        w.hide();

        SettingsDialog dlg(Settings::load());
        dlg.show();
        dlg.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&dlg));
        auto *tabs = dlg.findChild<QTabWidget *>();
        for (const char *name : { "correctionsSearch", "namesSearch" }) {
            auto *field = dlg.findChild<QLineEdit *>(QString::fromLatin1(name));
            for (int i = 0; i < tabs->count(); ++i) {
                if (tabs->widget(i)->isAncestorOf(field))
                    tabs->setCurrentIndex(i);
            }
            QTest::keyClick(tabs, Qt::Key_F, Qt::ControlModifier);
            QTRY_VERIFY(field->hasFocus());
        }
        // El modificador no debe quedar pulsado para las demas pruebas.
        QTest::keyRelease(&dlg, Qt::Key_Control, Qt::NoModifier);
    }
    void duplicatesBlockSaving()
    {
        SettingsDialog dlg{ Settings() };
        dlg.setCorrections({ { QStringLiteral("カナ"), QStringLiteral("Kana") },
                             { QStringLiteral("ｶﾅ"), QStringLiteral("Other") } });
        auto *table = dlg.findChild<QTableWidget *>(QStringLiteral("correctionsTable"));
        QVERIFY(!table->item(0, 0)->toolTip().isEmpty() && !table->item(1, 0)->toolTip().isEmpty());
        int warnings = 0;
        QTimer closer;
        connect(&closer, &QTimer::timeout, &dlg, [&warnings]() {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++warnings;
                box->accept();
            }
        });
        closer.start(20);
        QMetaObject::invokeMethod(&dlg, "accept");
        QTRY_COMPARE(warnings, 1);
        QVERIFY(dlg.result() != QDialog::Accepted);
        table->item(1, 0)->setText(QStringLiteral("かな"));
        QVERIFY(table->item(0, 0)->toolTip().isEmpty() && table->item(1, 0)->toolTip().isEmpty());

        // Nombres: el mismo autor con las palabras en otro orden.
        auto *names = dlg.findChild<QListWidget *>(QStringLiteral("preferredNamesList"));
        for (const char *name : { "Suzuki Airi", "airi suzuki" }) {
            names->addItem(QString());
            names->item(names->count() - 1)->setText(QString::fromLatin1(name)); // como al escribirlo
        }
        QVERIFY(!names->item(0)->toolTip().isEmpty() && !names->item(1)->toolTip().isEmpty());
        QMetaObject::invokeMethod(&dlg, "accept");
        QTRY_COMPARE(warnings, 2);
        QVERIFY(dlg.result() != QDialog::Accepted);
    }

    void artistContextMenu()
    {
        TrackEditorWidget editor;
        Track track;
        track.original.artist = QStringLiteral("ZINGS(仁淀ユウヤ/CV.今井文也、堀江 瞬)");
        track.current.artist = QStringLiteral("ZINGS (Imai Fumiya, Horie Madoka)");
        track.preConvert.insert(static_cast<int>(Field::Artist), track.original.artist);
        editor.setTrack(&track, 0, 1);
        const int horie = static_cast<int>(track.current.artist.indexOf(QStringLiteral("Horie"))) + 2;

        std::unique_ptr<QMenu> menu(editor.artistMenu(Field::Artist, horie));
        QSignalSpy names(&editor, &TrackEditorWidget::addNameRequested);
        QSignalSpy corrections(&editor, &TrackEditorWidget::addCorrectionRequested);
        menu->findChild<QAction *>(QStringLiteral("addNameAction"))->trigger();
        menu->findChild<QAction *>(QStringLiteral("addCorrectionAction"))->trigger();
        QCOMPARE(names.takeFirst().at(0).toString(), QStringLiteral("Horie Madoka"));
        QCOMPARE(corrections.count(), 1);
        QCOMPARE(corrections.first().at(0).toString(), QStringLiteral("堀江 瞬"));
        QCOMPARE(corrections.first().at(1).toString(), QStringLiteral("Horie Madoka"));

        // Un nombre que nunca estuvo en japones no admite correccion.
        menu.reset(editor.artistMenu(Field::Artist, 1));
        QVERIFY(!menu->findChild<QAction *>(QStringLiteral("addCorrectionAction"))->isEnabled());
        QVERIFY(menu->findChild<QAction *>(QStringLiteral("addNameAction"))->isEnabled());

        // En Compositor el menu es el mismo.
        track.current.composer = QStringLiteral("米津玄師");
        track.original.composer = track.current.composer;
        editor.setTrack(&track, 0, 1);
        menu.reset(editor.artistMenu(Field::Composer, 0));
        menu->findChild<QAction *>(QStringLiteral("addCorrectionAction"))->trigger();
        QCOMPARE(corrections.last().at(0).toString(), QStringLiteral("米津玄師"));
        QCOMPARE(editor.findChild<QLineEdit *>(QStringLiteral("edit_composer"))->contextMenuPolicy(),
                 Qt::CustomContextMenu);
    }

    void letterIndexJumps()
    {
        SettingsDialog dlg{ Settings() };
        QList<QPair<QString, QString>> corrections;
        for (const char *to : { "9mm", "Airi", "Ōtsuka", "Zeta", "米津" })
            corrections.append({ QString::fromUtf8(to), QString::fromUtf8(to) });
        for (int i = 0; i < 40; ++i)
            corrections.append({ QStringLiteral("m%1").arg(i), QStringLiteral("Mi %1").arg(i) });
        dlg.setCorrections(corrections);
        auto *tabs = dlg.findChild<QTabWidget *>();
        auto *table = dlg.findChild<QTableWidget *>(QStringLiteral("correctionsTable"));
        for (int i = 0; i < tabs->count(); ++i) {
            if (tabs->widget(i)->isAncestorOf(table))
                tabs->setCurrentIndex(i);
        }
        dlg.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dlg));
        auto *index = static_cast<LetterIndex *>(dlg.findChild<QWidget *>(QStringLiteral("correctionsIndex")));
        const auto press = [index](QChar letter) {
            QTest::mouseClick(index, Qt::LeftButton, {}, index->letterRect(letter).center());
        };
        const auto current = [table]() { return table->item(table->currentRow(), 1)->text(); };
        press(QLatin1Char('Z'));
        QCOMPARE(current(), QStringLiteral("Zeta"));
        press(QLatin1Char('O')); // los acentos no cuentan
        QCOMPARE(current(), QString::fromUtf8("Ōtsuka"));
        press(QLatin1Char('#'));
        QCOMPARE(current(), QStringLiteral("9mm"));
        press(QChar(0x6F22)); // los kanjis van aparte
        QCOMPARE(current(), QString::fromUtf8("米津"));
        QCOMPARE(index->currentLetter(), QChar(0x6F22)); // marcada donde se esta
        press(QLatin1Char('B')); // no hay ninguna: no se mueve
        QCOMPARE(current(), QString::fromUtf8("米津"));
        // En Z-A el indice tambien se invierte.
        dlg.findChild<QComboBox *>(QStringLiteral("correctionsOrder"))->setCurrentIndex(1);
        QCOMPARE(index->letters().at(0), QChar(0x6F22));
        QVERIFY(index->letterRect(QLatin1Char('Z')).top() < index->letterRect(QLatin1Char('A')).top());
        press(QLatin1Char('A'));
        QCOMPARE(current(), QStringLiteral("Airi"));
        // Solo cuenta lo que deja ver el buscador.
        dlg.findChild<QLineEdit *>(QStringLiteral("correctionsSearch"))->setText(QStringLiteral("Mi "));
        table->clearSelection();
        table->setCurrentCell(-1, -1);
        press(QLatin1Char('Z'));
        QCOMPARE(table->currentRow(), -1);
    }

    void listsSortAndSearch()
    {
        SettingsDialog dlg(Settings::load());
        dlg.setCorrections({ { QStringLiteral("c"), QStringLiteral("Zeta") },
                             { QStringLiteral("a"), QStringLiteral("shōjo") },
                             { QStringLiteral("b"), QStringLiteral("abc") } });
        auto *table = dlg.findChild<QTableWidget *>(QStringLiteral("correctionsTable"));
        QVERIFY(table);
        QCOMPARE(table->item(0, 1)->text(), QStringLiteral("abc")); // A-Z por defecto
        dlg.findChild<QComboBox *>(QStringLiteral("correctionsOrder"))->setCurrentIndex(1);
        QCOMPARE(table->item(0, 1)->text(), QStringLiteral("Zeta"));
        auto *search = dlg.findChild<QLineEdit *>(QStringLiteral("correctionsSearch"));
        search->setText(QStringLiteral("SHOJO"));
        QVERIFY(table->isRowHidden(0) && !table->isRowHidden(1) && table->isRowHidden(2));
        dlg.findChild<QPushButton *>(QStringLiteral("addCorrectionButton"))->click();
        QVERIFY(search->text().isEmpty());
        QVERIFY(!table->isRowHidden(3));
        QCOMPARE(dlg.corrections().size(), 3); // la fila vacia no se guarda
    }

    void trackSearchHidesAndDeselects()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        MainWindow w;
        w.appendPaths({ copyFixture(QStringLiteral("Lemon.flac"), dir.path()),
                        copyFixture(QStringLiteral("hanani.mp3"), dir.path()) });
        QTRY_COMPARE_WITH_TIMEOUT(w.tracks().size(), 2, 10000);
        auto *table = w.findChild<QTableView *>();
        auto *search = w.findChild<QLineEdit *>(QStringLiteral("trackSearch"));
        QVERIFY(search);
        table->selectAll();
        search->setText(QStringLiteral("lemon"));
        int visible = 0;
        for (int row = 0; row < 2; ++row)
            visible += table->isRowHidden(row) ? 0 : 1;
        QCOMPARE(visible, 1);
        QCOMPARE(table->selectionModel()->selectedRows().size(), 1);
        search->clear();
        QVERIFY(!table->isRowHidden(0) && !table->isRowHidden(1));
    }
    void saveAsksAboutUnchangedTracks()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString outRoot = QDir::cleanPath(dir.path() + QStringLiteral("/salida"));
        Settings s = Settings::load();
        const Settings previous = s;
        s.exportMode = int(Export::OutputFolder);
        s.exportFolder = outRoot;
        s.exportFolderMode = int(Export::NoFolders);
        s.exportNameMode = int(Export::OriginalName);
        s.save();

        MainWindow w;
        w.appendPaths({ copyFixture(QStringLiteral("Lemon.flac"), dir.path()),
                        copyFixture(QStringLiteral("hanani.mp3"), dir.path()) });
        QTRY_COMPARE_WITH_TIMEOUT(w.tracks().size(), 2, 10000);
        QAction *save = findActionByPrefix(&w, QStringLiteral("Guardar como nuevos archivos"));
        QAction *convert = findActionByPrefix(&w, QStringLiteral("Convertir a romaji"));
        QVERIFY(save && convert);
        // Solo se modifica una pista.
        QTableView *table = w.findChild<QTableView *>();
        table->selectionModel()->setCurrentIndex(table->model()->index(0, 0),
                                                 QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        auto *title = w.findChild<TrackEditorWidget *>()->findChild<QLineEdit *>();
        QVERIFY(title);
        title->setFocus();
        title->selectAll();
        QTest::keyClicks(title, QStringLiteral("Editado"));
        QTest::keyClick(title, Qt::Key_Return);
        QTRY_VERIFY(w.tracks().at(0).isModified() != w.tracks().at(1).isModified());

        QString button = QStringLiteral("saveAllButton");
        int asked = 0;
        int reports = 0;
        QTimer autoAccept;
        autoAccept.setInterval(30);
        QObject::connect(&autoAccept, &QTimer::timeout, [&]() {
            QWidget *m = QApplication::activeModalWidget();
            if (!m)
                return;
            if (m->objectName() == QLatin1String("unchangedTracksBox")) {
                ++asked;
                m->findChild<QPushButton *>(button)->click();
            } else if (QByteArray(m->metaObject()->className()) == "SaveDialog") {
                QMetaObject::invokeMethod(m, "accept", Qt::QueuedConnection);
            } else if (QByteArray(m->metaObject()->className()) == "ReportDialog") {
                ++reports;
                QMetaObject::invokeMethod(m, "accept", Qt::QueuedConnection);
            }
        });
        autoAccept.start();
        save->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(reports >= 1, 15000);
        QCOMPARE(asked, 1);
        QCOMPARE(QDir(outRoot).entryList(QDir::Files).size(), 2);
        autoAccept.stop();
        previous.save();
    }
    void progressShowsCount()
    {
        QProgressDialog dialog(QStringLiteral("x"), QStringLiteral("Cancelar"), 0, 10);
        showCountInProgress(dialog);
        dialog.setValue(1);
        QCOMPARE(dialog.findChild<QProgressBar *>()->text(), QStringLiteral("1/10"));
    }
    void googleWebNeedsUrlAndUserAgent()
    {
        const Settings previous = Settings::load();
        Settings s;
        s.engines = SettingsDialog(Settings()).settings().engines;
        for (EngineSetting &e : s.engines)
            e.enabled = e.engine == RomanizationEngine::GoogleWeb;
        SettingsDialog dlg(s);
        int warnings = 0;
        QTimer closer;
        connect(&closer, &QTimer::timeout, &dlg, [&warnings]() {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++warnings;
                box->accept();
            }
        });
        closer.start(20);
        QMetaObject::invokeMethod(&dlg, "accept");
        QTRY_COMPARE(warnings, 1);
        QVERIFY(dlg.result() != QDialog::Accepted);
        dlg.findChild<QLineEdit *>(QStringLiteral("googleWebUrlEdit"))->setText(QStringLiteral("https://translate.google.com"));
        dlg.findChild<QLineEdit *>(QStringLiteral("googleUserAgentEdit"))->setText(QStringLiteral("Agente/1.0"));
        QMetaObject::invokeMethod(&dlg, "accept");
        QCOMPARE(dlg.result(), static_cast<int>(QDialog::Accepted));
        QCOMPARE(warnings, 1);
        previous.save();
    }

    void settingsFileKeepsEngines()
    {
        const Settings previous = Settings::load();
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Settings s;
        s.engines = { { RomanizationEngine::GoogleWeb, true }, { RomanizationEngine::Local, true } };
        s.engines = SettingsDialog(s).settings().engines; // completa con los desactivados
        s.googleWebUrl = QStringLiteral("https://translate.google.es");
        s.googleUserAgent = QStringLiteral("Agente/1.0");

        // Archivo exportado desde Ajustes e importado en otros Ajustes.
        const QString path = dir.filePath(QStringLiteral("config.json"));
        QString err;
        QVERIFY2(SettingsDialog(s).exportSettingsFile(path, &err), qPrintable(err));
        SettingsDialog target{ Settings() };
        QVERIFY2(target.importSettingsFile(path, &err), qPrintable(err));
        const Settings imported = target.settings();
        QVERIFY(imported.engines == s.engines);
        QCOMPARE(imported.googleWebUrl, s.googleWebUrl);
        QCOMPARE(imported.googleUserAgent, s.googleUserAgent);

        // Sigue igual al guardar y volver a abrir la aplicacion.
        imported.save();
        QVERIFY(Settings::load().engines == s.engines);

        // Archivo de la 1.8: un unico motor en «google.engine».
        const QString old = dir.filePath(QStringLiteral("v18.json"));
        QFile file(old);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"app":"MetaMusicEditor","kind":"settings","format":1,)"
                   R"("settings":{"google":{"engine":1,"webUrl":"","userAgent":""}}})");
        file.close();
        QVERIFY2(target.importSettingsFile(old, &err), qPrintable(err));
        for (const EngineSetting &e : target.settings().engines)
            QCOMPARE(e.enabled, e.engine == RomanizationEngine::GoogleWeb);
        previous.save();
    }

    void preferredNamesFiles()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Settings s;
        s.preferredNames = { QStringLiteral("Suzuki Airi"), QStringLiteral("米津玄師"), QStringLiteral("A \"B\", C") };
        SettingsDialog source(s);
        for (const char *file : { "n.json", "n.csv" }) {
            const QString path = dir.filePath(QString::fromLatin1(file));
            QString err;
            QVERIFY2(source.exportNamesFile(path, &err), qPrintable(err));
            Settings other;
            other.preferredNames = { QStringLiteral("Airi Suzuki"), QStringLiteral("Lisa") };
            SettingsDialog target(other);
            // Anadir: el autor que ya estaba conserva su forma.
            QVERIFY2(target.importNamesFile(path, false, &err), qPrintable(err));
            QCOMPARE(target.settings().preferredNames,
                     (QStringList{ QStringLiteral("A \"B\", C"), QStringLiteral("Airi Suzuki"),
                                   QStringLiteral("Lisa"), QStringLiteral("米津玄師") }));
            QVERIFY2(target.importNamesFile(path, true, &err), qPrintable(err));
            QCOMPARE(target.settings().preferredNames, source.settings().preferredNames);
        }
        QFile bad(dir.filePath(QStringLiteral("mal.json")));
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("{}");
        bad.close();
        QVERIFY(!source.importNamesFile(bad.fileName(), true));
        QCOMPARE(source.settings().preferredNames.size(), s.preferredNames.size());
    }
    void normalizeDialog()
    {
        const QList<ArtistNormalizer::Group> groups = ArtistNormalizer::analyze(
            { QStringLiteral("Suzuki Airi"), QStringLiteral("Suzuki Airi"), QStringLiteral("Airi Suzuki"),
              QStringLiteral("Yui"), QStringLiteral("Yuui") }, {});
        NormalizeDialog dlg(groups);
        auto *table = dlg.findChild<QTableWidget *>(QStringLiteral("normalizeTable"));
        QCOMPARE(table->rowCount(), 2);
        // El empate empieza sin marcar.
        QCOMPARE(table->item(1, 0)->checkState(), Qt::Unchecked);
        QCOMPARE(dlg.replacements().size(), 1);
        QCOMPARE(dlg.replacements().value(QStringLiteral("Airi Suzuki")), QStringLiteral("Suzuki Airi"));
        // Elegir en una fila sin marcar la marca.
        static_cast<QComboBox *>(table->cellWidget(1, 1))->setCurrentText(QStringLiteral("Yuui"));
        QCOMPARE(dlg.replacements().value(QStringLiteral("Yui")), QStringLiteral("Yuui"));
        QCOMPARE(dlg.chosenNames().size(), 2);
    }
    void initTestCase();
    void navigationAndDelete();
    void removeConfirmPreference();
    void appearanceAndTheme();
    void backupImportExport();
    void converterValidation();
    void convertFlow();
    void saveTwice();
    void compactEditorPanel();
    void sortColumnsAndClickCover();
    void interfaceLanguage();
    void translationFiles();
    void listCoversFollowTheView();
    void emptyCoverOutline();
    void repeatedUseKeepsObjectCount();
    void deleteKeyInSettingsLists();
    void trackLetterIndex();
    void qtTextsInSpanish();
    void restoreFieldsAndAbout();
    void projectSaveLoadAndRecovery();
    void lazyCoverInEditor();
    void largeListPerformance();
    void backgroundImport();
    void cleanupTestCase();
};

void TestGui::initTestCase()
{
    // Ajustes propios: nunca los de quien ejecuta las pruebas.
    static QTemporaryDir config;
    QVERIFY(config.isValid());
    AppPaths::setConfigDirOverride(config.path());
    // Ajustes por defecto para que el dialogo de guardado use sufijo y renombrado.
    QFile::remove(AppPaths::settingsFile());
    QFile::remove(AppPaths::recoveryFile());
    QVERIFY2(QFileInfo::exists(audioFixture(QStringLiteral("Lemon.flac"))), "faltan los audios de prueba");
}

void TestGui::cleanupTestCase()
{
    QFile::remove(AppPaths::recoveryFile());
}

void TestGui::navigationAndDelete()
{
    {
        Settings s = Settings::load();
        s.confirmRemoveFromList = true;
        s.save();
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QStringList files;
    for (const QString &name : { QStringLiteral("yoru_ni_kakeru.mp3"), QStringLiteral("Lemon.flac"),
                                 QStringLiteral("hanani.mp3") }) {
        const QString f = copyFixture(name, dir.path());
        QVERIFY(!f.isEmpty());
        files << f;
    }

    MainWindow w;
    w.resize(1280, 780);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.appendPaths(files);

    auto *table = w.findChild<QTableView *>();
    QVERIFY(table);
    QAbstractItemModel *model = table->model();
    QCOMPARE(model->rowCount(), 3);

    const auto currentRow = [table]() { return table->selectionModel()->currentIndex().row(); };
    QCOMPARE(currentRow(), 0);

    // Guardar esta disponible aunque no haya cambios pendientes.
    QAction *save = findActionByPrefix(&w, QStringLiteral("Guardar como nuevos archivos"));
    QVERIFY(save);
    QVERIFY(save->isEnabled());
    QVERIFY(!save->text().contains(QLatin1Char('(')));

    table->setFocus();
    QCoreApplication::processEvents();

    // Ctrl+Tab: siguiente (con salto circular).
    QTest::keyClick(table, Qt::Key_Tab, Qt::ControlModifier);
    QCOMPARE(currentRow(), 1);
    QTest::keyClick(table, Qt::Key_Tab, Qt::ControlModifier);
    QCOMPARE(currentRow(), 2);
    QTest::keyClick(table, Qt::Key_Tab, Qt::ControlModifier);
    QCOMPARE(currentRow(), 0);

    // Shift+Tab: anterior (con salto circular). Llega como Key_Backtab.
    QTest::keyClick(table, Qt::Key_Backtab, Qt::ShiftModifier);
    QCOMPARE(currentRow(), 2);
    QTest::keyClick(table, Qt::Key_Backtab, Qt::ShiftModifier);
    QCOMPARE(currentRow(), 1);

    // Ctrl+PgDown / Ctrl+PgUp como atajos equivalentes.
    QTest::keyClick(table, Qt::Key_PageDown, Qt::ControlModifier);
    QCOMPARE(currentRow(), 2);
    QTest::keyClick(table, Qt::Key_PageUp, Qt::ControlModifier);
    QCOMPARE(currentRow(), 1);

    // Ctrl+Tab tambien funciona con el foco dentro de un campo del editor.
    auto *titleEdit = w.findChild<QLineEdit *>(QStringLiteral("edit_title"));
    QVERIFY(titleEdit);
    titleEdit->setFocus();
    QCoreApplication::processEvents();
    QTest::keyClick(titleEdit, Qt::Key_Tab, Qt::ControlModifier);
    QCOMPARE(currentRow(), 2);
    QTest::keyClick(titleEdit, Qt::Key_Backtab, Qt::ShiftModifier);
    QCOMPARE(currentRow(), 1);
    QTest::keyClick(titleEdit, Qt::Key_Tab, Qt::ControlModifier);
    QCOMPARE(currentRow(), 2);

    // Suprimir mientras se escribe en el editor NO quita la pista de la lista
    // (el cursor se coloca al final para no modificar el texto y que la pista
    // siga sin cambios pendientes).
    QTest::keyClick(titleEdit, Qt::Key_End);
    QTest::keyClick(titleEdit, Qt::Key_Delete);
    QCOMPARE(model->rowCount(), 3);

    // Suprimir en la tabla pide confirmacion y quita la pista seleccionada
    // (fila 2, hanani.mp3).
    RemoveDialogAuto remover;
    table->setFocus();
    QCoreApplication::processEvents();
    QTest::keyClick(table, Qt::Key_Delete);
    QCOMPARE(remover.count, 1);
    QCOMPARE(model->rowCount(), 2);
    QVERIFY2(QFileInfo::exists(files.at(2)), "Suprimir no debe borrar el archivo del disco");
    // Se selecciona la nueva ultima pista (indice 1).
    QCOMPARE(currentRow(), 1);

    // Seleccion multiple + Suprimir: se quitan las dos tras confirmar y el
    // dialogo indica cuantas pistas se van a quitar.
    table->selectionModel()->select(model->index(0, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
    QCOMPARE(table->selectionModel()->selectedRows().size(), 2);
    QTest::keyClick(table, Qt::Key_Delete);
    QCOMPARE(remover.count, 2);
    QCOMPARE(model->rowCount(), 0);
    QVERIFY(QFileInfo::exists(files.at(0)));
    QVERIFY(QFileInfo::exists(files.at(1)));
    QVERIFY(!save->isEnabled()); // sin pistas no hay nada que guardar
}

void TestGui::removeConfirmPreference()
{
    {
        Settings s = Settings::load();
        s.confirmRemoveFromList = true;
        s.save();
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString f1 = copyFixture(QStringLiteral("yoru_ni_kakeru.mp3"), dir.path());
    QVERIFY(!f1.isEmpty());

    // Cancelar: la pista sigue en la lista.
    {
        MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.appendPaths({ f1 });
        auto *table = w.findChild<QTableView *>();
        QVERIFY(table);
        RemoveDialogAuto remover;
        remover.rejectMode = true;
        table->setFocus();
        QCoreApplication::processEvents();
        QTest::keyClick(table, Qt::Key_Delete);
        QCOMPARE(remover.count, 1);
        QCOMPARE(table->model()->rowCount(), 1);
        QVERIFY(Settings::load().confirmRemoveFromList);
    }

    // Aceptar marcando "No volver a preguntar": se quita y se guarda la preferencia.
    {
        MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.appendPaths({ f1, copyFixture(QStringLiteral("hanani.mp3"), dir.path()) });
        auto *table = w.findChild<QTableView *>();
        QVERIFY(table);
        RemoveDialogAuto remover;
        remover.checkDontAsk = true;
        table->setFocus();
        QCoreApplication::processEvents();
        QTest::keyClick(table, Qt::Key_Delete);
        QCOMPARE(remover.count, 1);
        QCOMPARE(table->model()->rowCount(), 1);
        QVERIFY(!Settings::load().confirmRemoveFromList);

        // Segunda vez: ya no pregunta.
        QTest::keyClick(table, Qt::Key_Delete);
        QCOMPARE(remover.count, 1);
        QCOMPARE(table->model()->rowCount(), 0);
        QVERIFY(!Settings::load().confirmRemoveFromList);
    }

    // Reactivar desde Ajustes > General.
    {
        SettingsDialog dlg(Settings::load());
        auto *check = dlg.findChild<QCheckBox *>(QStringLiteral("confirmRemoveCheck"));
        QVERIFY(check);
        QVERIFY(!check->isChecked());
        check->setChecked(true);
        QVERIFY(dlg.settings().confirmRemoveFromList);
        Settings s = Settings::load();
        s.confirmRemoveFromList = true;
        s.save();
    }
    {
        MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.appendPaths({ copyFixture(QStringLiteral("yoru_ni_kakeru.mp3"), dir.path()) });
        auto *table = w.findChild<QTableView *>();
        QVERIFY(table);
        RemoveDialogAuto remover;
        table->setFocus();
        QCoreApplication::processEvents();
        QTest::keyClick(table, Qt::Key_Delete);
        QCOMPARE(remover.count, 1);
        QCOMPARE(table->model()->rowCount(), 0);
        QVERIFY(Settings::load().confirmRemoveFromList);
    }
}

void TestGui::appearanceAndTheme()
{
    UiTheme::install();
    UiTheme::applyAppearance(100, 100);

    // Tipografia por defecto del sistema (nunca una fuente fija impuesta).
    QCOMPARE(UiTheme::primaryFontFamily(), UiTheme::systemFontFamily());
    QCOMPARE(UiTheme::baseFont().families().value(0), UiTheme::systemFontFamily());
    QVERIFY(!UiTheme::systemFontFamily().isEmpty());

    // Color de acento azul para seleccion y controles.
    const QColor accent(0x25, 0x63, 0xEB);
    QCOMPARE(UiTheme::accentColor(), accent);
    QCOMPARE(QApplication::palette().color(QPalette::Active, QPalette::Highlight), accent);
    QCOMPARE(QApplication::palette().color(QPalette::Inactive, QPalette::Highlight), accent);
    QCOMPARE(QApplication::palette().color(QPalette::Active, QPalette::HighlightedText), QColor(Qt::white));

    {
        Settings s = Settings::load();
        s.fontScale = 100;
        s.iconScale = 100;
        s.confirmRemoveFromList = true;
        s.omitReview = false;
        s.fontScale = 100;
        s.save();
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString f1 = copyFixture(QStringLiteral("yoru_ni_kakeru.mp3"), dir.path());
    const QString f2 = copyFixture(QStringLiteral("hanani.mp3"), dir.path());
    QVERIFY(!f1.isEmpty() && !f2.isEmpty());

    MainWindow w;
    w.resize(1280, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.appendPaths({ f1, f2 });

    auto *table = w.findChild<QTableView *>();
    auto *comment = w.findChild<QPlainTextEdit *>(QStringLiteral("commentEdit"));
    auto *lyrics = w.findChild<QPlainTextEdit *>(QStringLiteral("lyricsEdit"));
    auto *cover = w.findChild<QLabel *>(QStringLiteral("coverPreview"));
    auto *helpBtn = w.findChild<QToolButton *>(QStringLiteral("editorHelpButton"));
    QVERIFY(table && comment && lyrics && cover && helpBtn);
    QCoreApplication::processEvents();

    // Portada en la cabecera (180 px al 100 % de la escala de iconos).
    QCOMPARE(cover->size(), QSize(180, 180));
    // Comentario y letra ocupan exactamente el mismo ancho, en su pestaña.
    auto *tabs = w.findChild<QTabWidget *>(QStringLiteral("editorTabs"));
    QVERIFY(tabs);
    tabs->setCurrentIndex(1);
    QCoreApplication::processEvents();
    QCOMPARE(comment->width(), lyrics->width());
    QVERIFY2(comment->width() > 250, qPrintable(QString::number(comment->width())));

    // Ayudas de formato y estructura de los textos, como descripciones emergentes.
    QVERIFY2(lyrics->toolTip().contains(QStringLiteral("UTF-8")), qPrintable(lyrics->toolTip()));
    QVERIFY(lyrics->toolTip().contains(QStringLiteral("una línea por verso")));
    QVERIFY(lyrics->toolTip().contains(QStringLiteral("USLT")));
    QVERIFY(lyrics->toolTip().contains(QStringLiteral("LYRICS")));
    QVERIFY(lyrics->toolTip().contains(QStringLiteral("©lyr")));
    QVERIFY(lyrics->placeholderText().contains(QStringLiteral("UTF-8")));
    QVERIFY(comment->placeholderText().contains(QStringLiteral("Unicode")));
    QVERIFY(cover->toolTip().contains(QStringLiteral("JPG")) && cover->toolTip().contains(QStringLiteral("20 MB")));
    QVERIFY(helpBtn->toolTip().contains(QStringLiteral("Formatos")));

    // Cursor de mano en botones, checkbox y botones de icono; no en campos de texto.
    // La portada se edita con el lapiz de su esquina.
    auto *coverEdit = w.findChild<QToolButton *>(QStringLiteral("coverEdit"));
    QVERIFY(coverEdit && coverEdit->menu());
    QCOMPARE(coverEdit->cursor().shape(), Qt::PointingHandCursor);
    QCOMPARE(coverEdit->menu()->actions().size(), 3);
    QCOMPARE(helpBtn->cursor().shape(), Qt::PointingHandCursor);
    // «Omitir revisión» vive en el menú del botón de romaji y en Archivo.
    QAction *omit = findActionByName(&w, QStringLiteral("actionOmitReview"));
    QVERIFY(omit && omit->isCheckable());
    auto *convertBtn = w.findChild<QToolButton *>(QStringLiteral("convertButton"));
    QVERIFY(convertBtn);
    QCOMPARE(convertBtn->cursor().shape(), Qt::PointingHandCursor);
    auto *titleEdit = w.findChild<QLineEdit *>(QStringLiteral("edit_title"));
    QVERIFY(titleEdit);
    QVERIFY(titleEdit->cursor().shape() != Qt::PointingHandCursor);
    // El boton de limpiar del campo (la «x» de eliminar el texto) usa mano,
    // y la recupera aunque el boton interno la devuelva a flecha al entrar.
    auto *clearButton = titleEdit->findChild<QAbstractButton *>();
    QVERIFY2(clearButton, "no se encontró el botón de limpiar del campo");
    QCOMPARE(clearButton->cursor().shape(), Qt::PointingHandCursor);
    clearButton->setCursor(Qt::ArrowCursor);
    {
        QEnterEvent enterEvent(QPointF(2, 2), QPointF(2, 2), QPointF(2, 2));
        QCoreApplication::sendEvent(clearButton, &enterEvent);
    }
    QCOMPARE(clearButton->cursor().shape(), Qt::PointingHandCursor);
    clearButton->setCursor(Qt::ArrowCursor);
    {
        QEvent enabledEvent(QEvent::EnabledChange);
        QCoreApplication::sendEvent(clearButton, &enabledEvent);
    }
    QCOMPARE(clearButton->cursor().shape(), Qt::PointingHandCursor);
    // El campo de texto sigue con cursor de escritura, no de mano.
    QVERIFY(titleEdit->cursor().shape() != Qt::PointingHandCursor);

    // Icono de deshacer dibujado (no un glifo diminuto) y escalable.
    auto *revertBtn = w.findChild<QToolButton *>(QStringLiteral("revertButton"));
    QVERIFY(revertBtn);
    QVERIFY(!revertBtn->icon().isNull());
    QCOMPARE(revertBtn->toolButtonStyle(), Qt::ToolButtonIconOnly);
    QVERIFY(revertBtn->text().isEmpty());
    QVERIFY(revertBtn->toolTip().contains(QStringLiteral("Restaurar")));
    QCOMPARE(revertBtn->cursor().shape(), Qt::PointingHandCursor);
    const int defaultIconWidth = revertBtn->iconSize().width();
    QVERIFY2(defaultIconWidth >= 12, qPrintable(QString::number(defaultIconWidth)));

    // Paleta azul en la tabla y en los checkbox.
    QCOMPARE(QApplication::palette().color(QPalette::Highlight), accent);
    QCOMPARE(QApplication::palette().color(QPalette::Highlight), accent);

    // --- Atajos y escala de fuente ---
    QAction *fontUp = findActionByName(&w, QStringLiteral("actionFontIncrease"));
    QAction *fontDown = findActionByName(&w, QStringLiteral("actionFontDecrease"));
    QAction *fontReset = findActionByName(&w, QStringLiteral("actionFontReset"));
    QAction *iconUp = findActionByName(&w, QStringLiteral("actionIconIncrease"));
    QAction *iconDown = findActionByName(&w, QStringLiteral("actionIconDecrease"));
    QAction *iconReset = findActionByName(&w, QStringLiteral("actionIconReset"));
    QVERIFY(fontUp && fontDown && fontReset && iconUp && iconDown && iconReset);

    const qreal basePoint = QApplication::font().pointSizeF();
    table->setFocus();
    QCoreApplication::processEvents();

    QTest::keyClick(table, Qt::Key_Equal, Qt::ControlModifier); // Ctrl + +
    QCOMPARE(UiTheme::fontScale(), 110);
    QVERIFY(QApplication::font().pointSizeF() > basePoint);
    QCOMPARE(Settings::load().fontScale, 110);
    QVERIFY(w.findChild<QPlainTextEdit *>(QStringLiteral("commentEdit"))->height() > 54);

    QTest::keyClick(table, Qt::Key_Minus, Qt::ControlModifier); // Ctrl + -
    QCOMPARE(UiTheme::fontScale(), 100);
    QCOMPARE(QApplication::font().pointSizeF(), basePoint);

    // --- Atajos y escala de iconos (con Shift) ---
    QTest::keyClick(table, Qt::Key_Equal, Qt::ControlModifier | Qt::ShiftModifier); // Ctrl+Shift + +
    QCOMPARE(UiTheme::iconScale(), 110);
    QCOMPARE(cover->size(), QSize(198, 198));
    QCOMPARE(Settings::load().iconScale, 110);
    QVERIFY2(revertBtn->iconSize().width() > defaultIconWidth,
             qPrintable(QStringLiteral("%1 vs %2").arg(revertBtn->iconSize().width()).arg(defaultIconWidth)));

    QTest::keyClick(table, Qt::Key_Minus, Qt::ControlModifier | Qt::ShiftModifier); // Ctrl+Shift + -
    QCOMPARE(UiTheme::iconScale(), 100);
    QCOMPARE(cover->size(), QSize(180, 180));
    QCOMPARE(revertBtn->iconSize().width(), defaultIconWidth);

    // Restablecer con Ctrl+0 y Ctrl+Shift+0.
    fontUp->trigger();
    fontUp->trigger();
    QCOMPARE(UiTheme::fontScale(), 120);
    QTest::keyClick(table, Qt::Key_0, Qt::ControlModifier);
    QCOMPARE(UiTheme::fontScale(), 100);
    iconUp->trigger();
    QCOMPARE(UiTheme::iconScale(), 110);
    QTest::keyClick(table, Qt::Key_0, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(UiTheme::iconScale(), 100);

    // Limites 80..180 y 80..160.
    for (int i = 0; i < 20; ++i)
        fontUp->trigger();
    QCOMPARE(UiTheme::fontScale(), 180);
    QCOMPARE(Settings::load().fontScale, 180);
    for (int i = 0; i < 30; ++i)
        fontDown->trigger();
    QCOMPARE(UiTheme::fontScale(), 80);
    iconReset->trigger();
    for (int i = 0; i < 20; ++i)
        iconUp->trigger();
    QCOMPARE(UiTheme::iconScale(), 160);
    for (int i = 0; i < 30; ++i)
        iconDown->trigger();
    QCOMPARE(UiTheme::iconScale(), 80);
    QCOMPARE(cover->size(), QSize(150, 150));

    fontReset->trigger();
    iconReset->trigger();
    QCOMPARE(UiTheme::fontScale(), 100);
    QCOMPARE(UiTheme::iconScale(), 100);
    QCOMPARE(Settings::load().fontScale, 100);
    QCOMPARE(Settings::load().iconScale, 100);
    QCOMPARE(revertBtn->iconSize().width(), defaultIconWidth);

    // Boton "Añadir" de Correcciones con fondo azul (boton principal).
    SettingsDialog dlg(Settings::load());
    auto *addBtn = dlg.findChild<QPushButton *>(QStringLiteral("addCorrectionButton"));
    QVERIFY(addBtn);
    QVERIFY(addBtn->property("accent").toBool());
    auto *confirmCheck = dlg.findChild<QCheckBox *>(QStringLiteral("confirmRemoveCheck"));
    QVERIFY(confirmCheck && confirmCheck->isChecked());
    auto *fontValue = dlg.findChild<QLabel *>(QStringLiteral("fontScaleValue"));
    QVERIFY(fontValue);
    dlg.findChild<QPushButton *>(QStringLiteral("fontIncrease"))->click();
    QCOMPARE(fontValue->text(), QStringLiteral("110 %"));
    dlg.findChild<QPushButton *>(QStringLiteral("fontDecrease"))->click();
    dlg.findChild<QPushButton *>(QStringLiteral("fontDecrease"))->click();
    QCOMPARE(fontValue->text(), QStringLiteral("90 %"));
    dlg.findChild<QPushButton *>(QStringLiteral("fontReset"))->click();
    QCOMPARE(fontValue->text(), QStringLiteral("100 %"));
    QCOMPARE(dlg.settings().fontScale, 100);
}

void TestGui::backupImportExport()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    Settings base;
    base.style = RomanizationStyle::Kunrei;
    base.capitalization = Capitalization::EachWord;
    base.omitReview = true;
    base.dictDir = QString();
    base.fontScale = 130;
    base.iconScale = 120;
    base.confirmRemoveFromList = false;
    for (Field f : Fields::kConvertible)
        base.setConvertField(f, f != Field::Title);
    base.exportMode = Export::NextToOriginal;
    base.exportFolderMode = Export::CustomFolders;
    base.exportFolderTemplate = QStringLiteral("{artist}/{year}");
    base.exportNameMode = Export::CustomName;
    base.exportNameTemplate = QStringLiteral("{title}");
    base.exportSuffix = QStringLiteral(" [conv]");
    base.collision = 1;
    base.mbContact = QStringLiteral("https://example.org/mb");
    base.mbAutoApply = false;
    base.mbDownloadCover = false;
    base.mbWriteIds = false;
    base.ffmpegPath = QString();
    base.convTarget = QStringLiteral("opus");
    base.convProfile = 2;
    base.convAdvanced = true;

    SettingsDialog dlg(base);
    auto *fontValue = dlg.findChild<QLabel *>(QStringLiteral("fontScaleValue"));
    auto *iconValue = dlg.findChild<QLabel *>(QStringLiteral("iconScaleValue"));
    auto *confirm = dlg.findChild<QCheckBox *>(QStringLiteral("confirmRemoveCheck"));
    auto *style = dlg.findChild<QComboBox *>(QStringLiteral("romanStyleCombo"));
    auto *cap = dlg.findChild<QComboBox *>(QStringLiteral("capitalizationCombo"));
    auto *titleCheck = dlg.findChild<QCheckBox *>(QStringLiteral("convertField_title"));
    auto *artistCheck = dlg.findChild<QCheckBox *>(QStringLiteral("convertField_artist"));
    auto *mbContact = dlg.findChild<QLineEdit *>(QStringLiteral("mbContactEdit"));
    auto *mbAuto = dlg.findChild<QCheckBox *>(QStringLiteral("mbAutoApplyCheck"));
    QVERIFY(fontValue && iconValue && confirm && style && cap && titleCheck && artistCheck && mbContact && mbAuto);
    for (const char *name : { "exportSettingsButton", "importSettingsButton",
                              "exportCorrectionsButton", "importCorrectionsButton",
                              "ffmpegPathEdit", "ffmpegBrowseButton", "ffmpegAutoButton",
                              "fontDecrease", "fontIncrease", "fontReset",
                              "iconDecrease", "iconIncrease", "iconReset" }) {
        QVERIFY2(dlg.findChild<QWidget *>(QString::fromLatin1(name)) != nullptr, name);
    }

    // La interfaz refleja la configuracion inicial.
    QCOMPARE(fontValue->text(), QStringLiteral("130 %"));
    QCOMPARE(iconValue->text(), QStringLiteral("120 %"));
    QVERIFY(!confirm->isChecked());
    QCOMPARE(style->currentIndex(), 2);
    QCOMPARE(cap->currentIndex(), 1);
    QVERIFY(!titleCheck->isChecked());
    QVERIFY(artistCheck->isChecked());
    QCOMPARE(mbContact->text(), QStringLiteral("https://example.org/mb"));
    QVERIFY(!mbAuto->isChecked());

    // Cambios en la interfaz y exportacion de la configuracion.
    dlg.findChild<QPushButton *>(QStringLiteral("fontDecrease"))->click();
    QCOMPARE(fontValue->text(), QStringLiteral("120 %"));
    dlg.findChild<QPushButton *>(QStringLiteral("iconIncrease"))->click();
    QCOMPARE(iconValue->text(), QStringLiteral("130 %"));
    confirm->setChecked(true);
    style->setCurrentIndex(0);
    cap->setCurrentIndex(2);
    titleCheck->setChecked(true);
    artistCheck->setChecked(false);
    mbAuto->setChecked(true);
    QCOMPARE(dlg.settings().fontScale, 120);
    QCOMPARE(dlg.settings().iconScale, 130);
    QVERIFY(dlg.settings().confirmRemoveFromList);
    QCOMPARE(static_cast<int>(dlg.settings().style), static_cast<int>(RomanizationStyle::HepburnAscii));
    QCOMPARE(static_cast<int>(dlg.settings().capitalization), static_cast<int>(Capitalization::None));
    QVERIFY(dlg.settings().convertField(Field::Title));
    QVERIFY(!dlg.settings().convertField(Field::Artist));

    const QString cfg = dir.path() + QStringLiteral("/config.json");
    QString err;
    QVERIFY2(dlg.exportSettingsFile(cfg, &err), qPrintable(err));
    QVERIFY(QFileInfo::exists(cfg));
    const QJsonObject exported = ConfigTransfer::settingsDocument(dlg.settings());

    // Importar en un dialogo nuevo: se aplican todos los valores y la interfaz.
    const Settings defaultSettings;
    SettingsDialog dlg2(defaultSettings);
    QVERIFY2(dlg2.importSettingsFile(cfg, &err), qPrintable(err));
    QCOMPARE(dlg2.findChild<QLabel *>(QStringLiteral("fontScaleValue"))->text(), QStringLiteral("120 %"));
    QCOMPARE(dlg2.findChild<QLabel *>(QStringLiteral("iconScaleValue"))->text(), QStringLiteral("130 %"));
    QVERIFY(dlg2.findChild<QCheckBox *>(QStringLiteral("confirmRemoveCheck"))->isChecked());
    QCOMPARE(dlg2.findChild<QComboBox *>(QStringLiteral("romanStyleCombo"))->currentIndex(), 0);
    QCOMPARE(dlg2.findChild<QComboBox *>(QStringLiteral("capitalizationCombo"))->currentIndex(), 2);
    QVERIFY(dlg2.findChild<QCheckBox *>(QStringLiteral("convertField_title"))->isChecked());
    QVERIFY(!dlg2.findChild<QCheckBox *>(QStringLiteral("convertField_artist"))->isChecked());
    QCOMPARE(dlg2.findChild<QLineEdit *>(QStringLiteral("mbContactEdit"))->text(),
             QStringLiteral("https://example.org/mb"));
    QVERIFY(dlg2.findChild<QCheckBox *>(QStringLiteral("mbAutoApplyCheck"))->isChecked());
    QVERIFY(!dlg2.settings().mbDownloadCover);
    QVERIFY(!dlg2.settings().mbWriteIds);
    QCOMPARE(dlg2.settings().convTarget, QStringLiteral("opus"));
    QCOMPARE(dlg2.settings().convProfile, 2);
    QVERIFY(dlg2.settings().convAdvanced);
    QCOMPARE(dlg2.settings().exportNameMode, int(Export::CustomName));
    QVERIFY(dlg2.settings().omitReview);
    QCOMPARE(QJsonDocument(ConfigTransfer::settingsDocument(dlg2.settings())).toJson(QJsonDocument::Compact),
             QJsonDocument(exported).toJson(QJsonDocument::Compact));

    // Exportar/importar correcciones (JSON y CSV) con reemplazar y anadir.
    using List = QList<QPair<QString, QString>>;
    const List corr = {
        { QStringLiteral("米津玄師"), QStringLiteral("Kenshi Yonezu") },
        { QStringLiteral("東京, 日本"), QStringLiteral("Tokyo, \"Japan\"") },
    };
    dlg2.setCorrections(corr);
    QVERIFY(dlg2.corrections() == corr);
    const QString corrJson = dir.path() + QStringLiteral("/corr.json");
    const QString corrCsv = dir.path() + QStringLiteral("/corr.csv");
    QVERIFY2(dlg2.exportCorrectionsFile(corrJson, &err), qPrintable(err));
    QVERIFY2(dlg2.exportCorrectionsFile(corrCsv, &err), qPrintable(err));
    QVERIFY(readAll(corrCsv).startsWith("\xEF\xBB\xBF"));

    dlg2.setCorrections({ { QStringLiteral("X"), QStringLiteral("x") } });
    QVERIFY2(dlg2.importCorrectionsFile(corrJson, true, &err), qPrintable(err));
    QVERIFY(dlg2.corrections() == corr);
    auto *status = dlg2.findChild<QLabel *>(QStringLiteral("backupStatus"));
    QVERIFY(status && status->text().contains(QStringLiteral("importaron")));

    const QString corr2 = dir.path() + QStringLiteral("/corr2.csv");
    {
        QFile f(corr2);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("from,to\nX,x\n米津玄師,Otro\n");
    }
    QVERIFY2(dlg2.importCorrectionsFile(corr2, false, &err), qPrintable(err));
    const List merged = dlg2.corrections();
    QCOMPARE(merged.size(), 3);
    QCOMPARE(merged.at(0).first, QStringLiteral("米津玄師"));
    QCOMPARE(merged.at(0).second, QStringLiteral("Kenshi Yonezu")); // la existente se conserva
    QCOMPARE(merged.at(1).first, QStringLiteral("東京, 日本"));
    QCOMPARE(merged.at(1).second, QStringLiteral("Tokyo, \"Japan\""));
    QCOMPARE(merged.at(2).first, QStringLiteral("X"));
    QCOMPARE(merged.at(2).second, QStringLiteral("x"));

    // Un archivo invalido no cambia nada en el dialogo.
    const QString badFile = dir.path() + QStringLiteral("/malo.json");
    {
        QFile f(badFile);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{ esto no es json");
    }
    const QJsonObject beforeDoc = ConfigTransfer::settingsDocument(dlg2.settings());
    const List beforeCorr = dlg2.corrections();
    QVERIFY(!dlg2.importSettingsFile(badFile, &err));
    QVERIFY(!err.isEmpty());
    QCOMPARE(QJsonDocument(ConfigTransfer::settingsDocument(dlg2.settings())).toJson(QJsonDocument::Compact),
             QJsonDocument(beforeDoc).toJson(QJsonDocument::Compact));
    QVERIFY(!dlg2.importCorrectionsFile(badFile, true, &err));
    QVERIFY(dlg2.corrections() == beforeCorr);
    // JSON de configuracion con la app equivocada.
    const QString wrongApp = dir.path() + QStringLiteral("/otra.json");
    {
        QJsonObject doc = ConfigTransfer::settingsDocument(dlg2.settings());
        doc.insert(QStringLiteral("app"), QStringLiteral("Otra"));
        QFile f(wrongApp);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(doc).toJson());
    }
    QVERIFY(!dlg2.importSettingsFile(wrongApp, &err));
    QCOMPARE(QJsonDocument(ConfigTransfer::settingsDocument(dlg2.settings())).toJson(QJsonDocument::Compact),
             QJsonDocument(beforeDoc).toJson(QJsonDocument::Compact));
}

void TestGui::converterValidation()
{
    const QString ffmpeg = Converter::resolveFfmpeg();
    if (ffmpeg.isEmpty())
        QSKIP("ffmpeg no está disponible; se omite la validación del conversor");

    Settings s;
    s.ffmpegPath = ffmpeg;
    s.convTarget = QStringLiteral("mp3");
    s.convProfile = 0;
    s.convAdvanced = false;

    QList<Track> tracks(3);
    tracks[0].suffix = QStringLiteral("mp3");
    tracks[1].suffix = QStringLiteral("MP3");
    tracks[2].suffix = QStringLiteral("flac");

    ConverterDialog dlg(tracks, { 0, 1, 2 }, &s);
    dlg.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dlg));
    auto *target = dlg.findChild<QComboBox *>(QStringLiteral("convertTargetCombo"));
    auto *profile = dlg.findChild<QComboBox *>(QStringLiteral("convertProfileCombo"));
    auto *simple = dlg.findChild<QRadioButton *>(QStringLiteral("convertSimpleRadio"));
    auto *advanced = dlg.findChild<QRadioButton *>(QStringLiteral("convertAdvancedRadio"));
    auto *acceptBtn = dlg.findChild<QPushButton *>(QStringLiteral("convertAcceptButton"));
    auto *excluded = dlg.findChild<QLabel *>(QStringLiteral("converterExcludedLabel"));
    auto *lossy = dlg.findChild<QLabel *>(QStringLiteral("converterLossyWarning"));
    auto *effective = dlg.findChild<QLabel *>(QStringLiteral("converterEffectiveLabel"));
    QVERIFY(target && profile && simple && advanced && acceptBtn && excluded && lossy && effective);

    // Destino MP3: las dos pistas MP3 se excluyen automaticamente.
    QCOMPARE(target->currentData().toString(), QStringLiteral("mp3"));
    QCOMPARE(dlg.eligibleRows(), (QList<int>{ 2 }));
    QVERIFY(acceptBtn->isEnabled());
    QVERIFY(!excluded->isHidden());
    QVERIFY2(excluded->text().contains(QStringLiteral("2 pista")), qPrintable(excluded->text()));
    QVERIFY(lossy->isHidden());
    QCOMPARE(profile->itemText(0), QStringLiteral("Máxima calidad"));
    QVERIFY(effective->text().contains(QStringLiteral("320")));

    // FLAC: perfil sin perdida, sin la etiqueta "Maxima calidad".
    target->setCurrentIndex(target->findData(QStringLiteral("flac")));
    QCOMPARE(dlg.targetFormat(), QStringLiteral("flac"));
    QCOMPARE(dlg.eligibleRows(), (QList<int>{ 0, 1 }));
    QVERIFY(profile->itemText(0).contains(QStringLiteral("nivel 8")));
    QVERIFY(!profile->itemText(0).contains(QStringLiteral("Máxima calidad")));
    QVERIFY(effective->text().contains(QStringLiteral("sin pérdida")));
    // Hay pistas MP3 de origen -> aviso de que no se recupera calidad.
    QVERIFY(!lossy->isHidden());
    QVERIFY2(lossy->text().contains(QStringLiteral("no recupera la calidad")), qPrintable(lossy->text()));
    QVERIFY(acceptBtn->isEnabled());

    // Todas las pistas ya en el formato destino: Continuar desactivado.
    {
        QList<Track> flacs(2);
        flacs[0].suffix = QStringLiteral("flac");
        flacs[1].suffix = QStringLiteral("FLAC");
        Settings s2 = s;
        s2.convTarget = QStringLiteral("flac");
        s2.convProfile = 1;
        ConverterDialog same(flacs, { 0, 1 }, &s2);
        same.show();
        QVERIFY(QTest::qWaitForWindowExposed(&same));
        auto *sameTarget = same.findChild<QComboBox *>(QStringLiteral("convertTargetCombo"));
        auto *sameAccept = same.findChild<QPushButton *>(QStringLiteral("convertAcceptButton"));
        auto *sameExcluded = same.findChild<QLabel *>(QStringLiteral("converterExcludedLabel"));
        auto *sameProfile = same.findChild<QComboBox *>(QStringLiteral("convertProfileCombo"));
        QVERIFY(sameTarget && sameAccept && sameExcluded && sameProfile);
        QCOMPARE(same.targetFormat(), QStringLiteral("flac"));
        QVERIFY(same.eligibleRows().isEmpty());
        QVERIFY(!sameAccept->isEnabled());
        QVERIFY(!sameExcluded->isHidden());
        QVERIFY2(sameExcluded->text().contains(QStringLiteral("debe ser distinto del de origen")),
                 qPrintable(sameExcluded->text()));
        QCOMPARE(sameProfile->currentIndex(), 1);
        QVERIFY(sameProfile->currentText().contains(QStringLiteral("nivel 5")));
        // Cambiar a Opus vuelve a habilitar Continuar.
        sameTarget->setCurrentIndex(sameTarget->findData(QStringLiteral("opus")));
        QCOMPARE(same.eligibleRows(), (QList<int>{ 0, 1 }));
        QVERIFY(sameAccept->isEnabled());
        QVERIFY(sameExcluded->isHidden());
    }

    // M4A tambien considera el mismo formato a MP4.
    {
        QList<Track> mp4s(2);
        mp4s[0].suffix = QStringLiteral("m4a");
        mp4s[1].suffix = QStringLiteral("mp4");
        Settings s3 = s;
        s3.convTarget = QStringLiteral("m4a");
        ConverterDialog same(mp4s, { 0, 1 }, &s3);
        auto *sameAccept = same.findChild<QPushButton *>(QStringLiteral("convertAcceptButton"));
        QVERIFY(sameAccept);
        QVERIFY(same.eligibleRows().isEmpty());
        QVERIFY(!sameAccept->isEnabled());
    }

    // Opciones avanzadas y vuelta al modo simplificado.
    {
        auto *flacLevel = dlg.findChild<QSpinBox *>(QStringLiteral("convertFlacLevel"));
        auto *channels = dlg.findChild<QComboBox *>(QStringLiteral("convertChannels"));
        auto *sampleRate = dlg.findChild<QComboBox *>(QStringLiteral("convertSampleRate"));
        QVERIFY(flacLevel && channels && sampleRate);
        advanced->click();
        QCOMPARE(flacLevel->value(), 8);
        QCOMPARE(flacLevel->maximum(), 8);
        flacLevel->setValue(3);
        channels->setCurrentIndex(channels->findData(1));
        sampleRate->setCurrentIndex(sampleRate->findData(44100));
        const ConvertOptions opts = dlg.options();
        QVERIFY(opts.advanced);
        QCOMPARE(opts.target, QStringLiteral("flac"));
        QCOMPARE(opts.flacLevel, 3);
        QCOMPARE(opts.channels, 1);
        QCOMPARE(opts.sampleRate, 44100);
        const QString sum = Converter::summary(opts);
        QVERIFY2(sum.contains(QStringLiteral("nivel 3")) && sum.contains(QStringLiteral("mono"))
                     && sum.contains(QStringLiteral("44,1 kHz")), qPrintable(sum));
        QVERIFY(effective->text().contains(QStringLiteral("nivel 3")));

        simple->click();
        const ConvertOptions back = dlg.options();
        QVERIFY(!back.advanced);
        QCOMPARE(back.flacLevel, 8);
        QCOMPARE(back.channels, 0);
        QCOMPARE(back.sampleRate, 0);

        // MP3 VBR en modo avanzado.
        target->setCurrentIndex(target->findData(QStringLiteral("mp3")));
        advanced->click();
        auto *mp3Mode = dlg.findChild<QComboBox *>(QStringLiteral("convertMp3Mode"));
        auto *mp3Quality = dlg.findChild<QComboBox *>(QStringLiteral("convertMp3VbrQuality"));
        auto *mp3Bitrate = dlg.findChild<QComboBox *>(QStringLiteral("convertMp3Bitrate"));
        QVERIFY(mp3Mode && mp3Quality && mp3Bitrate);
        mp3Mode->setCurrentIndex(1);
        mp3Quality->setCurrentIndex(4);
        const ConvertOptions vbr = dlg.options();
        QVERIFY(vbr.vbr);
        QCOMPARE(vbr.vbrQuality, 4);
        QVERIFY(Converter::summary(vbr).contains(QStringLiteral("VBR V4")));

        // Opus: frecuencia fija a 48 kHz (control deshabilitado).
        target->setCurrentIndex(target->findData(QStringLiteral("opus")));
        QVERIFY(!sampleRate->isEnabled());
        QCOMPARE(dlg.options().sampleRate, 48000);
    }
}

void TestGui::convertFlow()
{
    const QString ffmpeg = Converter::resolveFfmpeg();
    if (ffmpeg.isEmpty())
        QSKIP("ffmpeg no está disponible; se omite la conversión desde la interfaz");

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString src = copyFixture(QStringLiteral("yoru_ni_kakeru.mp3"), dir.path());
    QVERIFY(!src.isEmpty());
    const QByteArray srcHash = sha(readAll(src));
    const QString outRoot = QDir::cleanPath(dir.filePath(QStringLiteral("ConvOut")));

    {
        Settings s = Settings::load();
        s.confirmRemoveFromList = true;
        s.fontScale = 100;
        s.iconScale = 100;
        s.exportMode = Export::OutputFolder;
        s.exportFolder = outRoot;
        s.exportFolderMode = Export::NoFolders;
        s.exportNameMode = Export::OriginalName;
        s.exportSuffix = QString();
        s.exportNameTemplate = QStringLiteral("{track:02}. {title}");
        s.collision = 0;
        s.exportLastFileDir.clear();
        s.ffmpegPath = ffmpeg;
        s.convTarget = QStringLiteral("mp3");
        s.convProfile = 0;
        s.convAdvanced = false;
        s.save();
    }

    MainWindow w;
    w.resize(1280, 780);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.appendPaths({ src });

    QAction *convertFormat = findActionByName(&w, QStringLiteral("actionConvertFormat"));
    QVERIFY(convertFormat);
    QVERIFY(convertFormat->isEnabled());

    int converterDialogs = 0;
    int saveDialogs = 0;
    int reportDialogs = 0;
    int messageBoxes = 0;
    QTimer autoAccept;
    autoAccept.setInterval(25);
    QObject::connect(&autoAccept, &QTimer::timeout, [&]() {
        QWidget *m = QApplication::activeModalWidget();
        if (!m)
            return;
        const QString cls = QString::fromLatin1(m->metaObject()->className());
        if (cls == QLatin1String("ConverterDialog")) {
            if (m->property("_mmHandled").toBool())
                return;
            auto *target = m->findChild<QComboBox *>(QStringLiteral("convertTargetCombo"));
            if (target) {
                const int idx = target->findData(QStringLiteral("flac"));
                if (idx >= 0)
                    target->setCurrentIndex(idx);
            }
            m->setProperty("_mmHandled", true);
            ++converterDialogs;
            QMetaObject::invokeMethod(m, "accept", Qt::QueuedConnection);
        } else if (cls == QLatin1String("SaveDialog")) {
            if (m->property("_mmHandled").toBool())
                return;
            m->setProperty("_mmHandled", true);
            ++saveDialogs;
            QMetaObject::invokeMethod(m, "accept", Qt::QueuedConnection);
        } else if (cls == QLatin1String("ReportDialog")) {
            if (m->property("_mmHandled").toBool())
                return;
            m->setProperty("_mmHandled", true);
            ++reportDialogs;
            QMetaObject::invokeMethod(m, "accept", Qt::QueuedConnection);
        } else if (cls == QLatin1String("QMessageBox")) {
            ++messageBoxes;
            QMetaObject::invokeMethod(m, "accept", Qt::QueuedConnection);
        }
    });
    autoAccept.start();

    convertFormat->trigger();

    const QString dest = outRoot + QStringLiteral("/yoru_ni_kakeru.flac");
    QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(dest), 30000);
    QTRY_VERIFY_WITH_TIMEOUT(reportDialogs >= 1, 15000);
    autoAccept.stop();

    QCOMPARE(converterDialogs, 1);
    QCOMPARE(saveDialogs, 1);
    QCOMPARE(messageBoxes, 0);
    QVERIFY2(sha(readAll(src)) == srcHash, "el original no debe cambiar");

    // El archivo convertido es un FLAC valido con las etiquetas del original.
    {
        QFile f(dest);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.read(4), QByteArray("fLaC"));
    }
    TrackFields got;
    TrackFields original;
    QString err;
    QVERIFY2(TagIO::read(dest, QStringLiteral("flac"), &got, &err), qPrintable(err));
    QVERIFY2(TagIO::read(src, QStringLiteral("mp3"), &original, &err), qPrintable(err));
    QCOMPARE(got.title, original.title);
    QCOMPARE(got.artist, original.artist);
    QCOMPARE(got.album, original.album);
    QCOMPARE(got.track, original.track);
    QCOMPARE(got.cover, original.cover);

    // Se recuerdan las opciones de conversion y de destino usadas.
    const Settings saved = Settings::load();
    QCOMPARE(saved.convTarget, QStringLiteral("flac"));
    QCOMPARE(saved.exportNameMode, int(Export::OriginalName));
    QCOMPARE(saved.exportFolder, outRoot);
    QVERIFY(saved.exportLastFileDir.startsWith(outRoot));

    // Restaurar valores de exportacion por defecto para las demas pruebas.
    Settings reset = saved;
    reset.exportMode = Export::OutputFolder;
    reset.exportFolder.clear();
    reset.exportFolderMode = Export::ArtistAlbum;
    reset.exportNameMode = Export::TrackTitle;
    reset.exportSuffix = QStringLiteral(" [romaji]");
    reset.exportNameTemplate = QStringLiteral("{track:02}. {title}");
    reset.collision = 0;
    reset.exportLastFileDir.clear();
    reset.save();
}

void TestGui::saveTwice()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString src = copyFixture(QStringLiteral("Lemon.flac"), dir.path());
    QVERIFY(!src.isEmpty());

    // Carpeta de destino recordada de la ultima vez (se lee al crear la ventana).
    const QString outRoot = QDir::cleanPath(dir.filePath(QStringLiteral("MiSalida")));
    {
        Settings s = Settings::load();
        s.confirmRemoveFromList = true;
        s.fontScale = 100;
        s.iconScale = 100;
        s.omitReview = false;
        s.exportMode = Export::OutputFolder;
        s.exportFolder = outRoot;
        s.exportFolderMode = Export::ArtistAlbum;
        s.exportNameMode = Export::TrackTitle;
        s.exportSuffix = QStringLiteral(" [romaji]");
        s.exportNameTemplate = QStringLiteral("{track:02}. {title}");
        s.collision = 0;
        s.exportLastFileDir.clear();
        s.save();
    }

    MainWindow w;
    w.resize(1280, 780);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.appendPaths({ src });

    auto *table = w.findChild<QTableView *>();
    QVERIFY(table);
    QAbstractItemModel *model = table->model();
    QCOMPARE(model->rowCount(), 1);

    QAction *save = findActionByPrefix(&w, QStringLiteral("Guardar como nuevos archivos"));
    QAction *convert = findActionByPrefix(&w, QStringLiteral("Convertir a romaji"));
    QVERIFY(save);
    QVERIFY(convert);
    QVERIFY(save->isEnabled());
    QVERIFY(convert->isEnabled());

    // «Normalizar artistas» solo se activa despues de convertir.
    QAction *normalize = w.findChild<QAction *>(QStringLiteral("actionNormalize"));
    QVERIFY(normalize);
    QVERIFY(!normalize->isEnabled());

    // Convierte en memoria (artista 米津玄師 -> romaji): la pista queda modificada.
    convert->trigger();
    QCoreApplication::processEvents();
    QVERIFY(save->isEnabled());
    QVERIFY2(save->text().contains(QLatin1Char('(')), qPrintable(save->text()));
    QVERIFY(normalize->isEnabled());

    // Aceptar automaticamente los dialogos modales de guardado e informe.
    int saveDialogs = 0;
    int reportDialogs = 0;
    int otherDialogs = 0;
    QTimer autoAccept;
    autoAccept.setInterval(30);
    QObject::connect(&autoAccept, &QTimer::timeout, [&]() {
        QWidget *m = QApplication::activeModalWidget();
        if (!m)
            return;
        const QString cls = QString::fromLatin1(m->metaObject()->className());
        if (cls == QLatin1String("SaveDialog")) {
            ++saveDialogs;
            QMetaObject::invokeMethod(m, "accept", Qt::QueuedConnection);
        } else if (cls == QLatin1String("ReportDialog")) {
            ++reportDialogs;
            QMetaObject::invokeMethod(m, "accept", Qt::QueuedConnection);
        } else if (cls == QLatin1String("QMessageBox")) {
            ++otherDialogs;
            QMetaObject::invokeMethod(m, "accept", Qt::QueuedConnection);
        }
        // El dialogo de progreso y los QMessageBox informativos no se tocan.
    });
    autoAccept.start();

    // ---- Primer guardado ----
    // Valores por defecto: En esta carpeta (la ultima usada) + Artista/Album +
    // "#. Titulo" con los metadatos que se escriben (artista ya convertido).
    const QString out1 = outRoot + QStringLiteral("/Yonetsu Genshi/STRAY SHEEP/02. Lemon.flac");
    const QString out2 = outRoot + QStringLiteral("/Yonetsu Genshi/STRAY SHEEP/02. Lemon (2).flac");
    save->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(out1), 15000);
    QTRY_VERIFY_WITH_TIMEOUT(reportDialogs >= 1, 15000);
    QTRY_VERIFY_WITH_TIMEOUT(saveDialogs >= 1, 5000);
    QCOMPARE(otherDialogs, 0);
    QTRY_VERIFY_WITH_TIMEOUT(save->isEnabled() && !save->text().contains(QLatin1Char('(')), 5000);
    // Estado "Guardado" en la tabla.
    QTRY_COMPARE(model->data(model->index(0, 0)).toString(), QStringLiteral("Guardado"));
    // El archivo nuevo tiene el artista convertido; el original sigue intacto.
    {
        TrackFields got;
        QVERIFY(TagIO::read(out1, QStringLiteral("flac"), &got));
        QVERIFY(got.artist != QStringLiteral("米津玄師"));
        QVERIFY(!got.artist.isEmpty());
    }

    // ---- Segundo guardado, sin cambios pendientes: debe permitirlo ----
    QVERIFY(save->isEnabled());
    save->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(out2), 15000);
    QTRY_VERIFY_WITH_TIMEOUT(reportDialogs >= 2, 15000);
    QTRY_VERIFY_WITH_TIMEOUT(saveDialogs >= 2, 5000);
    QCOMPARE(otherDialogs, 0);
    autoAccept.stop();

    QVERIFY(save->isEnabled());
    QVERIFY(QFileInfo::exists(out1));
    QVERIFY(QFileInfo::exists(out2));
    QVERIFY(QFileInfo::exists(src));

    // Se recuerdan las opciones y la ruta donde quedo el ultimo archivo.
    const Settings saved = Settings::load();
    QCOMPARE(saved.exportMode, int(Export::OutputFolder));
    QCOMPARE(saved.exportFolder, outRoot);
    QCOMPARE(saved.exportFolderMode, int(Export::ArtistAlbum));
    QCOMPARE(saved.exportNameMode, int(Export::TrackTitle));
    QCOMPARE(saved.exportLastFileDir, QDir::cleanPath(outRoot + QStringLiteral("/Yonetsu Genshi/STRAY SHEEP")));

    // El archivo nuevo tiene el artista convertido; el original sigue intacto.
    {
        TrackFields got;
        QVERIFY(TagIO::read(out1, QStringLiteral("flac"), &got));
        QCOMPARE(got.artist, QStringLiteral("Yonetsu Genshi"));
        QCOMPARE(got.title, QStringLiteral("Lemon"));
        QCOMPARE(got.track, 2);
    }
    {
        TrackFields original;
        QVERIFY(TagIO::read(src, QStringLiteral("flac"), &original));
        QCOMPARE(original.artist, QStringLiteral("米津玄師"));
    }
}

void TestGui::projectSaveLoadAndRecovery()
{
    QFile::remove(AppPaths::recoveryFile());
    {
        Settings s = Settings::load();
        s.autoSaveRecovery = true;
        s.confirmRemoveFromList = true;
        s.fontScale = 100;
        s.iconScale = 100;
        s.omitReview = false;
        s.exportMode = Export::OutputFolder;
        s.exportFolder.clear();
        s.exportFolderMode = Export::ArtistAlbum;
        s.exportNameMode = Export::TrackTitle;
        s.exportSuffix = QStringLiteral(" [romaji]");
        s.exportNameTemplate = QStringLiteral("{track:02}. {title}");
        s.collision = 0;
        s.save();
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString f1 = copyFixture(QStringLiteral("yoru_ni_kakeru.mp3"), dir.path());
    const QString f2 = copyFixture(QStringLiteral("Lemon.flac"), dir.path());
    QVERIFY(!f1.isEmpty() && !f2.isEmpty());

    MainWindow w;
    w.resize(1280, 780);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.appendPaths({ f1, f2 });
    QCOMPARE(w.tracks().size(), 2);
    QVERIFY(w.isProjectDirty());
    QVERIFY(w.windowTitle().contains(QLatin1Char('*')));
    // Carga diferida: las pistas no guardan las portadas en memoria.
    QVERIFY(w.tracks().at(0).current.cover.isEmpty());
    QVERIFY(w.tracks().at(1).current.cover.isEmpty());
    QVERIFY(w.tracks().at(1).original.cover.isEmpty());

    auto *table = w.findChild<QTableView *>();
    QVERIFY(table);
    table->selectionModel()->setCurrentIndex(table->model()->index(0, 0),
                                             QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    QCoreApplication::processEvents();
    auto *titleEdit = w.findChild<QLineEdit *>(QStringLiteral("edit_title"));
    QVERIFY(titleEdit);
    titleEdit->setFocus();
    titleEdit->selectAll();
    QTest::keyClicks(titleEdit, QStringLiteral("Nuevo titulo"));
    QCoreApplication::processEvents();
    QCOMPARE(w.tracks().at(0).current.title, QStringLiteral("Nuevo titulo"));
    QVERIFY(w.tracks().at(0).isModified());

    // Portada modificada (señal del editor, como al elegir una imagen).
    auto *editor = w.findChild<TrackEditorWidget *>();
    QVERIFY(editor);
    const QByteArray png = tinyPng();
    QVERIFY(QMetaObject::invokeMethod(editor, "coverChanged", Qt::DirectConnection,
                                      Q_ARG(QByteArray, png), Q_ARG(QString, QStringLiteral("image/png"))));
    QCoreApplication::processEvents();
    QVERIFY(w.tracks().at(0).coverStored);
    QVERIFY(w.tracks().at(0).coverDirty);
    QCOMPARE(w.tracks().at(0).current.cover, png);

    // Conversion a romaji (estado deshacer/preConvert) antes de guardar.
    QAction *convertAction = findActionByPrefix(&w, QStringLiteral("Convertir a romaji"));
    QVERIFY(convertAction);
    convertAction->trigger();
    QCoreApplication::processEvents();
    QVERIFY(w.tracks().at(1).converted);
    QVERIFY(!w.tracks().at(1).preConvert.isEmpty());

    table->selectionModel()->setCurrentIndex(table->model()->index(0, 0),
                                             QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    QCoreApplication::processEvents();

    const QString proj = dir.path() + QStringLiteral("/album.mmproj");
    QString err;
    QVERIFY2(w.saveProjectFile(proj, &err), qPrintable(err));
    QVERIFY(QFileInfo::exists(proj));
    QCOMPARE(w.projectPath(), QDir::cleanPath(proj));
    QVERIFY(!w.isProjectDirty());
    QVERIFY(!w.windowTitle().contains(QLatin1Char('*')));
    QVERIFY(w.windowTitle().contains(QStringLiteral("album.mmproj")));
    QVERIFY(!QFileInfo::exists(AppPaths::recoveryFile()));
    QVERIFY(Settings::load().recentProjects.contains(QDir::cleanPath(proj)));

    const TrackFields expected0 = w.tracks().at(0).current;
    const TrackFields expected1 = w.tracks().at(1).current;

    // Abrir el proyecto en otra ventana: lista, ediciones, portada, conversion.
    {
        MainWindow w2;
        w2.resize(1280, 780);
        w2.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w2));
        QVERIFY2(w2.loadProjectFile(proj, &err), qPrintable(err));
        QCOMPARE(w2.tracks().size(), 2);
        QVERIFY(!w2.isProjectDirty());
        QVERIFY(w2.windowTitle().contains(QStringLiteral("album.mmproj")));
        QVERIFY(!w2.windowTitle().contains(QLatin1Char('*')));
        QVERIFY2(w2.tracks().at(0).current == expected0, "pista 0 distinta tras abrir el proyecto");
        QVERIFY2(w2.tracks().at(1).current == expected1, "pista 1 distinta tras abrir el proyecto");
        QVERIFY(w2.tracks().at(0).coverStored && w2.tracks().at(0).coverDirty);
        QCOMPARE(w2.tracks().at(0).current.cover, png);
        QVERIFY(w2.tracks().at(1).converted);
        QVERIFY(!w2.tracks().at(1).preConvert.isEmpty());
        QVERIFY(w2.tracks().at(1).original.cover.isEmpty());
        QAction *undoAction = findActionByPrefix(&w2, QStringLiteral("Deshacer conversión"));
        QVERIFY(undoAction && undoAction->isEnabled());
        auto *title2 = w2.findChild<QLineEdit *>(QStringLiteral("edit_title"));
        QVERIFY(title2);
        QCOMPARE(title2->text(), expected0.title);
        auto *cover2 = w2.findChild<QLabel *>(QStringLiteral("coverPreview"));
        QVERIFY(cover2);
        QCoreApplication::processEvents();
        QVERIFY2(!cover2->pixmap().isNull(), "la portada modificada debe mostrarse al abrir el proyecto");
    }

    // Cambio tras guardar + copia de recuperacion.
    table->selectionModel()->setCurrentIndex(table->model()->index(0, 0),
                                             QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    QCoreApplication::processEvents();
    titleEdit = w.findChild<QLineEdit *>(QStringLiteral("edit_title"));
    QVERIFY(titleEdit);
    titleEdit->setFocus();
    titleEdit->selectAll();
    QTest::keyClicks(titleEdit, QStringLiteral("Cambio sin guardar"));
    QCoreApplication::processEvents();
    QVERIFY(w.isProjectDirty());
    QVERIFY(w.windowTitle().contains(QLatin1Char('*')));
    QVERIFY(w.saveRecoveryNow());
    QVERIFY(QFileInfo::exists(AppPaths::recoveryFile()));

    // Restaurar desde la copia de recuperacion.
    {
        MainWindow w3;
        w3.resize(1280, 780);
        w3.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w3));
        QTimer autoDialog;
        autoDialog.setInterval(20);
        bool clicked = false;
        QObject::connect(&autoDialog, &QTimer::timeout, [&]() {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!box)
                return;
            for (QAbstractButton *b : box->buttons()) {
                if (b->text() == QStringLiteral("Restaurar")) {
                    clicked = true;
                    autoDialog.stop();
                    b->click();
                    return;
                }
            }
        });
        autoDialog.start();
        w3.checkRecovery();
        QVERIFY(clicked);
        QCOMPARE(w3.tracks().size(), 2);
        QCOMPARE(w3.tracks().at(0).current.title, QStringLiteral("Cambio sin guardar"));
        QVERIFY(w3.isProjectDirty());
        QVERIFY(w3.projectPath().isEmpty());
        QVERIFY(w3.windowTitle().contains(QLatin1Char('*')));
        QVERIFY(QFileInfo::exists(AppPaths::recoveryFile())); // se conserva hasta guardar/descartar
    }

    // Descartar la recuperacion.
    {
        MainWindow w4;
        w4.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w4));
        QTimer autoDialog;
        autoDialog.setInterval(20);
        QObject::connect(&autoDialog, &QTimer::timeout, [&]() {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!box)
                return;
            for (QAbstractButton *b : box->buttons()) {
                if (b->text() == QStringLiteral("Descartar")) {
                    autoDialog.stop();
                    b->click();
                    return;
                }
            }
        });
        autoDialog.start();
        w4.checkRecovery();
        QCOMPARE(w4.tracks().size(), 0);
        QVERIFY(!QFileInfo::exists(AppPaths::recoveryFile()));
    }

    // Cierre con cambios sin guardar: se puede descartar sin bloquear.
    {
        const QString f3 = copyFixture(QStringLiteral("hanani.mp3"), dir.path());
        QVERIFY(!f3.isEmpty());
        MainWindow w5;
        w5.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w5));
        w5.appendPaths({ f3 });
        QVERIFY(w5.isProjectDirty());
        QTimer autoDialog;
        autoDialog.setInterval(20);
        bool clicked = false;
        QObject::connect(&autoDialog, &QTimer::timeout, [&]() {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!box)
                return;
            for (QAbstractButton *b : box->buttons()) {
                if (b->text() == QStringLiteral("No guardar")) {
                    clicked = true;
                    autoDialog.stop();
                    b->click();
                    return;
                }
            }
        });
        autoDialog.start();
        w5.close();
        QVERIFY(clicked);
        QVERIFY(!w5.isVisible());
        QVERIFY(!QFileInfo::exists(AppPaths::recoveryFile()));
    }
    QFile::remove(AppPaths::recoveryFile());
}

void TestGui::lazyCoverInEditor()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString withCover = copyFixture(QStringLiteral("Lemon.flac"), dir.path());
    const QString withoutCover = copyFixture(QStringLiteral("hanani.mp3"), dir.path());
    QVERIFY(!withCover.isEmpty() && !withoutCover.isEmpty());

    // Anadir una portada real al archivo de prueba (copia temporal).
    {
        TrackFields fields;
        QString err;
        QVERIFY(TagIO::read(withCover, QStringLiteral("flac"), &fields, &err));
        fields.cover = tinyPng();
        fields.coverMime = QStringLiteral("image/png");
        QVERIFY2(TagIO::write(withCover, QStringLiteral("flac"), fields, &err), qPrintable(err));
    }

    Settings s = Settings::load();
    s.autoSaveRecovery = false;
    s.save();

    MainWindow w;
    w.resize(1280, 780);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.appendPaths({ withCover, withoutCover });
    QCOMPARE(w.tracks().size(), 2);
    // Al importar no se cargan las portadas en memoria.
    QVERIFY(!w.tracks().at(0).coverStored);
    QVERIFY(w.tracks().at(0).current.cover.isEmpty());
    QVERIFY(w.tracks().at(0).original.cover.isEmpty());

    auto *cover = w.findChild<QLabel *>(QStringLiteral("coverPreview"));
    QVERIFY(cover);
    auto *table = w.findChild<QTableView *>();
    QVERIFY(table);
    // Al seleccionar la pista con portada, se lee bajo demanda tras la pausa.
    QTRY_VERIFY_WITH_TIMEOUT(!cover->pixmap().isNull(), 3000);
    // Los bytes no se retienen en la pista (solo la miniatura en el editor).
    QVERIFY(w.tracks().at(0).current.cover.isEmpty());
    QVERIFY(w.tracks().at(0).original.cover.isEmpty());
    QVERIFY(!w.tracks().at(0).coverStored);

    // Cambiar a la pista sin portada y volver: la miniatura sale de la cache.
    table->selectionModel()->setCurrentIndex(table->model()->index(1, 0),
                                             QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    QCoreApplication::processEvents();
    QVERIFY(cover->pixmap().isNull());
    table->selectionModel()->setCurrentIndex(table->model()->index(0, 0),
                                             QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    QCoreApplication::processEvents();
    QVERIFY2(!cover->pixmap().isNull(), "la portada cacheada debe mostrarse sin releer el archivo");

    Settings reset = Settings::load();
    reset.autoSaveRecovery = true;
    reset.save();
}

void TestGui::largeListPerformance()
{
    QFile::remove(AppPaths::recoveryFile());
    {
        Settings s = Settings::load();
        s.autoSaveRecovery = false;
        s.fontScale = 100;
        s.iconScale = 100;
        s.confirmRemoveFromList = true;
        s.save();
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    // 2000 pistas sinteticas (sin archivos reales ni portadas): proyecto pequeno.
    QList<Track> tracks;
    tracks.reserve(2000);
    for (int i = 0; i < 2000; ++i) {
        Track t;
        t.filePath = dir.path() + QStringLiteral("/musica/album%1/track%2.mp3")
                                      .arg(i / 10).arg(i, 4, 10, QLatin1Char('0'));
        t.rootDir = dir.path();
        t.suffix = QStringLiteral("mp3");
        t.durationMs = 180000 + i;
        TrackFields f;
        f.title = (i % 3 == 0) ? QStringLiteral("夜に駆ける %1").arg(i)
                               : QStringLiteral("Track %1").arg(i);
        f.artist = (i % 5 == 0) ? QStringLiteral("米津玄師")
                                : QStringLiteral("Artist %1").arg(i % 50);
        f.album = QStringLiteral("Album %1").arg(i / 10);
        f.track = i % 10 + 1;
        f.trackTotal = 10;
        f.year = 2020;
        f.genre = QStringLiteral("J-Pop");
        t.original = f;
        t.current = f;
        tracks << t;
    }
    const QString proj = dir.path() + QStringLiteral("/grande.mmproj");
    QString err;
    QVERIFY2(ProjectFile::save(proj, tracks, 1000, &err), qPrintable(err));
    QVERIFY2(QFileInfo(proj).size() < 4 * 1024 * 1024,
             qPrintable(QString::number(QFileInfo(proj).size())));

    MainWindow w;
    w.resize(1340, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QElapsedTimer timer;
    timer.start();
    QVERIFY2(w.loadProjectFile(proj, &err), qPrintable(err));
    const qint64 loadMs = timer.elapsed();
    QCOMPARE(w.tracks().size(), 2000);
    QVERIFY2(loadMs < 5000, qPrintable(QStringLiteral("carga de 2000 pistas: %1 ms").arg(loadMs)));

    for (int i = 0; i < 2000; i += 137) {
        const Track &t = w.tracks().at(i);
        QVERIFY(t.current.cover.isEmpty());
        QVERIFY(t.original.cover.isEmpty());
        QVERIFY(!t.coverStored);
    }

    auto *table = w.findChild<QTableView *>();
    QVERIFY(table);
    QAbstractItemModel *model = table->model();

    // 500 cambios de pista: editor + acciones + modelo deben ser agiles.
    timer.restart();
    qint64 maxCall = 0;
    for (int k = 0; k < 500; ++k) {
        const int row = (k * 37) % 2000;
        QElapsedTimer perCall;
        perCall.start();
        table->selectionModel()->setCurrentIndex(
            model->index(row, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        maxCall = qMax(maxCall, perCall.elapsed());
    }
    const qint64 switchMs = timer.elapsed();
    QVERIFY2(switchMs < 2000,
             qPrintable(QStringLiteral("500 cambios de seleccion: %1 ms (max %2 ms)").arg(switchMs).arg(maxCall)));

    // data() repetido para todas las columnas y roles: sin escaneos por pintado.
    timer.restart();
    volatile int sink = 0;
    for (int k = 0; k < 2000; ++k) {
        const int row = (k * 13) % 2000;
        for (int col = 0; col < TrackTableModel::ColCount; ++col) {
            const QModelIndex idx = model->index(row, col);
            sink += model->data(idx, Qt::DisplayRole).toString().size();
            sink += model->data(idx, Qt::ForegroundRole).isValid() ? 1 : 0;
            sink += model->data(idx, Qt::FontRole).isValid() ? 1 : 0;
        }
    }
    const qint64 dataMs = timer.elapsed();
    QVERIFY2(dataMs < 3000,
             qPrintable(QStringLiteral("data() x%1: %2 ms").arg(2000 * TrackTableModel::ColCount * 3).arg(dataMs)));
    Q_UNUSED(sink);

    // Los recuentos se ven en los filtros de la lista.
    auto *all = w.findChild<QToolButton *>(QStringLiteral("filterChip0"));
    auto *japanese = w.findChild<QToolButton *>(QStringLiteral("filterChip1"));
    auto *changed = w.findChild<QToolButton *>(QStringLiteral("filterChip2"));
    auto *untouched = w.findChild<QToolButton *>(QStringLiteral("filterChip3"));
    QVERIFY(all && japanese && changed && untouched);
    QCOMPARE(all->text(), QStringLiteral("Todas 2000"));
    const QString before = japanese->text() + changed->text() + untouched->text();

    // Editar una pista actualiza solo su estado y los contadores globales.
    const int curRow = table->selectionModel()->currentIndex().row();
    auto *titleEdit = w.findChild<QLineEdit *>(QStringLiteral("edit_title"));
    QVERIFY(titleEdit);
    titleEdit->setFocus();
    titleEdit->selectAll();
    QTest::keyClicks(titleEdit, QStringLiteral("Editado"));
    QCoreApplication::processEvents();
    QVERIFY2(japanese->text() + changed->text() + untouched->text() != before, qPrintable(before));
    QVERIFY(w.isProjectDirty());
    QVERIFY(w.tracks().at(curRow).isModified());
    QVERIFY(!QFileInfo::exists(AppPaths::recoveryFile())); // autoguardado desactivado

    Settings s = Settings::load();
    s.autoSaveRecovery = true;
    s.save();
}

void TestGui::backgroundImport()
{
    QFile::remove(AppPaths::recoveryFile());
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString base = copyFixture(QStringLiteral("yoru_ni_kakeru.mp3"), dir.path());
    QVERIFY(!base.isEmpty());
    QStringList files;
    for (int i = 0; i < 25; ++i) {
        const QString dst = dir.path() + QStringLiteral("/copia_%1.mp3").arg(i);
        QVERIFY(QFile::copy(base, dst));
        files << dst;
    }

    MainWindow w;
    w.resize(1280, 780);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    // Mas de 20 archivos: lectura en segundo plano (no bloquea la interfaz).
    w.appendPaths(files);
    auto *table = w.findChild<QTableView *>();
    QVERIFY(table);
    QTRY_COMPARE_WITH_TIMEOUT(table->model()->rowCount(), 25, 15000);
    QAction *addAction = findActionByPrefix(&w, QStringLiteral("Añadir archivos"));
    QVERIFY(addAction);
    QTRY_VERIFY_WITH_TIMEOUT(addAction->isEnabled(), 5000);
    QCOMPARE(w.tracks().size(), 25);
    for (const Track &t : w.tracks()) {
        QVERIFY(t.current.cover.isEmpty());
        QVERIFY(!t.coverStored);
        QVERIFY(!t.current.title.isEmpty());
        QVERIFY(t.durationMs > 0);
    }
    QVERIFY(w.isProjectDirty());
    QVERIFY(w.windowTitle().contains(QLatin1Char('*')));
    QCoreApplication::processEvents();
}

void TestGui::restoreFieldsAndAbout()
{
    QTemporaryDir dir;
    const QString src = copyFixture(QStringLiteral("Lemon.flac"), dir.path());
    QVERIFY(!src.isEmpty());

    MainWindow w;
    w.resize(1280, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.appendPaths({ src });

    auto *title = w.findChild<QLineEdit *>(QStringLiteral("edit_title"));
    auto *lyrics = w.findChild<QPlainTextEdit *>(QStringLiteral("lyricsEdit"));
    QVERIFY(title && lyrics);
    const auto revertFor = [&w](const QString &tip) -> QToolButton * {
        for (QToolButton *b : w.findChildren<QToolButton *>(QStringLiteral("revertButton"))) {
            if (b->toolTip().contains(tip))
                return b;
        }
        return nullptr;
    };
    QToolButton *revertTitle = revertFor(QStringLiteral("«Título»"));
    QToolButton *revertLyrics = revertFor(QStringLiteral("«Letra»"));
    QVERIFY(revertTitle && revertLyrics);
    QVERIFY(!revertTitle->isVisible());

    const QString before = title->text();
    title->setFocus();
    QTest::keyClick(title, Qt::Key_End);
    QTest::keyClicks(title, QStringLiteral(" x"));
    lyrics->setPlainText(QStringLiteral("otra letra"));
    // El valor anterior aparece bajo el campo y la pestaña de letra avisa.
    auto *previous = w.findChild<QLabel *>(QStringLiteral("previous_title"));
    auto *tabs = w.findChild<QTabWidget *>(QStringLiteral("editorTabs"));
    QVERIFY(previous && tabs);
    QVERIFY(revertTitle->isVisible());
    QVERIFY(previous->isVisible());
    QCOMPARE(previous->text(), QStringLiteral("Antes: %1").arg(before));
    QVERIFY(tabs->tabText(1).endsWith(QStringLiteral("•")));
    tabs->setCurrentIndex(1);
    QVERIFY(revertLyrics->isVisible());
    tabs->setCurrentIndex(0);
    revertTitle->click();
    revertLyrics->click();
    QCOMPARE(title->text(), before);
    QVERIFY(!revertTitle->isVisible());
    QVERIFY(!previous->isVisible());
    QVERIFY(!tabs->tabText(1).endsWith(QStringLiteral("•")));
    tabs->setCurrentIndex(1);
    QVERIFY(!revertLyrics->isVisible());

    QAction *about = findActionByName(&w, QStringLiteral("actionAbout"));
    QVERIFY(about);
    QString shown;
    QTimer::singleShot(100, &w, [&shown]() {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            shown = box->text();
            box->accept();
        }
    });
    about->trigger();
    QTRY_VERIFY(shown.contains(QApplication::applicationVersion()));
}

void TestGui::qtTextsInSpanish()
{
    UiTheme::install();
    QLineEdit edit;
    const std::unique_ptr<QMenu> menu(edit.createStandardContextMenu());
    QStringList texts;
    for (QAction *action : menu->actions())
        texts << action->text().section(QLatin1Char('\t'), 0, 0);
    QVERIFY2(texts.contains(QStringLiteral("&Deshacer")), qPrintable(texts.join(QLatin1Char('|'))));
    QVERIFY(texts.contains(QStringLiteral("&Pegar")));
    QVERIFY(texts.contains(QStringLiteral("Seleccionar todo")));
    QDialogButtonBox box(QDialogButtonBox::Cancel);
    QCOMPARE(box.button(QDialogButtonBox::Cancel)->text(), QStringLiteral("Cancelar"));
}

void TestGui::interfaceLanguage()
{
    // La preferencia se guarda; sin ella se sigue al sistema.
    Settings s = Settings::load();
    const QString previous = s.language;
    s.language = QStringLiteral("en");
    s.save();
    QCOMPARE(Settings::load().language, QStringLiteral("en"));
    s.language = previous;
    s.save();

    LanguageController::instance().setLanguage(QStringLiteral("en"));
    {
        MainWindow w;
        QVERIFY(findActionByName(&w, QStringLiteral("actionTableView"))->text().contains(QStringLiteral("Detailed list")));
        QCOMPARE(w.findChild<QToolButton *>(QStringLiteral("filterChip0"))->text(), QStringLiteral("All 0"));
        QCOMPARE(I18n::t("Título"), QStringLiteral("Title"));
    }
    LanguageController::instance().setLanguage(QStringLiteral("es"));
    QCOMPARE(I18n::t("Título"), QStringLiteral("Título"));
}

void TestGui::translationFiles()
{
    // Todos los textos marcados en el codigo, tal como quedan en memoria.
    static const QRegularExpression call(
        QStringLiteral("I18n::(?:t|mark)\\(\\s*((?:\"(?:[^\"\\\\]|\\\\.)*\"\\s*)+)\\)"));
    static const QRegularExpression literal(QStringLiteral("\"((?:[^\"\\\\]|\\\\.)*)\""));
    QStringList sources;
    QDirIterator files(QStringLiteral(MM_SOURCE_DIR "/src"), { QStringLiteral("*.cpp"), QStringLiteral("*.h") },
                       QDir::Files, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        QFile file(files.next());
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString code = QString::fromUtf8(file.readAll());
        for (auto it = call.globalMatch(code); it.hasNext();) {
            QString text;
            for (auto part = literal.globalMatch(it.next().captured(1)); part.hasNext();)
                text += part.next().captured(1);
            text.replace(QLatin1String("\\n"), QLatin1String("\n"));
            text.replace(QLatin1String("\\\""), QLatin1String("\""));
            sources << text;
        }
    }
    QVERIFY(sources.size() > 500);

    const QStringList csvs = QDir(QStringLiteral(":/i18n")).entryList({ QStringLiteral("*.csv") });
    QVERIFY(csvs.contains(QStringLiteral("en.csv")));
    for (const QString &name : csvs) {
        QFile file(QStringLiteral(":/i18n/") + name);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QHash<QString, QString> texts = LanguageController::parseCsv(file.readAll());
        QStringList problems;
        for (const QString &source : std::as_const(sources)) {
            if (!texts.contains(source))
                problems << QStringLiteral("falta: ") + source;
            else if (LanguageController::placeholders(texts.value(source))
                     != LanguageController::placeholders(source))
                problems << QStringLiteral("huecos distintos: ") + source;
        }
        QVERIFY2(problems.isEmpty(), qPrintable(name + QLatin1Char('\n') + problems.join(QLatin1Char('\n'))));
    }

    // Un archivo del traductor en la carpeta de configuracion añade un idioma.
    QDir config(AppPaths::configDir());
    QVERIFY(config.mkpath(QStringLiteral("i18n")));
    QFile custom(config.filePath(QStringLiteral("i18n/fr.csv")));
    QVERIFY(custom.open(QIODevice::WriteOnly));
    custom.write("español,traduccion\n_idioma,Français\nTítulo,Titre\nTodas %1,Toutes\n");
    custom.close();
    LanguageController &controller = LanguageController::instance();
    bool listed = false;
    for (const auto &language : controller.available())
        listed = listed || (language.code == QLatin1String("fr") && language.name == QStringLiteral("Français"));
    QVERIFY(listed);
    controller.setLanguage(QStringLiteral("fr"));
    QCOMPARE(I18n::t("Título"), QStringLiteral("Titre"));
    QCOMPARE(I18n::t("Artista"), QStringLiteral("Artista"));  // sin traducir
    QCOMPARE(I18n::t("Todas %1"), QStringLiteral("Todas %1")); // le falta el %1
    controller.setLanguage(QStringLiteral("es"));
    custom.remove();

    QCOMPARE(LanguageController::match(QStringLiteral("es_CO"), { "es", "en" }), QStringLiteral("es"));
    QCOMPARE(LanguageController::match(QStringLiteral("de_DE"), { "es", "en" }), QStringLiteral("en"));
}

void TestGui::listCoversFollowTheView()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = copyFixture(QStringLiteral("Lemon.flac"), dir.path());
    QStringList paths;
    for (int i = 0; i < 200; ++i) {
        const QString path = dir.filePath(QStringLiteral("%1.flac").arg(i, 3, 10, QLatin1Char('0')));
        QVERIFY(QFile::copy(source, path));
        paths << path;
    }
    QVERIFY(QFile::remove(source));

    MainWindow w;
    w.resize(1280, 780);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.appendPaths(paths);
    QTRY_COMPARE_WITH_TIMEOUT(w.tracks().size(), 200, 10000);
    auto *table = w.findChild<QTableView *>();
    auto *cards = w.findChild<TrackListDelegate *>();
    QVERIFY(table && cards);

    // Se baja del principio al final sin dar tiempo a leer nada.
    cards->clearThumbnails();
    for (int row = 0; row < 200; row += 10) {
        table->scrollTo(table->model()->index(row, TrackTableModel::ColFile), QAbstractItemView::PositionAtTop);
        table->viewport()->repaint();
    }
    table->scrollToBottom();
    table->viewport()->repaint();
    // Solo se leen las que quedan a la vista, no las que se dejaron atras.
    QTRY_COMPARE_WITH_TIMEOUT(cards->pendingThumbnails(), 0, 5000);
    const int visible = table->viewport()->height() / table->rowHeight(0) + 2;
    QVERIFY(cards->cachedThumbnails() > 0);
    QVERIFY2(cards->cachedThumbnails() <= visible, qPrintable(QString::number(cards->cachedThumbnails())));

    // Con las portadas ocultas no se lee ni se guarda ninguna.
    cards->setShowCovers(false);
    table->scrollToTop();
    table->viewport()->repaint();
    QCOMPARE(cards->pendingThumbnails(), 0);
    QCOMPARE(cards->cachedThumbnails(), 0);

    // La preferencia se guarda y se aplica al abrir.
    Settings s = Settings::load();
    QVERIFY(s.listCovers);
    s.listCovers = false;
    s.save();
    {
        MainWindow other;
        QVERIFY(!other.findChild<TrackListDelegate *>()->showCovers());
        SettingsDialog dlg(Settings::load());
        auto *check = dlg.findChild<QCheckBox *>(QStringLiteral("listCoversCheck"));
        QVERIFY(check && !check->isChecked());
        check->setChecked(true);
        QVERIFY(dlg.settings().listCovers);
    }
    s.listCovers = true;
    s.save();
}

void TestGui::emptyCoverOutline()
{
    MainWindow w;
    auto *cover = w.findChild<QLabel *>(QStringLiteral("coverPreview"));
    QVERIFY(cover);
    // El borde lo dibuja la portada: sin hoja de estilo que herede el lapiz.
    QVERIFY(cover->styleSheet().isEmpty());
    auto *label = dynamic_cast<CoverLabel *>(cover);
    QVERIFY(label && label->isOutlined());
}

void TestGui::repeatedUseKeepsObjectCount()
{
    // Un objeto que cuelga de la ventana y no se borra no lo ve el detector de
    // fugas (se libera al cerrar), pero aqui hace crecer la cuenta.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QStringList paths { copyFixture(QStringLiteral("Lemon.flac"), dir.path()),
                              copyFixture(QStringLiteral("hanani.mp3"), dir.path()) };
    MainWindow w;
    w.resize(1280, 780);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.appendPaths(paths);
    auto *table = w.findChild<QTableView *>();
    QVERIFY(table);

    const auto cycle = [&]() {
        for (int row = 0; row < 2; ++row) {
            table->selectRow(row);
            table->viewport()->repaint();
            QTest::qWait(20);
        }
        QTimer closer;
        closer.setInterval(10);
        QObject::connect(&closer, &QTimer::timeout, []() {
            if (auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
                dlg->reject();
        });
        closer.start();
        QMetaObject::invokeMethod(&w, "onSettings", Qt::DirectConnection);
        closer.stop();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    };
    const auto count = [&]() {
        return w.findChildren<QObject *>().size() + QApplication::topLevelWidgets().size();
    };
    for (int i = 0; i < 3; ++i)
        cycle(); // lo que se crea una sola vez
    const auto before = count();
    for (int i = 0; i < 20; ++i)
        cycle();
    QVERIFY2(count() <= before + 5, qPrintable(QStringLiteral("%1 -> %2").arg(before).arg(count())));
}

void TestGui::deleteKeyInSettingsLists()
{
    Settings s = Settings::load();
    s.confirmRemoveFromList = true;
    s.preferredNames = { QStringLiteral("Aimer"), QStringLiteral("LiSA"), QStringLiteral("Yorushika") };
    SettingsDialog dlg(s);
    dlg.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dlg));
    auto *tabs = dlg.findChild<QTabWidget *>();
    auto *names = dlg.findChild<QListWidget *>(QStringLiteral("preferredNamesList"));
    auto *table = dlg.findChild<QTableWidget *>(QStringLiteral("correctionsTable"));
    auto *ask = dlg.findChild<QCheckBox *>(QStringLiteral("confirmRemoveCheck"));
    QVERIFY(tabs && names && table && ask);
    QVERIFY(dlg.findChild<QPushButton *>(QStringLiteral("addNameButton"))->property("accent").toBool());

    for (int i = 0; i < tabs->count(); ++i) {
        if (tabs->widget(i)->isAncestorOf(names))
            tabs->setCurrentIndex(i);
    }
    names->setFocus();
    names->setCurrentRow(0, QItemSelectionModel::ClearAndSelect);
    RemoveDialogAuto answer;
    // Sin gestor de ventanas, el foco no vuelve solo al cerrar el aviso.
    const auto press = [&dlg](QWidget *list) {
        dlg.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&dlg));
        list->setFocus();
        QTest::keyClick(list, Qt::Key_Delete);
    };
    // Al cancelar no se quita nada.
    answer.rejectMode = true;
    press(names);
    QCOMPARE(answer.count, 1);
    QCOMPARE(names->count(), 3);
    QTest::qWait(100);
    // Al aceptar se quita y, con la casilla, no vuelve a preguntar.
    answer.rejectMode = false;
    answer.checkDontAsk = true;
    press(names);
    QCOMPARE(answer.count, 2);
    QCOMPARE(names->count(), 2);
    QVERIFY(!ask->isChecked());
    names->setCurrentRow(0, QItemSelectionModel::ClearAndSelect);
    press(names);
    QCOMPARE(answer.count, 2);
    QCOMPARE(names->count(), 1);

    // Correcciones: lo mismo, con la pregunta activada otra vez.
    ask->setChecked(true);
    answer.checkDontAsk = false;
    for (int i = 0; i < tabs->count(); ++i) {
        if (tabs->widget(i)->isAncestorOf(table))
            tabs->setCurrentIndex(i);
    }
    dlg.findChild<QPushButton *>(QStringLiteral("addCorrectionButton"))->click();
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape); // cierra el editor
    const int rows = table->rowCount();
    table->setFocus();
    table->selectRow(0);
    QTest::qWait(100);
    press(table);
    QCOMPARE(answer.count, 3);
    QCOMPARE(table->rowCount(), rows - 1);

    // Un aviso de un solo boton lo muestra como principal.
    QMessageBox box(QMessageBox::Information, QStringLiteral("t"), QStringLiteral("x"), QMessageBox::Ok);
    box.show();
    QVERIFY(box.button(QMessageBox::Ok)->property("accent").toBool());
}

void TestGui::trackLetterIndex()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = copyFixture(QStringLiteral("Lemon.flac"), dir.path());
    const QStringList titles { QStringLiteral("Álbum"), QStringLiteral("Zeta"), QStringLiteral("99"),
                               QStringLiteral("ひかり"), QStringLiteral("夜"), QStringLiteral("Ночь"),
                               QStringLiteral("봄"), QStringLiteral("Øre") };
    QStringList paths;
    for (int i = 0; i < 64; ++i) {
        const QString path = dir.filePath(QStringLiteral("%1.flac").arg(i, 2, 10, QLatin1Char('0')));
        QVERIFY(QFile::copy(source, path));
        TrackFields fields;
        QString err;
        QVERIFY(TagIO::read(path, QStringLiteral("flac"), &fields, &err));
        fields.title = titles.at(i % titles.size());
        QVERIFY(TagIO::write(path, QStringLiteral("flac"), fields, &err));
        paths << path;
    }

    MainWindow w;
    w.resize(1280, 780);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.appendPaths(paths);
    QTRY_COMPARE_WITH_TIMEOUT(w.tracks().size(), 64, 10000);
    auto *table = w.findChild<QTableView *>();
    auto *index = static_cast<LetterIndex *>(w.findChild<QWidget *>(QStringLiteral("trackIndex")));
    QVERIFY(table && index);
    QTest::qWait(20);
    QVERIFY(!index->isVisible()); // en orden de carga no hay letras

    table->sortByColumn(TrackTableModel::ColTitle, Qt::AscendingOrder);
    QTRY_VERIFY(index->isVisible());
    const QString letters = index->letters();
    for (QChar letter : { QChar(0x3042), QChar(0x6F22), QChar(0x042F), QChar(0xD55C) })
        QVERIFY2(letters.contains(letter), qPrintable(letters));
    QVERIFY(letters.startsWith(QStringLiteral("#AB")));

    const auto titleAt = [table](int row) {
        return table->model()->index(row, TrackTableModel::ColTitle).data().toString();
    };
    const auto click = [index](QChar letter) {
        QTest::mouseClick(index, Qt::LeftButton, {}, index->letterRect(letter).center());
    };
    for (QChar letter : { QChar(0x6F22), QChar(u'A'), QChar(0x042F), QChar(u'O') }) {
        click(letter);
        const int row = table->currentIndex().row();
        QCOMPARE(LetterIndex::letterOf(titleAt(row)), letter);
        QCOMPARE(index->currentLetter(), letter);
    }
    // La letra sigue al desplazamiento, no a la seleccion.
    table->scrollToTop();
    table->selectRow(0);
    for (int row : { 20, 40, 10 }) {
        table->scrollTo(table->model()->index(row, TrackTableModel::ColFile),
                        QAbstractItemView::PositionAtTop);
        QCOMPARE(index->currentLetter(), LetterIndex::letterOf(titleAt(row)));
    }
    const QChar shown = index->currentLetter();
    table->selectionModel()->setCurrentIndex(table->model()->index(12, TrackTableModel::ColFile),
                                             QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    QCOMPARE(index->currentLetter(), shown);
    // Al llegar al final, la de la ultima fila.
    table->scrollToBottom();
    QCOMPARE(index->currentLetter(), LetterIndex::letterOf(titleAt(63)));

    table->sortByColumn(TrackTableModel::ColTitle, Qt::DescendingOrder);
    QTRY_VERIFY(index->letters().endsWith(QStringLiteral("BA#")));

    table->sortByColumn(-1, Qt::AscendingOrder);
    QTRY_VERIFY(!index->isVisible());
}

void TestGui::sortColumnsAndClickCover()
{
    QTemporaryDir dir;
    const QString a = copyFixture(QStringLiteral("Lemon.flac"), dir.path());
    const QString b = copyFixture(QStringLiteral("hanani.mp3"), dir.path());
    const QString c = copyFixture(QStringLiteral("yoru_ni_kakeru.mp3"), dir.path());
    QVERIFY(!a.isEmpty() && !b.isEmpty() && !c.isEmpty());

    MainWindow w;
    w.resize(1340, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.appendPaths({ c, a, b });

    auto *table = w.findChild<QTableView *>();
    QVERIFY(table);
    QAbstractItemModel *model = table->model();
    const auto names = [model]() {
        QStringList out;
        for (int row = 0; row < model->rowCount(); ++row)
            out << model->index(row, 1).data().toString();
        return out;
    };
    // Sin pulsar nada se respeta el orden de carga.
    const QStringList loaded = { QStringLiteral("yoru_ni_kakeru.mp3"), QStringLiteral("Lemon.flac"),
                                 QStringLiteral("hanani.mp3") };
    QCOMPARE(names(), loaded);

    // Las flechas de los campos numericos suben y bajan el valor.
    auto *up = w.findChild<QToolButton *>(QStringLiteral("stepUp"));
    auto *down1 = w.findChild<QToolButton *>(QStringLiteral("stepDown"));
    QVERIFY(up && down1);
    auto *year = up->parentWidget()->findChild<QSpinBox *>();
    QVERIFY(year);
    table->selectionModel()->setCurrentIndex(model->index(0, 0),
        QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    const int yearBefore = year->value();
    year->setValue(0);
    up->click();
    QCOMPARE(year->value(), QDate::currentDate().year()); // vacio: año actual
    up->click();
    QCOMPARE(year->value(), QDate::currentDate().year() + 1);
    down1->click();
    QCOMPARE(year->value(), QDate::currentDate().year());
    year->setValue(yearBefore);

    // Menu «Ordenar»: sentido descendente y vuelta al orden de carga.
    table->sortByColumn(1, Qt::AscendingOrder);
    const QStringList byName = names();
    QAction *down = findActionByName(&w, QStringLiteral("actionSortDescending"));
    QVERIFY(down);
    down->trigger();
    QStringList reversed = byName;
    std::reverse(reversed.begin(), reversed.end());
    QCOMPARE(names(), reversed);
    table->sortByColumn(-1, Qt::AscendingOrder);
    QCOMPARE(names(), loaded);

    // Seleccion explicita: selectRow() depende de las teclas que dejen pulsadas
    // otras pruebas.
    table->selectionModel()->setCurrentIndex(model->index(1, 0),
        QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows); // Lemon.flac
    // Las columnas se pulsan en la vista de tabla (menu Ver).
    QAction *tableView = findActionByName(&w, QStringLiteral("actionTableView"));
    QVERIFY(tableView);
    tableView->setChecked(true);
    QCoreApplication::processEvents();
    QHeaderView *header = table->horizontalHeader();
    const auto clickColumn = [header](int column) {
        QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier,
                          QPoint(header->sectionViewportPosition(column) + header->sectionSize(column) / 2,
                                 header->height() / 2));
    };
    const QStringList ascending = { QStringLiteral("hanani.mp3"), QStringLiteral("Lemon.flac"),
                                    QStringLiteral("yoru_ni_kakeru.mp3") };
    clickColumn(1);
    QCOMPARE(names(), ascending);
    // La seleccion y el editor siguen a la misma pista.
    QCOMPARE(table->selectionModel()->currentIndex().siblingAtColumn(1).data().toString(),
             QStringLiteral("Lemon.flac"));
    auto *title = w.findChild<QLineEdit *>(QStringLiteral("edit_title"));
    QVERIFY(title);
    QCOMPARE(title->text(), model->index(1, 2).data().toString());

    clickColumn(1);
    QStringList descending = ascending;
    std::reverse(descending.begin(), descending.end());
    QCOMPARE(names(), descending);

    // Clic en la portada: se abre el selector de imagen.
    auto *cover = w.findChild<QLabel *>(QStringLiteral("coverPreview"));
    QVERIFY(cover);
    QCOMPARE(cover->cursor().shape(), Qt::PointingHandCursor);
    bool opened = false;
    QTimer::singleShot(200, &w, [&opened]() {
        if (auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget())) {
            opened = true;
            dialog->reject();
        }
    });
    QTest::mouseClick(cover, Qt::LeftButton);
    QTRY_VERIFY(opened);

    // Vuelve a la lista de dos lineas: el ajuste se guarda.
    tableView->setChecked(false);
    QVERIFY(header->isHidden());
}

void TestGui::compactEditorPanel()
{
    QTemporaryDir dir;
    const QString a = copyFixture(QStringLiteral("Lemon.flac"), dir.path());
    const QString b = copyFixture(QStringLiteral("hanani.mp3"), dir.path());
    QVERIFY(!a.isEmpty() && !b.isEmpty());

    MainWindow w;
    w.resize(1340, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.appendPaths({ a, b });

    auto *table = w.findChild<QTableView *>();
    auto *panel = w.findChild<QWidget *>(QStringLiteral("editorPanel"));
    auto *close = w.findChild<QToolButton *>(QStringLiteral("closeEditorPanel"));
    auto *title = w.findChild<QLineEdit *>(QStringLiteral("edit_title"));
    QVERIFY(table && panel && close && title);
    // Ancho suficiente: editor al lado de la lista, sin boton de cerrar.
    QTRY_VERIFY(panel->isVisible());
    QVERIFY(!close->isVisible());

    w.resize(900, 700);
    QTRY_VERIFY(!panel->isVisible()); // toda la ventana para la lista

    const auto clickRow = [table](int row) {
        const QModelIndex index = table->model()->index(row, 1);
        QTest::mouseClick(table->viewport(), Qt::LeftButton, Qt::NoModifier,
                          table->visualRect(index).center());
    };
    clickRow(1);
    QTRY_VERIFY(panel->isVisible());
    QVERIFY(close->isVisible());
    QCOMPARE(title->text(), table->model()->index(1, 2).data().toString());

    close->click();
    QVERIFY(!panel->isVisible());
    clickRow(0);
    QVERIFY(panel->isVisible());
    QCOMPARE(title->text(), table->model()->index(0, 2).data().toString());

    w.resize(1340, 820);
    QTRY_VERIFY(!close->isVisible());
    QVERIFY(panel->isVisible());
}

QTEST_MAIN(TestGui)
#include "tst_gui.moc"
