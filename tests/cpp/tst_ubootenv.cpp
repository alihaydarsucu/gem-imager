/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (C) 2026 T3 Gemstone
 */

#include "ubootenv.h"
#include <QtTest>

static QByteArray blob(const QList<QByteArray> &env)
{
    QByteArray b(300, '\x7f');
    b.append('\0');
    for (const QByteArray &e : env) {
        b.append(e);
        b.append('\0');
    }
    b.append('\0');
    b.append(QByteArray(300, '\x55'));
    return b;
}

class TstUBootEnv : public QObject
{
    Q_OBJECT
private slots:
    void t3ServerEnv()
    {
        QVERIFY(UBootEnv::entersDfuMode(blob({
            "bootcmd=run envboot; run distro_bootcmd",
            "distro_bootcmd=if test \"${bootdev}\" = \"dfu\"; then run bootcmd_dfu; else run bootcmd_mmc; fi",
            "bootcmd_dfu=echo; dfu 0 mmc 0"})));
    }
    void androidEnvLastBootcmdWins()
    {
        QVERIFY(!UBootEnv::entersDfuMode(blob({
            "bootcmd=run distro_bootcmd",
            "distro_bootcmd=if test \"${bootdev}\" = \"dfu\"; then run bootcmd_dfu; fi",
            "bootcmd_dfu=echo",
            "bootcmd=mmc partconf 0 1 1 0; mmc bootbus 0 2 0 0; bootflow scan -lb"})));
    }
    void noDfuAtAll()
    {
        QVERIFY(!UBootEnv::entersDfuMode(blob({"bootcmd=run bootcmd_mmc", "bootcmd_mmc=mmc dev 0"})));
    }
    void dfuMentionedButNotReached()
    {
        QVERIFY(!UBootEnv::entersDfuMode(blob({
            "bootcmd=run distro_bootcmd", "distro_bootcmd=run bootcmd_mmc",
            "help_text=see bootcmd_dfu", "bootcmd_dfu=echo"})));
    }
    void directAndLookalikeNames()
    {
        QVERIFY(UBootEnv::entersDfuMode(blob({"bootcmd=run bootcmd_dfu"})));
        QVERIFY(!UBootEnv::entersDfuMode(blob({"bootcmd=run bootcmd_dfu_old"})));
    }
};

QTEST_MAIN(TstUBootEnv)
#include "tst_ubootenv.moc"
