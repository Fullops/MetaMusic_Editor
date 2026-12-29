#include <QtTest>

#include <QAbstractItemModel>
#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QLineEdit>
#include <QTableView>
#include <QTemporaryDir>
#include <QTimer>

#include "app/AppPaths.h"
#include "app/Settings.h"
#include "core/TagIO.h"
#include "core/TrackFields.h"
#include "ui/MainWindow.h"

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

QAction *findActionByPrefix(QWidget *w, const QString &prefix)
{
    for (QAction *a : w->findChildren<QAction *>()) {
        if (a->text().startsWith(prefix))
            return a;
    }
    return nullptr;
}

} // namespace

class TestGui : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void navigationAndDelete();
    void saveTwice();
};

void TestGui::initTestCase()
{
    // Ajustes por defecto para que el dialogo de guardado use sufijo y renombrado.
    QFile::remove(AppPaths::settingsFile());
    QVERIFY2(QFileInfo::exists(audioFixture(QStringLiteral("Lemon.flac"))), "faltan los audios de prueba");
}

void TestGui::navigationAndDelete()
{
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

    // Ctrl+Shift+Tab: anterior (con salto circular). Llega como Key_Backtab.
    QTest::keyClick(table, Qt::Key_Backtab, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(currentRow(), 2);
    QTest::keyClick(table, Qt::Key_Backtab, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(currentRow(), 1);

    // Ctrl+PgDown / Ctrl+PgUp como atajos equivalentes.
    QTest::keyClick(table, Qt::Key_PageDown, Qt::ControlModifier);
    QCOMPARE(currentRow(), 2);
    QTest::keyClick(table, Qt::Key_PageUp, Qt::ControlModifier);
    QCOMPARE(currentRow(), 1);

    // Ctrl+Tab tambien funciona con el foco dentro de un campo del editor.
    auto *titleEdit = w.findChildren<QLineEdit *>().value(0);
    QVERIFY(titleEdit);
    titleEdit->setFocus();
    QCoreApplication::processEvents();
    QTest::keyClick(titleEdit, Qt::Key_Tab, Qt::ControlModifier);
    QCOMPARE(currentRow(), 2);

    // Suprimir mientras se escribe en el editor NO quita la pista de la lista
    // (el cursor se coloca al final para no modificar el texto y que la pista
    // siga sin cambios pendientes).
    QTest::keyClick(titleEdit, Qt::Key_End);
    QTest::keyClick(titleEdit, Qt::Key_Delete);
    QCOMPARE(model->rowCount(), 3);

    // Suprimir en la tabla quita la pista seleccionada (fila 2, hanani.mp3).
    table->setFocus();
    QCoreApplication::processEvents();
    QTest::keyClick(table, Qt::Key_Delete);
    QCOMPARE(model->rowCount(), 2);
    QVERIFY2(QFileInfo::exists(files.at(2)), "Suprimir no debe borrar el archivo del disco");
    // Se selecciona la nueva ultima pista (indice 1).
    QCOMPARE(currentRow(), 1);

    // Seleccion multiple + Suprimir: se quitan las dos y no pregunta (no hay cambios).
    table->selectionModel()->select(model->index(0, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
    QCOMPARE(table->selectionModel()->selectedRows().size(), 2);
    QTest::keyClick(table, Qt::Key_Delete);
    QCOMPARE(model->rowCount(), 0);
    QVERIFY(QFileInfo::exists(files.at(0)));
    QVERIFY(QFileInfo::exists(files.at(1)));
    QVERIFY(!save->isEnabled()); // sin pistas no hay nada que guardar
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
        s.exportFolder = outRoot;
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

    // Convierte en memoria (artista 米津玄師 -> romaji): la pista queda modificada.
    convert->trigger();
    QCoreApplication::processEvents();
    QVERIFY(save->isEnabled());
    QVERIFY2(save->text().contains(QLatin1Char('(')), qPrintable(save->text()));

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
    const QString out1 = outRoot + QStringLiteral("/Yonetsu genshi/STRAY SHEEP/02. Lemon.flac");
    const QString out2 = outRoot + QStringLiteral("/Yonetsu genshi/STRAY SHEEP/02. Lemon (2).flac");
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
    QCOMPARE(saved.exportLastFileDir, QDir::cleanPath(outRoot + QStringLiteral("/Yonetsu genshi/STRAY SHEEP")));

    // El archivo nuevo tiene el artista convertido; el original sigue intacto.
    {
        TrackFields got;
        QVERIFY(TagIO::read(out1, QStringLiteral("flac"), &got));
        QCOMPARE(got.artist, QStringLiteral("Yonetsu genshi"));
        QCOMPARE(got.title, QStringLiteral("Lemon"));
        QCOMPARE(got.track, 2);
    }
    {
        TrackFields original;
        QVERIFY(TagIO::read(src, QStringLiteral("flac"), &original));
        QCOMPARE(original.artist, QStringLiteral("米津玄師"));
    }
}

QTEST_MAIN(TestGui)
#include "tst_gui.moc"
