#include "direnvexport.h"

#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace Direnv::Internal;
using namespace Utils;

class tst_DirenvExport : public QObject
{
    Q_OBJECT

private slots:
    void parseEmptyOutput()
    {
        const Result<EnvironmentItems> items = parseExport("\n");
        QVERIFY(items);
        QVERIFY(items->isEmpty());
    }

    void parseSetAndUnset()
    {
        const Result<EnvironmentItems> items
            = parseExport(R"({"B": "two\nlines", "A": null, "C": ""})");
        QVERIFY(items);
        const EnvironmentItems expected{{"A", "", EnvironmentItem::Unset},
                                        {"B", "two\nlines", EnvironmentItem::SetEnabled},
                                        {"C", "", EnvironmentItem::SetEnabled}};
        QCOMPARE(*items, expected);
    }

    void parseInvalidOutput()
    {
        QVERIFY(!parseExport("direnv: error"));
        QVERIFY(!parseExport("[1, 2]"));
    }

    void revertRestoresTheBase()
    {
        Environment base;
        base.set("KEEP", "1");
        base.set("CHANGED", "old");
        base.set("REMOVED", "gone");
        const EnvironmentItems items{{"CHANGED", "new", EnvironmentItem::SetEnabled},
                                     {"REMOVED", "", EnvironmentItem::Unset},
                                     {"ADDED", "x", EnvironmentItem::SetEnabled}};

        Environment env = base;
        QVERIFY(!isApplied(env, items));
        env.modify(items);
        QVERIFY(isApplied(env, items));
        QCOMPARE(env.value("CHANGED"), "new");
        QVERIFY(!env.hasKey("REMOVED"));

        env.modify(revertItems(base, items));
        QCOMPARE(env.toStringList(), base.toStringList());
    }

    void valueOfIgnoresUnset()
    {
        const EnvironmentItems items{{"A", "", EnvironmentItem::Unset},
                                     {"B", "b", EnvironmentItem::SetEnabled}};
        QCOMPARE(valueOf(items, "A"), QString());
        QCOMPARE(valueOf(items, "B"), "b");
        QCOMPARE(valueOf(items, "C"), QString());
    }

    void differIgnoresBookkeeping()
    {
        const EnvironmentItems a{{"DIRENV_DIFF", "1", EnvironmentItem::SetEnabled},
                                 {"DIRENV_WATCHES", "1", EnvironmentItem::SetEnabled},
                                 {"A", "a", EnvironmentItem::SetEnabled}};
        EnvironmentItems b = a;
        b[0].value = "2";
        b[1].value = "2";
        QVERIFY(!differ(a, b));
        b[2].value = "b";
        QVERIFY(differ(a, b));
        QVERIFY(differ(a, {}));
    }

    void watchNoticesChanges()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const FilePath path = FilePath::fromString(dir.filePath("file"));

        const Watch missing = Watch::capture(path);
        QVERIFY(!missing.exists);
        QVERIFY(!missing.isOutdated());

        QFile file(path.toFSPathString());
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QVERIFY(missing.isOutdated());

        const Watch created = Watch::capture(path);
        QVERIFY(created.exists);
        QVERIFY(!created.isOutdated());

        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(created.modified.addSecs(60), QFileDevice::FileModificationTime));
        file.close();
        QVERIFY(created.isOutdated());

        QVERIFY(file.remove());
        QVERIFY(created.isOutdated());
    }

    void decodeInvalidWatches()
    {
        QVERIFY(decodeWatches({}).isEmpty());
        QVERIFY(decodeWatches("not base64 and not zlib").isEmpty());
    }

    /** Runs the real direnv, so that a change of its output format is noticed. */
    void exportOfRealDirenv()
    {
        const QString direnv = QStandardPaths::findExecutable("direnv");
        if (direnv.isEmpty())
            QSKIP("direnv is not installed");

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString project = dir.filePath("project");
        QVERIFY(QDir().mkpath(project));
        QFile envrc(project + "/.envrc");
        QVERIFY(envrc.open(QIODevice::WriteOnly));
        envrc.write("export TST_DIRENV_SET=value\nunset TST_DIRENV_UNSET\nwatch_file extra.txt\n");
        envrc.close();

        // direnv keeps the list of allowed files below these directories. Pointing
        // them into the temporary directory leaves the files of the user untouched.
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("HOME", dir.path());
        env.insert("XDG_DATA_HOME", dir.filePath("data"));
        env.insert("XDG_CONFIG_HOME", dir.filePath("config"));
        env.insert("XDG_CACHE_HOME", dir.filePath("cache"));
        env.insert("TST_DIRENV_UNSET", "1");
        for (const QString &name : env.keys()) {
            if (name.startsWith("DIRENV_"))
                env.remove(name);
        }

        const auto run = [&](const QStringList &args, QByteArray *out) {
            QProcess process;
            process.setProcessEnvironment(env);
            process.setWorkingDirectory(project);
            process.start(direnv, args);
            if (!process.waitForFinished())
                return false;
            *out = process.readAllStandardOutput();
            return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
        };

        QByteArray out;
        QVERIFY2(!run({"export", "json"}, &out), "a .envrc that is not allowed must fail");
        QVERIFY(run({"allow"}, &out));
        QVERIFY(run({"export", "json"}, &out));

        const Result<EnvironmentItems> items = parseExport(out);
        QVERIFY(items);
        QCOMPARE(valueOf(*items, "TST_DIRENV_SET"), "value");
        QVERIFY(items->contains(EnvironmentItem("TST_DIRENV_UNSET", "", EnvironmentItem::Unset)));
        QCOMPARE(valueOf(*items, "DIRENV_FILE"), project + "/.envrc");

        const FilePaths watches = decodeWatches(valueOf(*items, "DIRENV_WATCHES"));
        QVERIFY(watches.contains(FilePath::fromString(project + "/.envrc")));
        QVERIFY(watches.contains(FilePath::fromString(project + "/extra.txt")));
    }
};

QTEST_GUILESS_MAIN(tst_DirenvExport)

#include "tst_direnvexport.moc"
