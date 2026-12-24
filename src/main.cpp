#include "window.h"
#include "motion.h"
#include "publish.h"
#include "layouttools.h"
#include "odtimport.h"
#include "diagnostics.h"
#include "storage.h"
#include "zipimport.h"
#include <QTranslator>
#include <memory>

namespace
{
int batch(QString source, const QString &output, const QCommandLineParser &parser)
{
    QTextStream log(stderr);
    Project p;
    QString error;
    QFileInfo file(source);
    const bool apiOnly = parser.isSet("api-only");
    const bool writer = parser.isSet("writer") || parser.isSet("template");
    if (!file.exists() || source.isEmpty())
        error = "Укажите папку проекта, .sarh, .md или .zip.";
    else if (file.isDir()) {
        p.root = file.absoluteFilePath();
        p.pdf.title = file.fileName();
        if (!apiOnly)
            error = importMarkdown(p.pages, findMarkdown(p.root));
    } else if (source.endsWith(".sarh", Qt::CaseInsensitive))
        error = loadProject(p, file.absoluteFilePath());
    else if (source.endsWith(".odt", Qt::CaseInsensitive)) {
        error = importOdt(p.pages, file.absoluteFilePath());
        p.pdf.title = file.completeBaseName();
        applyPreset(p.pdf, false);
        p.pdf.cover = false;
        p.pdf.office = true;
    } else {
        QStringList files;
        if (source.endsWith(".zip", Qt::CaseInsensitive))
            files = importZip(file.absoluteFilePath(), &error);
        else
            files << file.absoluteFilePath();
        if (error.isEmpty())
            error = importMarkdown(p.pages, files);
        p.pdf.title = file.completeBaseName();
    }
    if (writer) {
        if (!p.pdf.office)
            applyPreset(p.pdf, false);
        if (parser.isSet("template"))
            p.pdf.officeTemplate = QFileInfo(parser.value("template")).absoluteFilePath();
    }
    if (parser.isSet("no-api"))
        p.pdf.api = false;
    if (error.isEmpty() && apiOnly) {
        if (writer || parser.isSet("no-api") || p.root.isEmpty())
            error = "Для --api-only нужна папка исходников или .sarh с кодом. Уберите --writer и --no-api.";
        else {
            p.pdf.office = false;
            p.pdf.api = true;
            p.pdf.coverStyle = "project";
            p.pdf.report = "ДОКУМЕНТАЦИЯ КОДА";
            p.pages.clear();
            const auto readme = QDir(p.root).filePath("README.md");
            if (QFileInfo(readme).isFile())
                error = importMarkdown(p.pages, {readme});
        }
    }
    if (customTeX(p) && !parser.isSet("allow-tex"))
        error = "Проект содержит собственный код XeLaTeX. Проверьте шаблоны и добавьте --allow-tex для "
                "доверенного проекта.";
    if (p.pdf.office && QFileInfo(source) == QFileInfo(officePath(output)))
        error = "Укажите другое имя, чтобы сохранить исходный документ Writer.";
    if (!output.endsWith(".pdf", Qt::CaseInsensitive))
        error = "Имя результата должно оканчиваться на .pdf";
    if (!error.isEmpty()) {
        log << error << Qt::endl;
        return 2;
    }
    auto deps = projectDependencies(p);
    for (const auto &dep : deps)
        if (!dep.available && dep.required) {
            log << dep.name << " — " << dep.detail << "\n" << installCommand(deps) << Qt::endl;
            return 3;
        }
    std::atomic_bool stop{false};
    auto result = buildDocuments(
        p, QFileInfo(output).absoluteFilePath(), dataPath("assets/fonts"), stop,
        [&log](int progress, const QString &line) { log << progress << "% " << line << Qt::endl; });
    log << result.message << Qt::endl;
    return result.ok ? 0 : 1;
}
} // namespace
int main(int argc, char **argv)
{
    for (int i = 1; i < argc; ++i)
        if ((QByteArray(argv[i]) == "--build" || QByteArray(argv[i]) == "--check" ||
             QByteArray(argv[i]) == "--cmake" || QByteArray(argv[i]) == "--help" ||
             QByteArray(argv[i]) == "--version") &&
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
    parser.setApplicationDescription("Отчёт Writer и документация Doxygen из исходников, Markdown и ODT");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument("проект", "Папка исходников, .sarh, MD, ODT или ZIP", "[проект]");
    parser.addOption({"check", "Проверить компоненты"});
    parser.addOption({"build", "Собрать без окна. При успехе существующий PDF будет заменён.", "файл.pdf"});
    parser.addOption({"writer", "Создать ODT и PDF в режиме Writer."});
    parser.addOption({"template", "Использовать стили документа Writer.", "файл.ott"});
    parser.addOption({"no-api", "Не включать документацию кода."});
    parser.addOption({"api-only", "Только документация кода с README.md из корня проекта."});
    parser.addOption({"allow-tex", "Разрешить доверенные пользовательские шаблоны TeX."});
    parser.addOption({"cmake", "Вывести готовую цель CMake.", "api|report|html"});
    parser.addOption({"no-splash", "Пропустить заставку при запуске"});
    parser.process(app);
    if (parser.isSet("cmake")) {
        int n = QStringList{"api", "report", "html"}.indexOf(parser.value("cmake"));
        if (n < 0)
            return 2;
        QTextStream(stdout) << cmakeExample(n, true) << Qt::flush;
        return 0;
    }
    if (parser.isSet("check")) {
        QTextStream out(stdout);
        Project p;
        p.pdf.office = parser.isSet("writer");
        auto deps = projectDependencies(p);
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
        return batch(path, parser.value("build"), parser);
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
