#include "window.h"
#include "motion.h"
#include "builder.h"
#include "diagnostics.h"
#include "storage.h"
#include "zipimport.h"
#include <QTranslator>
#include <memory>

namespace
{
int batch(QString source, const QString &output)
{
    QTextStream log(stderr);
    Project p;
    QString error;
    QFileInfo file(source);
    if (!file.exists() || source.isEmpty())
        error = "Укажите папку проекта, .sarh, .md или .zip.";
    else if (file.isDir()) {
        p.root = file.absoluteFilePath();
        p.pdf.title = file.fileName();
        error = importMarkdown(p.pages, findMarkdown(p.root));
    } else if (source.endsWith(".sarh", Qt::CaseInsensitive))
        error = loadProject(p, file.absoluteFilePath());
    else {
        QStringList files;
        if (source.endsWith(".zip", Qt::CaseInsensitive))
            files = importZip(file.absoluteFilePath(), &error);
        else
            files << file.absoluteFilePath();
        if (error.isEmpty())
            error = importMarkdown(p.pages, files);
        p.pdf.title = file.completeBaseName();
    }
    if (!output.endsWith(".pdf", Qt::CaseInsensitive))
        error = "Имя результата должно оканчиваться на .pdf";
    if (!error.isEmpty()) {
        log << error << Qt::endl;
        return 2;
    }
    auto deps = checkDependencies(p.pdf.graphs, p.pdf.index);
    for (const auto &dep : deps)
        if (!dep.available && dep.required) {
            log << dep.name << " — " << dep.detail << "\n" << installCommand(deps) << Qt::endl;
            return 3;
        }
    std::atomic_bool stop{false};
    auto result =
        buildPdf(p, QFileInfo(output).absoluteFilePath(), dataPath("assets/fonts"), stop,
                 [&log](int progress, const QString &line) { log << progress << "% " << line << Qt::endl; });
    log << result.message << Qt::endl;
    return result.ok ? 0 : 1;
}
} // namespace
int main(int argc, char **argv)
{
    for (int i = 1; i < argc; ++i)
        if ((QByteArray(argv[i]) == "--build" || QByteArray(argv[i]) == "--check" ||
             QByteArray(argv[i]) == "--help" || QByteArray(argv[i]) == "--version") &&
            qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
            qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    app.setApplicationName("sarh");
    app.setApplicationDisplayName("SARH");
    app.setApplicationVersion(SARH_VERSION);
    app.setStyle("Fusion");
    QTranslator ru;
    if (ru.load("qtbase_ru", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(&ru);
    loadFonts();
    app.setWindowIcon(QIcon(dataPath("assets/sarh.svg")));
    QCommandLineParser parser;
    parser.setApplicationDescription("Сборка PDF из исходников и Markdown");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument("проект", "Папка исходников, .sarh, MD или ZIP", "[проект]");
    parser.addOption({"check", "Проверить компоненты"});
    parser.addOption({"build", "Собрать без окна. При успехе существующий PDF будет заменён.", "файл.pdf"});
    parser.addOption({"no-splash", "Пропустить заставку при запуске"});
    parser.process(app);
    if (parser.isSet("check")) {
        QTextStream out(stdout);
        auto deps = checkDependencies(false, true);
        out << systemName() << Qt::endl;
        bool ok = true;
        for (auto dep : deps) {
            out << dep.name << " — " << dep.detail << Qt::endl;
            if (!dep.available)
                out << installCommand(dep) << Qt::endl;
            if (dep.required && !dep.available)
                ok = false;
        }
        return ok ? 0 : 3;
    }
    QString path = parser.positionalArguments().value(0);
    if (parser.isSet("build"))
        return batch(path, parser.value("build"));
    Preferences prefs;
    prefs.read();
    std::unique_ptr<Window> window;
    auto open = [&] {
        window = std::make_unique<Window>(path);
        window->show();
    };
    if (prefs.motion && prefs.splash && !parser.isSet("no-splash")) {
        setTheme(prefs);
        auto *splash = new Splash;
        QObject::connect(splash, &Splash::finished, &app, [&, splash] {
            splash->deleteLater();
            open();
        });
        splash->start();
    } else {
        open();
    }
    return app.exec();
}
