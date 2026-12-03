#include "hurubase.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>

namespace {

QString shellQuote(const QString &value)
{
    QString quoted = value;
    quoted.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + quoted + QLatin1Char('\'');
}

QString joinForShell(const QStringList &argv)
{
    QStringList parts;
    for (const QString &argument : argv)
        parts << shellQuote(argument);
    return parts.join(QLatin1Char(' '));
}

// hurubase prints its own headings and bullets; anything else is noise from the
// tools underneath it.
const QRegularExpression &sectionRe()
{
    static const QRegularExpression re(QStringLiteral(R"re(^==\s*(.+?)\s*$)re"));
    return re;
}

const QRegularExpression &bulletRe()
{
    static const QRegularExpression re(QStringLiteral(R"re(^\s*([•✓!])\s+(.*)$)re"));
    return re;
}

const QRegularExpression &ansiRe()
{
    static const QRegularExpression re(QStringLiteral(R"re(\x1b\[[0-9;]*[A-Za-z])re"));
    return re;
}

const QRegularExpression &promptRe()
{
    static const QRegularExpression re(QStringLiteral(R"re((?:^|\n)([^\n]*?)\[y/N\]\s*$)re"));
    return re;
}

// "  • policy.json already permits …" — the tool pads a key, then the text.
const QRegularExpression &keyValueRe()
{
    static const QRegularExpression re(QStringLiteral(R"re(^(\S+)\s+(.*)$)re"));
    return re;
}

QString formatStarted(const QString &iso)
{
    const QDateTime stamp = QDateTime::fromString(iso, Qt::ISODate);
    return stamp.isValid() ? stamp.toLocalTime().toString(QStringLiteral("d MMM HH:mm")) : iso;
}

}  // namespace

Rebase::Rebase(const QString &hurubase, QObject *parent)
    : QObject(parent)
{
    const QString fromEnv = qEnvironmentVariable("HURUBASE_BIN");
    const QStringList candidates{
        fromEnv,
        QDir::homePath() + QStringLiteral("/.local/bin/hurubase"),
        QDir::homePath() + QStringLiteral("/Documents/GitHub/hurunagus-rebase/hurubase"),
        QStringLiteral("/usr/bin/hurubase"),
        QStringLiteral("/usr/local/bin/hurubase"),
    };
    if (!hurubase.isEmpty())
        m_hurubase = hurubase;
    for (const QString &candidate : candidates) {
        if (!m_hurubase.isEmpty())
            break;
        if (!candidate.isEmpty() && QFileInfo(candidate).isExecutable())
            m_hurubase = candidate;
    }

    QProcess sudo;
    sudo.start(QStringLiteral("sudo"), {QStringLiteral("-n"), QStringLiteral("true")});
    m_sudoReady = sudo.waitForFinished(4000) && sudo.exitStatus() == QProcess::NormalExit
        && sudo.exitCode() == 0;

    readStateFile();
}

Rebase::~Rebase()
{
    for (QProcess *process : {m_preflight, m_run}) {
        if (!process)
            continue;
        process->kill();
        process->waitForFinished(1000);
    }
}

QString Rebase::stripAnsi(const QString &text)
{
    QString cleaned = text;
    cleaned.remove(ansiRe());
    return cleaned;
}

bool Rebase::validRef(const QString &ref)
{
    if (ref.isEmpty() || ref.size() > 255)
        return false;
    // registry/owner/name[:tag] and nothing else: this string reaches a shell.
    static const QRegularExpression re(QStringLiteral(R"re(^[A-Za-z0-9][A-Za-z0-9._/@:-]*$)re"));
    if (!re.match(ref).hasMatch())
        return false;
    if (!ref.contains(QLatin1Char('/')) || ref.contains(QStringLiteral("..")))
        return false;
    return true;
}

bool Rebase::detectPrompt(const QString &tail, QString *question)
{
    const auto match = promptRe().match(tail);
    if (!match.hasMatch())
        return false;
    if (question) {
        QString text = match.captured(1).trimmed();
        // The tty echoes our own newline back; a bare blank line before the
        // prompt is not part of the question.
        *question = text;
    }
    return true;
}

QString Rebase::runTerminalCommand(const QString &hurubase, const QString &ref)
{
    QString command = QStringLiteral("sudo ") + shellQuote(hurubase);
    if (!ref.isEmpty())
        command += QLatin1Char(' ') + shellQuote(ref);
    return command;
}

QString Rebase::terminalCommandFor(const QString &mode) const
{
    QStringList argv{QStringLiteral("sudo"), m_hurubase};
    if (mode == QLatin1String("apply"))
        argv << m_selectedRef;
    else if (mode == QLatin1String("continue"))
        argv << m_stateRef;
    else if (mode == QLatin1String("rollback"))
        argv << QStringLiteral("--rollback");
    return joinForShell(argv);
}

bool Rebase::openInTerminal(const QString &mode)
{
    const QString terminal = QStandardPaths::findExecutable(QStringLiteral("foot"));
    if (terminal.isEmpty() || m_hurubase.isEmpty())
        return false;

    QStringList argv;
    if (mode == QLatin1String("apply"))
        argv << m_selectedRef;
    else if (mode == QLatin1String("continue"))
        argv << m_stateRef;
    else if (mode == QLatin1String("rollback"))
        argv << QStringLiteral("--rollback");
    else
        return false;

    // foot runs the argv directly, so no shell quoting is involved and the
    // password prompt is the terminal's own.
    return QProcess::startDetached(terminal,
                                   QStringList{QStringLiteral("sudo"), m_hurubase} + argv);
}

QVector<Rebase::Variant> Rebase::parseList(const QString &text)
{
    QVector<Variant> variants;
    const QStringList rows = stripAnsi(text).split(QLatin1Char('\n'));
    static const QRegularExpression spaces(QStringLiteral(R"re(\s+)re"));

    for (const QString &row : rows) {
        const QString trimmed = row.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1String("TARGET"))
            || trimmed.startsWith(QLatin1String("Pass the address"))
            || trimmed.startsWith(QLatin1String("Unsupported by design"))
            || trimmed.startsWith(QLatin1String("hurunagus, hurunagus-umbriel")))
            continue;

        QStringList tokens = trimmed.split(spaces, Qt::SkipEmptyParts);
        Variant variant;
        if (!tokens.isEmpty() && tokens.last() == QLatin1String("[flagship]")) {
            variant.flagship = true;
            tokens.removeLast();
        }
        // name, desktop…, dm, apply, image — the desktop name can contain spaces
        // ("Hyprland + Omarchy", "niri + DMS (gaming)"), the last three cannot.
        if (tokens.size() < 5)
            continue;
        variant.ref = tokens.takeLast();
        variant.apply = tokens.takeLast();
        variant.dm = tokens.takeLast();
        variant.name = tokens.takeFirst();
        variant.desktop = tokens.join(QLatin1Char(' '));
        if (!variant.ref.contains(QLatin1Char('/')))
            continue;
        variants.append(variant);
    }
    return variants;
}

QVariantList Rebase::parseSections(const QString &text)
{
    QVariantList sections;
    QVariantList lines;
    QString title;

    auto flush = [&]() {
        if (title.isEmpty() && lines.isEmpty())
            return;
        sections.append(QVariantMap{
            {QStringLiteral("title"), title},
            {QStringLiteral("lines"), lines},
        });
        lines.clear();
    };

    const QStringList rows = stripAnsi(text).split(QLatin1Char('\n'));
    for (const QString &row : rows) {
        const QString trimmed = row.trimmed();
        if (trimmed.isEmpty())
            continue;

        const auto heading = sectionRe().match(trimmed);
        if (heading.hasMatch()) {
            flush();
            title = heading.captured(1);
            continue;
        }

        QString kind = QStringLiteral("note");
        QString body = trimmed;
        const auto bullet = bulletRe().match(row);
        if (bullet.hasMatch()) {
            const QString marker = bullet.captured(1);
            // The markers are non-Latin-1 characters: QStringLiteral, not
            // QLatin1String, or "✓" never matches and every line reads as info.
            kind = marker == QStringLiteral("!") ? QStringLiteral("warning")
                 : marker == QStringLiteral("✓") ? QStringLiteral("ok")
                                                : QStringLiteral("info");
            body = bullet.captured(2).trimmed();
        } else if (trimmed.startsWith(QLatin1String("error:"))) {
            kind = QStringLiteral("error");
            body = trimmed.mid(6).trimmed();
        } else if (trimmed.startsWith(QLatin1String("Preflight only"))) {
            kind = QStringLiteral("note");
        } else if (trimmed.startsWith(QLatin1String("You are already running"))
                   || trimmed.startsWith(QLatin1String("Nothing to rebase"))) {
            kind = QStringLiteral("note");
        }

        QString label;
        QString value = body;
        const auto pair = keyValueRe().match(body);
        if (kind == QLatin1String("info") && pair.hasMatch()) {
            label = pair.captured(1);
            value = pair.captured(2).trimmed();
            if (label == QLatin1String("none") || label == QLatin1String("no")
                || label == QLatin1String("none."))
                label.clear();
        }

        lines.append(QVariantMap{
            {QStringLiteral("kind"), kind},
            {QStringLiteral("label"), label},
            {QStringLiteral("text"), value.isEmpty() ? body : value},
        });
    }
    flush();

    // An empty heading (trailing notes) carries the closing lines.
    return sections;
}

void Rebase::setSelectedRef(const QString &ref)
{
    if (m_selectedRef == ref)
        return;
    m_selectedRef = ref;
    emit changed();
}

bool Rebase::stateIsTarget() const
{
    if (m_stateRef.isEmpty() || m_bootedRef.isEmpty())
        return false;
    return m_stateRef == m_bootedRef;
}

QString Rebase::headline() const
{
    if (!hurubaseFound())
        return tr("hurubase not found");
    if (m_stateStep == QLatin1String("1"))
        return tr("Rebase in progress — step 1 done");
    if (m_stateStep == QLatin1String("2") && !stateIsTarget())
        return tr("Signed target installed — reboot to continue");
    if (m_stateStep == QLatin1String("2") && stateIsTarget())
        return tr("Booted on the target — the checklist is left to run");
    if (m_staged)
        return tr("An update is already staged");
    return tr("Running %1").arg(m_bootedRef.isEmpty() ? tr("an unknown deployment") : m_bootedRef);
}

QString Rebase::detail() const
{
    if (!hurubaseFound()) {
        return tr("Looked for ~/.local/bin/hurubase and "
                  "~/Documents/GitHub/hurunagus-rebase/hurubase. Set HURUBASE_BIN to point at it.");
    }
    if (m_stateStep == QLatin1String("1")) {
        return tr("Rebased to %1 as the first, unsigned step. Reboot, then continue so the signed "
                  "target goes on.")
            .arg(m_stateTarget.isEmpty() ? m_stateRef : m_stateTarget);
    }
    if (m_stateStep == QLatin1String("2") && !stateIsTarget()) {
        return tr("Step 2 finished the rebase to %1 — the booted deployment is still %2. Reboot "
                  "into the target, then run the checklist.")
            .arg(m_stateRef, m_bootedRef);
    }
    if (m_stateStep == QLatin1String("2") && stateIsTarget()) {
        return tr("Hurubase recorded the rebase on %1. Continuing now walks its fix checklist: "
                  "$HOME adoption, the stale session choice, and the display-manager leftovers.")
            .arg(formatStarted(m_stateStarted));
    }
    if (m_staged) {
        return tr("hurubase refuses to rebase on top of a staged deployment, because you cannot "
                  "tell what you would actually boot. Reboot to apply it, or run "
                  "'rpm-ostree cleanup -p'.");
    }
    const QString deployments = m_deployments == 1
        ? tr("1 deployment")
        : tr("%1 deployments").arg(m_deployments);
    return tr("%1 · %2 · nothing staged")
        .arg(m_bootedVersion.isEmpty() ? tr("version unknown") : m_bootedVersion, deployments);
}

void Rebase::readStateFile()
{
    m_stateStep.clear();
    m_stateTarget.clear();
    m_stateRef.clear();
    m_stateStarted.clear();

    // The tool writes this 0600 as root, so an unprivileged read fails whenever a
    // rebase is genuinely in progress. That is why the file is only the direct
    // path; `hurubase --status` (under sudo when available) is the fallback.
    QFile file(qEnvironmentVariable("HURUBASE_VAR_STATE", QStringLiteral("/var/lib/hurubase"))
               + QStringLiteral("/state"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    const QStringList rows = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    for (const QString &row : rows) {
        const int equals = row.indexOf(QLatin1Char('='));
        if (equals <= 0)
            continue;
        const QString key = row.left(equals);
        const QString value = row.mid(equals + 1);
        if (key == QLatin1String("step"))
            m_stateStep = value;
        else if (key == QLatin1String("target"))
            m_stateTarget = value;
        else if (key == QLatin1String("ref"))
            m_stateRef = value;
        else if (key == QLatin1String("started"))
            m_stateStarted = value;
    }
}

void Rebase::refresh()
{
    if (!hurubaseFound()) {
        emit changed();
        return;
    }

    // Task list and current status are local and cheap.
    QProcess list;
    list.start(m_hurubase, {QStringLiteral("--list")});
    if (list.waitForFinished(8000)) {
        m_variants.clear();
        const QVector<Variant> parsed =
            parseList(QString::fromUtf8(list.readAllStandardOutput()));
        for (const Variant &variant : parsed) {
            m_variants.append(QVariantMap{
                {QStringLiteral("name"), variant.name},
                {QStringLiteral("desktop"), variant.desktop},
                {QStringLiteral("dm"), variant.dm},
                {QStringLiteral("apply"), variant.apply},
                {QStringLiteral("ref"), variant.ref},
                {QStringLiteral("flagship"), variant.flagship},
            });
        }
        if (m_selectedRef.isEmpty()) {
            for (const QVariant &entry : m_variants) {
                const QVariantMap map = entry.toMap();
                if (map.value(QStringLiteral("flagship")).toBool()) {
                    m_selectedRef = map.value(QStringLiteral("ref")).toString();
                    break;
                }
            }
        }
    }

    QProcess deployments;
    deployments.start(QStringLiteral("rpm-ostree"),
                      {QStringLiteral("status"), QStringLiteral("--json")});
    if (deployments.waitForFinished(12000)) {
        const QJsonObject object =
            QJsonDocument::fromJson(deployments.readAllStandardOutput()).object();
        const QJsonArray array = object.value(QStringLiteral("deployments")).toArray();
        m_deployments = array.size();
        m_staged = false;
        for (const QJsonValue &value : array) {
            const QJsonObject deployment = value.toObject();
            if (deployment.value(QStringLiteral("staged")).toBool())
                m_staged = true;
            if (!deployment.value(QStringLiteral("booted")).toBool())
                continue;
            m_bootedRef = deployment.value(QStringLiteral("container-image-reference"))
                              .toString();
            m_bootedRef.remove(QStringLiteral("ostree-image-signed:docker://"));
            m_bootedRef.remove(QStringLiteral("ostree-unverified-registry:"));
            m_bootedVersion = deployment.value(QStringLiteral("version")).toString();
            m_bootedDigest = deployment.value(QStringLiteral("checksum")).toString().left(12);
        }
    }

    readStateFile();
    emit changed();
}

void Rebase::preflight(const QString &ref)
{
    if (!hurubaseFound() || m_preflight || running())
        return;
    if (!validRef(ref)) {
        m_planRef = ref;
        m_planSections.clear();
        m_refusals = 1;
        m_warnings = 0;
        m_alreadyRunning = false;
        m_planSections.append(QVariantMap{
            {QStringLiteral("title"), tr("Address")},
            {QStringLiteral("lines"),
             QVariantList{QVariantMap{
                 {QStringLiteral("kind"), QStringLiteral("error")},
                 {QStringLiteral("label"), QString()},
                 {QStringLiteral("text"),
                  tr("Not an image address: pass registry/owner/name[:tag], for example "
                     "ghcr.io/wegweg7979/hurunagus-hyprland:latest.")},
             }}},
        });
        emit changed();
        return;
    }

    m_planRef = ref;
    m_planSections.clear();
    m_refusals = 0;
    m_warnings = 0;
    m_alreadyRunning = false;

    m_preflight = new QProcess(this);
    m_preflight->setProgram(m_hurubase);
    m_preflight->setArguments({QStringLiteral("--check"), ref});
    m_preflight->setProcessChannelMode(QProcess::MergedChannels);
    emit changed();

    connect(m_preflight, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus status) {
                const QString text = stripAnsi(QString::fromUtf8(m_preflight->readAll()));
                m_preflight->deleteLater();
                m_preflight = nullptr;

                m_planSections = parseSections(text);
                const QVariantList sections = m_planSections;
                for (const QVariant &section : sections) {
                    const QVariantList lines =
                        section.toMap().value(QStringLiteral("lines")).toList();
                    for (const QVariant &line : lines) {
                        const QString kind =
                            line.toMap().value(QStringLiteral("kind")).toString();
                        if (kind == QLatin1String("warning"))
                            ++m_warnings;
                        else if (kind == QLatin1String("error"))
                            ++m_refusals;
                    }
                }
                m_alreadyRunning = text.contains(QLatin1String("You are already running"));
                m_outputIsError = status != QProcess::NormalExit || exitCode != 0;
                emit changed();
            });
    m_preflight->start();
    if (!m_preflight->waitForStarted(3000)) {
        m_preflight->deleteLater();
        m_preflight = nullptr;
        m_planSections = parseSections(tr("error: could not start hurubase"));
        m_refusals = 1;
        emit changed();
    }
}

void Rebase::startProcess(const QStringList &argv, bool pty, const QString &label)
{
    if (argv.isEmpty() || running() || m_preflight)
        return;

    m_output.clear();
    m_rawTail.clear();
    m_outputIsError = false;
    m_lastExit = 0;
    m_actionLabel = label;
    m_awaitingPrompt = false;
    m_promptText.clear();
    emit outputChanged();
    emit promptChanged();

    m_run = new QProcess(this);
    m_runIsPty = pty;
    m_run->setProcessChannelMode(QProcess::MergedChannels);

    if (pty) {
        // hurubase prompts on /dev/tty, which only exists when it HAS one. script
        // gives it a pty and forwards our stdin, so its own questions reach the
        // console and the answer goes back exactly as if typed.
        const QString script = QStandardPaths::findExecutable(QStringLiteral("script"));
        if (script.isEmpty()) {
            m_run->deleteLater();
            m_run = nullptr;
            appendOutput(tr("script(1) is missing (util-linux): hurubase cannot get a "
                            "terminal, so its questions would never reach the window."));
            m_outputIsError = true;
            m_lastExit = -1;
            emit outputChanged();
            emit finished(false);
            return;
        }
        m_run->setProgram(script);
        m_run->setArguments({QStringLiteral("-q"), QStringLiteral("-f"), QStringLiteral("-e"),
                             QStringLiteral("-c"), joinForShell(argv), QStringLiteral("/dev/null")});
    } else {
        m_run->setProgram(argv.first());
        m_run->setArguments(argv.mid(1));
    }

    connect(m_run, &QProcess::readyReadStandardOutput, this, [this]() {
        appendOutput(QString::fromUtf8(m_run->readAllStandardOutput()));
    });
    connect(m_run, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus status) {
                appendOutput(QString::fromUtf8(m_run->readAllStandardOutput()));
                m_lastExit = status == QProcess::NormalExit ? exitCode : -1;
                m_outputIsError = m_lastExit != 0;
                finishRun();
            });

    m_run->start();
    if (!m_run->waitForStarted(3000)) {
        m_run->deleteLater();
        m_run = nullptr;
        appendOutput(tr("Could not start %1.").arg(argv.first()));
        m_outputIsError = true;
        m_lastExit = -1;
        emit outputChanged();
        emit finished(false);
        return;
    }
    emit changed();
}

void Rebase::applyRebase(const QString &ref)
{
    if (!validRef(ref) || !sudoReady() || !hurubaseFound())
        return;
    QString target = ref;
    if (target.endsWith(QLatin1Char('/')))
        target.chop(1);
    startProcess({QStringLiteral("sudo"), QStringLiteral("-n"), m_hurubase, target}, true,
                 tr("applying %1").arg(target));
}

void Rebase::continueRebase()
{
    if (!sudoReady() || !hurubaseFound() || m_stateRef.isEmpty())
        return;
    startProcess({QStringLiteral("sudo"), QStringLiteral("-n"), m_hurubase, m_stateRef}, true,
                 tr("continuing %1").arg(m_stateRef));
}

void Rebase::rollback()
{
    if (!sudoReady() || !hurubaseFound())
        return;
    startProcess({QStringLiteral("sudo"), QStringLiteral("-n"), m_hurubase,
                  QStringLiteral("--rollback")},
                 true, tr("rolling back"));
}

void Rebase::answerPrompt(bool yes)
{
    if (!m_run || !m_awaitingPrompt)
        return;
    m_run->write(yes ? "y\n" : "n\n");
    m_awaitingPrompt = false;
    m_promptText.clear();
    emit promptChanged();
}

void Rebase::cancelRun()
{
    if (!m_run)
        return;
    m_run->terminate();
    if (!m_run->waitForFinished(2000))
        m_run->kill();
}

void Rebase::appendOutput(const QString &chunk)
{
    if (chunk.isEmpty())
        return;

    // A pty turns every newline into \r\n.
    QString text = chunk;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.remove(QLatin1Char('\r'));
    m_rawTail += text;
    if (m_rawTail.size() > 4096)
        m_rawTail = m_rawTail.right(4096);

    m_output += stripAnsi(text);
    if (m_output.size() > 400000)
        m_output = m_output.right(200000);

    QString question;
    const bool waiting = detectPrompt(m_rawTail, &question);
    if (waiting && (!m_awaitingPrompt || question != m_promptText)) {
        m_awaitingPrompt = true;
        m_promptText = question;
        emit promptChanged();
    }

    emit outputChanged();
}

void Rebase::finishRun()
{
    m_awaitingPrompt = false;
    m_promptText.clear();
    emit promptChanged();
    if (m_run) {
        m_run->deleteLater();
        m_run = nullptr;
    }
    emit outputChanged();
    emit changed();
    emit finished(m_lastExit == 0);
    refresh();
}
