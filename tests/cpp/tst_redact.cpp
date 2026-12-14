/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (C) 2026 T3 Gemstone
 */

#include "crashlog.h"
#include <QtTest>

class TstRedact : public QObject
{
    Q_OBJECT
private slots:
    void keyMaterialIsMasked()
    {
        const QString in = "XML: <sharedKey><keyType>passPhrase</keyType><protected>false</protected>"
                           "<keyMaterial>hunter2 secret</keyMaterial></sharedKey>";
        const QString out = CrashLog::redactSecrets(in);
        QVERIFY(!out.contains("hunter2"));
        QVERIFY(out.contains("<keyMaterial>***</keyMaterial>"));
    }
    void keyedValuesStillMasked()
    {
        QCOMPARE(CrashLog::redactSecrets("wifipasswd=abc def"), QString("wifipasswd=*** def"));
    }
};

QTEST_MAIN(TstRedact)
#include "tst_redact.moc"
