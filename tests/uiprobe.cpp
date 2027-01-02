// Utilidad de desarrollo: arranca la ventana principal con la plataforma
// "offscreen", carga las rutas indicadas y guarda una captura PNG.
// Uso: mm_uiprobe <salida.png> [archivos o carpetas...]
// Variable PROBE_CONVERT=1: pulsa "Convertir a romaji" (modo revisión) antes
// de capturar. Variable PROBE_ACTION=<nombre de slot>: invoca ese slot.
#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QJsonDocument>
#include <QPixmap>
#include <QStyleFactory>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>

#include <cstdio>
#include <cstdlib>

#include "app/AppPaths.h"
#include "musicbrainz/MusicBrainzParser.h"
#include "ui/MainWindow.h"
#include "ui/MusicBrainzDialog.h"
#include "ui/SaveDialog.h"

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("MetaMusicEditor"));
    QApplication::setApplicationName(QStringLiteral("MetaMusicEditor"));
    QApplication::setApplicationVersion(QStringLiteral(APP_VERSION));
    QApplication::setApplicationDisplayName(QStringLiteral("MetaMusic Editor"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/app.png")));
    if (QStyle *fusion = QStyleFactory::create(QStringLiteral("Fusion")))
        QApplication::setStyle(fusion);
    {
        QFont font = QApplication::font();
        QStringList families = font.families();
        if (families.isEmpty() && !font.family().isEmpty())
            families << font.family();
        for (const QString &f : { QStringLiteral("Segoe UI"), QStringLiteral("Yu Gothic UI"),
                                  QStringLiteral("Meiryo"), QStringLiteral("MS Gothic"),
                                  QStringLiteral("Noto Sans CJK JP"), QStringLiteral("Noto Sans JP") }) {
            if (!families.contains(f))
                families << f;
        }
        font.setFamilies(families);
        QApplication::setFont(font);
    }

    QObject::connect(&app, &QCoreApplication::aboutToQuit, []() {
        fprintf(stderr, "[probe] aboutToQuit\n");
        fflush(stderr);
    });

    static QTemporaryDir config; // no toca los ajustes del usuario
    AppPaths::setConfigDirOverride(config.path());

    MainWindow w;
    w.resize(1340, 820);
    w.show();

    const QString out = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("probe.png");

    // Modo demostracion del dialogo de MusicBrainz con un fixture local:
    //   PROBE_MB_DIALOG=<lookup_release.json> [PROBE_MB_TAB=manual] mm_uiprobe salida.png
    if (qEnvironmentVariableIsSet("PROBE_MB_DIALOG")) {
        QFile f(qEnvironmentVariable("PROBE_MB_DIALOG"));
        MbRelease rel;
        if (f.open(QIODevice::ReadOnly))
            rel = MbParse::releaseFromJson(QJsonDocument::fromJson(f.readAll()).object());
        const QList<MbTrack> flat = rel.flatTracks();
        MbGroup group;
        for (int i = 0; i < flat.size(); ++i) {
            TrackFields tf;
            tf.title = flat.at(i).title;
            tf.artist = QStringLiteral("米津玄師");
            tf.album = QStringLiteral("STRAY SHEEP");
            tf.albumArtist = QStringLiteral("米津玄師");
            group.rows << i;
            group.local << tf;
            group.durationsMs << flat.at(i).lengthMs;
        }
        group.album = QStringLiteral("STRAY SHEEP");
        group.albumArtist = QStringLiteral("米津玄師");
        group.artist = QStringLiteral("米津玄師");
        group.title = flat.isEmpty() ? QString() : flat.first().title;
        group.isAlbum = true;

        MbCandidate cand;
        cand.source = MbCandidate::Source::ReleaseSearch;
        cand.release = rel;
        cand.score = 1.0;
        cand.detailsLoaded = true;
        MbGroupResult res;
        res.group = group;
        res.candidates << cand;
        res.autoConfident = false;

        const QString tab = qEnvironmentVariable("PROBE_MB_TAB", QStringLiteral("auto"));
        MusicBrainzDialog dlg({ res }, nullptr, nullptr, MbOptions{},
                              [](const MbGroup &, const MbCandidate &) { return true; }, &w);
        if (QTabWidget *tabs = dlg.findChild<QTabWidget *>())
            tabs->setCurrentIndex(tab == QLatin1String("manual") ? 1 : 0);
        dlg.show();
        QTimer::singleShot(500, &dlg, [&dlg, &app, out]() {
            const QPixmap pm = dlg.grab();
            const bool ok = pm.save(out);
            fprintf(stderr, "captura dialogo %s -> %s (%dx%d)\n", ok ? "guardada" : "FALLÓ",
                    out.toLocal8Bit().constData(), pm.width(), pm.height());
            fflush(stderr);
            if (qEnvironmentVariableIsSet("PROBE_HARD_EXIT")) {
                fflush(stdout);
                std::exit(0);
            }
            app.exit(0);
        });
        return app.exec();
    }

    // Demostracion del dialogo de guardado con datos de ejemplo.
    if (qEnvironmentVariableIsSet("PROBE_SAVE_DIALOG")) {
        ExportPreviewEntry e1;
        e1.sourcePath = QStringLiteral("C:/Música/yoru ni kakeru.mp3");
        e1.fields.title = QStringLiteral("Yoru ni Kakeru");
        e1.fields.artist = QStringLiteral("Kenshi Yonezu");
        e1.fields.album = QStringLiteral("STRAY SHEEP");
        e1.fields.track = 1;
        ExportPreviewEntry e2 = e1;
        e2.sourcePath = QStringLiteral("C:/Música/Lemon.flac");
        e2.fields.title = QStringLiteral("Lemon");
        e2.fields.track = 2;
        ExportPreviewEntry e3 = e1;
        e3.sourcePath = QStringLiteral("C:/Música/感電.mp3");
        e3.fields.title = QStringLiteral("Kanden");
        e3.fields.track = 3;
        ExportNaming init;
        init.outputFolder = QStringLiteral("C:/Música/Convertidos");
        SaveDialog dlg(init, { e1, e2, e3 },
                       QStringLiteral("C:/Música/Convertidos/Kenshi Yonezu/STRAY SHEEP"), &w);
        dlg.show();
        QTimer::singleShot(400, &dlg, [&dlg, &app, out]() {
            const QPixmap pm = dlg.grab();
            const bool ok = pm.save(out);
            fprintf(stderr, "captura dialogo guardar %s -> %s (%dx%d)\n", ok ? "guardada" : "FALLÓ",
                    out.toLocal8Bit().constData(), pm.width(), pm.height());
            fflush(stderr);
            if (qEnvironmentVariableIsSet("PROBE_HARD_EXIT")) {
                fflush(stdout);
                std::exit(0);
            }
            app.exit(0);
        });
        return app.exec();
    }

    QStringList paths;
    for (int i = 2; i < argc; ++i)
        paths << QString::fromLocal8Bit(argv[i]);
    if (!paths.isEmpty())
        w.appendPaths(paths);

    QTimer::singleShot(400, &w, [&w, &app, out]() {
        fprintf(stderr, "[probe] timer 400: inicio\n");
        if (qEnvironmentVariableIsSet("PROBE_CONVERT"))
            QMetaObject::invokeMethod(&w, "onConvertClicked", Qt::DirectConnection);
        fprintf(stderr, "[probe] tras onConvertClicked\n");
        const QString action = qEnvironmentVariable("PROBE_ACTION");
        if (!action.isEmpty())
            QMetaObject::invokeMethod(&w, action.toUtf8().constData(), Qt::DirectConnection);
        fprintf(stderr, "[probe] tras processEvents\n");
        QCoreApplication::processEvents();
        QTimer::singleShot(250, &w, [&w, &app, out]() {
            const QPixmap pm = w.grab();
            const bool ok = pm.save(out);
            fprintf(stderr, "captura %s -> %s (%dx%d)\n", ok ? "guardada" : "FALLÓ",
                    out.toLocal8Bit().constData(), pm.width(), pm.height());
            if (QWidget *modal = QApplication::activeModalWidget())
                fprintf(stderr, "[probe] modal activo: %s\n", modal->metaObject()->className());
            for (QWidget *tl : QApplication::topLevelWidgets()) {
                if (tl->isVisible())
                    fprintf(stderr, "[probe] visible: %s «%s»\n", tl->metaObject()->className(),
                            tl->windowTitle().toUtf8().constData());
            }
            fflush(stderr);
            if (qEnvironmentVariableIsSet("PROBE_HARD_EXIT")) {
                // Utilidad de desarrollo: evita quedarse colgado si un dialogo
                // modal quedo abierto en la plataforma offscreen.
                fflush(stdout);
                std::exit(0);
            }
            fprintf(stderr, "[probe] llamando a quit()\n");
            fflush(stderr);
            QCoreApplication::quit();
            fprintf(stderr, "[probe] tras quit()\n");
            fflush(stderr);
        });
    });

    const int rc = app.exec();
    fprintf(stderr, "exec devolvio %d\n", rc);
    fflush(stderr);
    return rc;
}
