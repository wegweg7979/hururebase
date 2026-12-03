// hururebase — a window onto hurubase, the rebase helper.
//
// The window shows what hurubase would do (its own --check plan), what state the
// machine is in, and runs the tool with its prompts answered in the window. The
// shell modes below exist so a script or an agent can ask the same questions
// without a display.

#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QTextStream>
#include <QTimer>

#include "hurubase.h"
#include "theme.h"

namespace {

struct Options {
    QString hurubase;
    QString checkRef;
    QString shotPath;
    QString target;
    bool list = false;
    bool json = false;
    bool help = false;
    bool version = false;
};

Options parseOptions(int argc, char *argv[])
{
    Options options;
    for (int i = 1; i < argc; ++i) {
        const QString argument = QString::fromLocal8Bit(argv[i]);
        if (argument == QLatin1String("--list"))
            options.list = true;
        else if (argument == QLatin1String("--json"))
            options.json = true;
        else if (argument == QLatin1String("--help") || argument == QLatin1String("-h"))
            options.help = true;
        else if (argument == QLatin1String("--version"))
            options.version = true;
        else if (argument == QLatin1String("--check") && i + 1 < argc)
            options.checkRef = QString::fromLocal8Bit(argv[++i]);
        else if (argument == QLatin1String("--shot") && i + 1 < argc)
            options.shotPath = QString::fromLocal8Bit(argv[++i]);
        else if (argument == QLatin1String("--hurubase") && i + 1 < argc)
            options.hurubase = QString::fromLocal8Bit(argv[++i]);
        else if (argument == QLatin1String("--target") && i + 1 < argc)
            options.target = QString::fromLocal8Bit(argv[++i]);
    }
    return options;
}

void printHelp()
{
    QTextStream out(stdout);
    out << "Usage: hururebase [--list | --check REF | --json | --shot FILE]\n\n"
           "A window onto hurubase: the image you are running, the targets it knows,\n"
           "hurubase's own preflight plan, and the rebase itself.\n\n"
           "  (no options)   the window\n"
           "  --list         the known image addresses, as hurubase prints them\n"
           "  --check REF    hurubase --check REF, unmodified\n"
           "  --json         the window's state summary (deployment, staged, rebase state)\n"
           "  --target REF   preselect REF and preflight it on open\n"
           "  --shot FILE    render the window offscreen to FILE (dev aid)\n"
           "  --hurubase PATH\n"
           "  --help, --version\n";
    out.flush();
}

// --list and --check are the tool's own answers: this app passes them through
// rather than reimplementing them.
int passthrough(const QString &hurubase, const QStringList &arguments)
{
    if (hurubase.isEmpty()) {
        QTextStream(stderr) << "hururebase: hurubase not found (set HURUBASE_BIN)\n";
        return 2;
    }
    QProcess process;
    process.setProcessChannelMode(QProcess::ForwardedChannels);
    process.start(hurubase, arguments);
    if (!process.waitForFinished(-1))
        return 1;
    return process.exitCode();
}

}  // namespace

int main(int argc, char *argv[])
{
    const Options options = parseOptions(argc, argv);

    if (options.help || options.version) {
        QCoreApplication app(argc, argv);
        if (options.help)
            printHelp();
        else
            QTextStream(stdout) << "hururebase " << HURUREBASE_VERSION << "\n";
        return 0;
    }

    if (options.list || !options.checkRef.isEmpty()) {
        QCoreApplication app(argc, argv);
        QCoreApplication::setApplicationName(QStringLiteral("hururebase"));
        Rebase rebase(options.hurubase);
        if (options.list)
            return passthrough(rebase.hurubasePath(), {QStringLiteral("--list")});
        return passthrough(rebase.hurubasePath(),
                           {QStringLiteral("--check"), options.checkRef});
    }

    if (options.json) {
        QCoreApplication app(argc, argv);
        QCoreApplication::setApplicationName(QStringLiteral("hururebase"));
        Rebase rebase(options.hurubase);
        rebase.refresh();
        QJsonObject object;
        object.insert(QStringLiteral("hurubase"), rebase.hurubasePath());
        object.insert(QStringLiteral("found"), rebase.hurubaseFound());
        object.insert(QStringLiteral("sudoReady"), rebase.sudoReady());
        object.insert(QStringLiteral("bootedRef"), rebase.bootedRef());
        object.insert(QStringLiteral("bootedVersion"), rebase.bootedVersion());
        object.insert(QStringLiteral("deployments"), rebase.deployments());
        object.insert(QStringLiteral("staged"), rebase.staged());
        object.insert(QStringLiteral("stateStep"), rebase.stateStep());
        object.insert(QStringLiteral("stateRef"), rebase.stateRef());
        object.insert(QStringLiteral("stateTarget"), rebase.stateTarget());
        object.insert(QStringLiteral("headline"), rebase.headline());
        object.insert(QStringLiteral("detail"), rebase.detail());
        QJsonArray variants;
        for (const QVariant &entry : rebase.variants())
            variants.append(QJsonObject::fromVariantMap(entry.toMap()));
        object.insert(QStringLiteral("variants"), variants);
        QTextStream(stdout) << QString::fromUtf8(
            QJsonDocument(object).toJson(QJsonDocument::Indented));
        return 0;
    }

    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("hururebase"));
    QGuiApplication::setApplicationVersion(QStringLiteral(HURUREBASE_VERSION));
    app.setDesktopFileName(QStringLiteral("hururebase"));

    Theme theme;
    Rebase rebase(options.hurubase);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &rebase);
    engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
    engine.rootContext()->setContextProperty(QStringLiteral("initialTarget"), options.target);
    engine.loadFromModule("hururebase", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;

    if (!options.shotPath.isEmpty()) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        window->setVisible(true);
        QTimer::singleShot(2500, &app, [window, shot = options.shotPath]() {
            const bool saved = window->grabWindow().save(shot);
            QTextStream(stderr) << (saved ? "saved " : "could not save ") << shot << '\n';
            QGuiApplication::quit();
        });
    }

    return app.exec();
}
