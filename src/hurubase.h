#pragma once

#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <QVariantList>

// A window onto the hurubase rebase helper: what state the machine is in, which
// image you could move to, the tool's own preflight plan, and the run itself.
//
// Everything here is a thin, honest layer over the script: the plan IS
// `hurubase --check <ref>` output, parsed into sections; nothing is re-derived
// from rpm-ostree in a way that could disagree with the tool that will apply the
// change. The run happens under a pseudo-terminal (script -qfec), because
// hurubase prompts on /dev/tty, so its own questions appear in the console and
// are answered from the window, never guessed.
//
// Privilege is the one place this app draws a line: it never asks for, receives
// or types a password. If `sudo -n` already works, the run happens in the
// window; otherwise the window offers to open the same command in foot, where
// sudo can prompt normally.
class Rebase : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString hurubasePath READ hurubasePath NOTIFY changed)
    Q_PROPERTY(bool hurubaseFound READ hurubaseFound NOTIFY changed)
    Q_PROPERTY(bool sudoReady READ sudoReady NOTIFY changed)

    Q_PROPERTY(QString bootedRef READ bootedRef NOTIFY changed)
    Q_PROPERTY(QString bootedVersion READ bootedVersion NOTIFY changed)
    Q_PROPERTY(QString bootedDigest READ bootedDigest NOTIFY changed)
    Q_PROPERTY(int deployments READ deployments NOTIFY changed)
    Q_PROPERTY(bool staged READ staged NOTIFY changed)

    Q_PROPERTY(QVariantList variants READ variants NOTIFY changed)
    Q_PROPERTY(QString selectedRef READ selectedRef WRITE setSelectedRef NOTIFY changed)

    Q_PROPERTY(QString stateStep READ stateStep NOTIFY changed)
    Q_PROPERTY(QString stateTarget READ stateTarget NOTIFY changed)
    Q_PROPERTY(QString stateRef READ stateRef NOTIFY changed)
    Q_PROPERTY(QString stateStarted READ stateStarted NOTIFY changed)
    Q_PROPERTY(bool stateIsTarget READ stateIsTarget NOTIFY changed)

    Q_PROPERTY(bool preflighting READ preflighting NOTIFY changed)
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(QString planRef READ planRef NOTIFY changed)
    Q_PROPERTY(QVariantList planSections READ planSections NOTIFY changed)
    Q_PROPERTY(int refusals READ refusals NOTIFY changed)
    Q_PROPERTY(int warnings READ warnings NOTIFY changed)
    Q_PROPERTY(bool planValid READ planValid NOTIFY changed)
    Q_PROPERTY(bool alreadyRunning READ alreadyRunning NOTIFY changed)

    Q_PROPERTY(QString output READ output NOTIFY outputChanged)
    Q_PROPERTY(bool outputIsError READ outputIsError NOTIFY outputChanged)
    Q_PROPERTY(int lastExit READ lastExit NOTIFY outputChanged)
    Q_PROPERTY(QString actionLabel READ actionLabel NOTIFY outputChanged)
    Q_PROPERTY(bool awaitingPrompt READ awaitingPrompt NOTIFY promptChanged)
    Q_PROPERTY(QString promptText READ promptText NOTIFY promptChanged)

    Q_PROPERTY(QString headline READ headline NOTIFY changed)
    Q_PROPERTY(QString detail READ detail NOTIFY changed)

public:
    struct Variant {
        QString name;
        QString desktop;
        QString dm;
        QString apply;
        QString ref;
        bool flagship = false;
    };

    explicit Rebase(const QString &hurubase = {}, QObject *parent = nullptr);
    ~Rebase() override;

    QString hurubasePath() const { return m_hurubase; }
    bool hurubaseFound() const { return !m_hurubase.isEmpty(); }
    bool sudoReady() const { return m_sudoReady; }

    QString bootedRef() const { return m_bootedRef; }
    QString bootedVersion() const { return m_bootedVersion; }
    QString bootedDigest() const { return m_bootedDigest; }
    int deployments() const { return m_deployments; }
    bool staged() const { return m_staged; }

    QVariantList variants() const { return m_variants; }
    QString selectedRef() const { return m_selectedRef; }
    void setSelectedRef(const QString &ref);

    QString stateStep() const { return m_stateStep; }
    QString stateTarget() const { return m_stateTarget; }
    QString stateRef() const { return m_stateRef; }
    QString stateStarted() const { return m_stateStarted; }
    bool stateIsTarget() const;

    bool preflighting() const { return m_preflight != nullptr; }
    bool running() const { return m_run != nullptr; }
    QString planRef() const { return m_planRef; }
    QVariantList planSections() const { return m_planSections; }
    int refusals() const { return m_refusals; }
    int warnings() const { return m_warnings; }
    bool planValid() const { return !m_planRef.isEmpty() && m_refusals == 0; }
    bool alreadyRunning() const { return m_alreadyRunning; }

    QString output() const { return m_output; }
    bool outputIsError() const { return m_outputIsError; }
    int lastExit() const { return m_lastExit; }
    QString actionLabel() const { return m_actionLabel; }
    bool awaitingPrompt() const { return m_awaitingPrompt; }
    QString promptText() const { return m_promptText; }

    QString headline() const;
    QString detail() const;

    // Static parsers: the tests drive these without a machine.
    static QVector<Variant> parseList(const QString &text);
    static QVariantList parseSections(const QString &text);
    static bool validRef(const QString &ref);
    // "Apply this rebase to X now? [y/N] " -> the question and the fact that a
    // prompt is pending. Empty optional when no prompt is waiting.
    static bool detectPrompt(const QString &tail, QString *question);
    static QString stripAnsi(const QString &text);
    static QString runTerminalCommand(const QString &hurubase, const QString &ref);
    // The privileged run as a terminal has to see it, for when sudo wants a
    // password: apply | continue | rollback.
    Q_INVOKABLE QString terminalCommandFor(const QString &mode) const;
    Q_INVOKABLE bool openInTerminal(const QString &mode);

public slots:
    void refresh();
    void preflight(const QString &ref);
    void applyRebase(const QString &ref);
    void continueRebase();
    void rollback();
    void answerPrompt(bool yes);
    void cancelRun();

signals:
    void changed();
    void outputChanged();
    void promptChanged();
    void finished(bool ok);

private:
    void startProcess(const QStringList &arguments, bool pty, const QString &label);
    void appendOutput(const QString &chunk);
    void finishRun();
    void readStateFile();

    QString m_hurubase;
    bool m_sudoReady = false;

    QString m_bootedRef;
    QString m_bootedVersion;
    QString m_bootedDigest;
    int m_deployments = 0;
    bool m_staged = false;

    QVariantList m_variants;
    QString m_selectedRef;

    QString m_stateStep;
    QString m_stateTarget;
    QString m_stateRef;
    QString m_stateStarted;

    QProcess *m_preflight = nullptr;
    QProcess *m_run = nullptr;
    bool m_runIsPty = false;

    QString m_planRef;
    QVariantList m_planSections;
    int m_refusals = 0;
    int m_warnings = 0;
    bool m_alreadyRunning = false;

    QString m_output;
    QString m_rawTail;
    bool m_outputIsError = false;
    int m_lastExit = 0;
    QString m_actionLabel;

    bool m_awaitingPrompt = false;
    QString m_promptText;
};
