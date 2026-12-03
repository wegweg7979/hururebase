// Headless tests for the two parsers the window's honesty depends on: what the
// target list says, and what hurubase's own plan says. A wrong parse here would
// either hide a refusal or invent a clean plan.

#include <QtTest>

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "hurubase.h"

class HururebaseTests : public QObject
{
    Q_OBJECT

private slots:
    void listParsesSpacedDesktopNames();
    void listSkipsTheTrailer();
    void sectionsKeepSeverity();
    void sectionsReadKeyValue();
    void refsAreShellSafe();
    void promptsAreDetected();
    void ansiIsStripped();
    void runUnderAPtyAnswersItsOwnPrompt();
};

void HururebaseTests::listParsesSpacedDesktopNames()
{
    const QString text =
        "TARGET                 DESKTOP            DM        APPLY       IMAGE\n"
        "hurunagus-hyprland     Hyprland + Omarchy sddm      rpm-ostree  "
        "ghcr.io/wegweg7979/hurunagus-hyprland:latest [flagship]\n"
        "zirconium-jackrabbit   niri + DMS (gaming) greetd    bootc       "
        "ghcr.io/zirconium-dev/zirconium-jackrabbit:latest \n";

    const QVector<Rebase::Variant> variants = Rebase::parseList(text);
    QCOMPARE(variants.size(), 2);
    QCOMPARE(variants.at(0).name, QStringLiteral("hurunagus-hyprland"));
    QCOMPARE(variants.at(0).desktop, QStringLiteral("Hyprland + Omarchy"));
    QCOMPARE(variants.at(0).dm, QStringLiteral("sddm"));
    QCOMPARE(variants.at(0).apply, QStringLiteral("rpm-ostree"));
    QCOMPARE(variants.at(0).ref,
             QStringLiteral("ghcr.io/wegweg7979/hurunagus-hyprland:latest"));
    QVERIFY(variants.at(0).flagship);
    QCOMPARE(variants.at(1).desktop, QStringLiteral("niri + DMS (gaming)"));
    QCOMPARE(variants.at(1).apply, QStringLiteral("bootc"));
    QVERIFY(!variants.at(1).flagship);
}

void HururebaseTests::listSkipsTheTrailer()
{
    const QString text =
        "TARGET   DESKTOP   DM     APPLY      IMAGE\n"
        "bluefin  GNOME     gdm    rpm-ostree ghcr.io/ublue-os/bluefin:latest \n"
        "\n"
        "Pass the address itself, e.g. ghcr.io/ublue-os/bluefin:latest\n"
        "Unsupported by design: any *-nvidia* image (refused), and the retired\n"
        "hurunagus, hurunagus-umbriel and hurunagus-hyprland-dms images.\n";

    const QVector<Rebase::Variant> variants = Rebase::parseList(text);
    QCOMPARE(variants.size(), 1);
    QCOMPARE(variants.first().name, QStringLiteral("bluefin"));
}

void HururebaseTests::sectionsKeepSeverity()
{
    const QString text =
        "== Warnings\n"
        "  ! display manager changes: sddm.service -> gdm.service.\n"
        "== Refused\n"
        "error: NVIDIA images are not supported by this tool.\n"
        "== Plan\n"
        "  • step 1  rpm-ostree rebase ostree-image-signed:docker://x/y:latest\n"
        "  ✓ nothing else\n"
        "\n"
        "Preflight only (--check): nothing was changed.\n";

    const QVariantList sections = Rebase::parseSections(text);
    QCOMPARE(sections.size(), 3);
    QCOMPARE(sections.at(0).toMap().value(QStringLiteral("title")).toString(),
             QStringLiteral("Warnings"));
    QCOMPARE(sections.at(0).toMap().value(QStringLiteral("lines")).toList().at(0).toMap()
                 .value(QStringLiteral("kind")).toString(),
             QStringLiteral("warning"));

    const QVariantList refused = sections.at(1).toMap().value(QStringLiteral("lines")).toList();
    QCOMPARE(refused.size(), 1);
    QCOMPARE(refused.at(0).toMap().value(QStringLiteral("kind")).toString(),
             QStringLiteral("error"));
    QCOMPARE(refused.at(0).toMap().value(QStringLiteral("text")).toString(),
             QStringLiteral("NVIDIA images are not supported by this tool."));

    const QVariantList plan = sections.at(2).toMap().value(QStringLiteral("lines")).toList();
    // The closing "Preflight only" line belongs to the last section, as a note.
    QCOMPARE(plan.size(), 3);
    QCOMPARE(plan.at(1).toMap().value(QStringLiteral("kind")).toString(),
             QStringLiteral("ok"));
    QCOMPARE(plan.at(2).toMap().value(QStringLiteral("kind")).toString(),
             QStringLiteral("note"));
}

void HururebaseTests::sectionsReadKeyValue()
{
    const QString text =
        "== Target\n"
        "  • ref         ghcr.io/ublue-os/bluefin:latest\n"
        "  • desktop     GNOME\n"
        "== Rebase state\n"
        "  • none\n";

    const QVariantList sections = Rebase::parseSections(text);
    const QVariantList target = sections.at(0).toMap().value(QStringLiteral("lines")).toList();
    QCOMPARE(target.at(0).toMap().value(QStringLiteral("label")).toString(),
             QStringLiteral("ref"));
    QCOMPARE(target.at(0).toMap().value(QStringLiteral("text")).toString(),
             QStringLiteral("ghcr.io/ublue-os/bluefin:latest"));

    const QVariantList state = sections.at(1).toMap().value(QStringLiteral("lines")).toList();
    QCOMPARE(state.at(0).toMap().value(QStringLiteral("label")).toString(), QString());
}

void HururebaseTests::refsAreShellSafe()
{
    QVERIFY(Rebase::validRef(QStringLiteral("ghcr.io/wegweg7979/hurunagus-hyprland:latest")));
    QVERIFY(Rebase::validRef(QStringLiteral("quay.io/x/y")));
    QVERIFY(!Rebase::validRef(QStringLiteral("hurunagus-hyprland")));      // bare name
    QVERIFY(!Rebase::validRef(QString()));                                  // empty
    QVERIFY(!Rebase::validRef(QStringLiteral("ghcr.io/x/y; rm -rf /")));    // shell
    QVERIFY(!Rebase::validRef(QStringLiteral("ghcr.io/x/y tag")));          // space
    QVERIFY(!Rebase::validRef(QStringLiteral("ghcr.io/x/../y")));
}

void HururebaseTests::promptsAreDetected()
{
    QString question;
    QVERIFY(Rebase::detectPrompt(QStringLiteral("== Applying\nApply this rebase to "
                                                "ghcr.io/ublue-os/bluefin:latest now? [y/N] "),
                                 &question));
    QCOMPARE(question, QStringLiteral("Apply this rebase to ghcr.io/ublue-os/bluefin:latest now?"));

    QVERIFY(!Rebase::detectPrompt(QStringLiteral("== Applying\nrebasing...\n"), &question));
    // An answered prompt is gone from the tail, so the bar must go away too.
    QVERIFY(!Rebase::detectPrompt(QStringLiteral("Apply? [y/N] y\nrebasing...\n"), &question));
}

void HururebaseTests::ansiIsStripped()
{
    QCOMPARE(Rebase::stripAnsi(QStringLiteral("\x1b[33m  ! warning\x1b[0m")),
             QStringLiteral("  ! warning"));
}

// The privileged run only happens in-window when sudo is passwordless, so this
// drives the whole path with a fake hurubase and a fake sudo: pty, hurubase's own
// [y/N] reaching the console, the answer going back, and the exit code.
void HururebaseTests::runUnderAPtyAnswersItsOwnPrompt()
{
    // The pty comes from util-linux; a minimal buildroot does not carry it, and a
    // missing script(1) is a reason to say so, not to report a broken app.
    if (QStandardPaths::findExecutable(QStringLiteral("script")).isEmpty())
        QSKIP("util-linux's script(1) is not installed");

    QTemporaryDir bin;
    QVERIFY(bin.isValid());

    const QString hurubase = bin.path() + QStringLiteral("/hurubase");
    {
        QFile file(hurubase);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        file.write(R"SH(#!/bin/sh
case "$1" in
  --list)   printf 'TARGET DESKTOP   DM   APPLY      IMAGE\nfake   Fake desk gdm  rpm-ostree ghcr.io/fake/fake:latest \n' ;;
  --status) printf '== Rebase state\n  • none\n' ;;
  --check)  printf '== Target\n  • ref  %s\n== Plan\n  • step 1  rebase\n' "$2" ;;
  *)        printf '== Applying\n'
            printf 'Apply this rebase to %s now? [y/N] ' "$1"
            read -r answer
            case "$answer" in y*) echo APPLIED ;; *) echo ABORTED; exit 1 ;; esac ;;
esac
)SH");
    }
    QVERIFY(QFile::setPermissions(hurubase, QFile::ReadOwner | QFile::WriteOwner
                                                   | QFile::ExeOwner | QFile::ReadGroup
                                                   | QFile::ExeGroup | QFile::ReadOther
                                                   | QFile::ExeOther));

    // -n is dropped so the script runs, exactly as NOPASSWD sudo would.
    const QString sudo = bin.path() + QStringLiteral("/sudo");
    {
        QFile file(sudo);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        file.write("#!/bin/sh\nshift\nexec \"$@\"\n");
    }
    QVERIFY(QFile::setPermissions(sudo, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner
                                             | QFile::ReadGroup | QFile::ExeGroup
                                             | QFile::ReadOther | QFile::ExeOther));

    const QByteArray oldPath = qgetenv("PATH");
    qputenv("PATH", (bin.path() + QStringLiteral(":/usr/bin:/usr/sbin:/bin:/sbin")).toUtf8());

    Rebase rebase(hurubase);
    QVERIFY(rebase.sudoReady());
    rebase.refresh();

    rebase.applyRebase(QStringLiteral("ghcr.io/fake/fake:latest"));
    QTRY_VERIFY_WITH_TIMEOUT(rebase.awaitingPrompt(), 6000);
    QVERIFY(rebase.promptText().contains(QStringLiteral("now?")));

    rebase.answerPrompt(true);
    QTRY_VERIFY_WITH_TIMEOUT(!rebase.running(), 10000);
    QCOMPARE(rebase.lastExit(), 0);
    QVERIFY(rebase.output().contains(QStringLiteral("APPLIED")));

    qputenv("PATH", oldPath);
}

QTEST_MAIN(HururebaseTests)
#include "hururebase_tests.moc"
