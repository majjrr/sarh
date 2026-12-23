#include "diagnostics.h"

#include <QFile>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QtTest/QTest>

class DiagnosticsTest : public QObject {
    Q_OBJECT
    QByteArray path;
    QTemporaryDir bin;

private slots:
    void init()
    {
        QVERIFY(bin.isValid());
        path = qgetenv("PATH");
        QVERIFY(qputenv("PATH", bin.path().toLocal8Bit()));
    }
    void cleanup() { qputenv("PATH", path); }

    void noTools()
    {
        QVERIFY(!systemName().isEmpty());
        auto deps = checkDependencies(false, false);
        QVERIFY(!deps.isEmpty());
        for (const auto &dep : deps) {
            QVERIFY(!dep.available);
            QVERIFY(!dep.detail.isEmpty());
        }
        const QString command = installCommand(deps);
        if (QSysInfo::productType() == "fedora")
            QVERIFY(command.startsWith("sudo dnf install "));
        else if (QSysInfo::productType() == "ubuntu" || QSysInfo::productType() == "debian")
            QVERIFY(command.startsWith("sudo apt install "));
        else {
            QVERIFY(command.isEmpty());
            return;
        }
        QVERIFY(command.contains("doxygen"));
        QCOMPARE(command.count("texlive-xetex"), 1);
        QVERIFY(command.contains("cyrillic"));
        QVERIFY(!command.contains("graphviz"));
        QVERIFY(!command.contains("poppler-utils"));
        QVERIFY(installCommand(deps, true).contains("poppler-utils"));
        const auto all = checkDependencies(true, true);
        QVERIFY(installCommand(all).contains("graphviz"));
        for (const auto &dep : all) {
            if (dep.name == "MakeIndex")
                QVERIFY(dep.required);
            if (dep.name == "Doxywizard") {
                QVERIFY(!dep.required);
                const QString package = QSysInfo::productType() == "fedora"
                    ? "doxygen-doxywizard" : "doxygen-gui";
                QVERIFY(installCommand(dep).endsWith(package));
            }
        }
    }

    void onlyOneStyleMissing()
    {
        QFile fake(bin.filePath("kpsewhich"));
        QVERIFY(fake.open(QIODevice::WriteOnly));
        fake.write("#!/bin/sh\nfor file do\n"
                   "  if [ \"$file\" != russianb.ldf ]; then echo /tex/\"$file\"; fi\n"
                   "done\nexit 1\n");
        fake.close();
        QVERIFY(fake.setPermissions(QFile::ReadOwner | QFile::ExeOwner));
        const auto deps = checkDependencies(false, false);
        for (const auto &dep : deps) {
            if (dep.name == "Модули TeX Live") {
                QVERIFY(!dep.available);
                QVERIFY(dep.detail.contains("russianb.ldf"));
                QCOMPARE(dep.packages.size(), 1);
                QVERIFY(dep.packages.first().contains("cyrillic"));
                return;
            }
        }
        QFAIL("No TeX module check");
    }

    void availableTools()
    {
        auto dep = Dependency{"Office", "ready", true, true, {"office"}};
        QVERIFY(installCommand(dep).isEmpty());
        QVERIFY(installCommand(QList<Dependency>{}).isEmpty());
    }

    void packagedStack()
    {
        if (!qEnvironmentVariableIsSet("SARH_VERIFY_DEPS"))
            QSKIP("Set SARH_VERIFY_DEPS=1 to check the release dependencies.");
        QVERIFY(qputenv("PATH", path));
        const auto deps = checkDependencies(true, true);
        for (const auto &dep : deps) {
            if (dep.required || dep.packages.contains("poppler-utils"))
                QVERIFY2(dep.available, qPrintable(dep.name + " " + dep.detail));
        }
        QVERIFY(installCommand(deps).isEmpty());
    }
};

QTEST_GUILESS_MAIN(DiagnosticsTest)
#include "test_diagnostics.moc"
