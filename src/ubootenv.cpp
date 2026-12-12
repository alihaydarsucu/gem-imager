/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (C) 2026 T3 Gemstone
 */

#include "ubootenv.h"
#include <QRegularExpression>

namespace UBootEnv {

static bool validName(const QByteArray &name)
{
    if (name.isEmpty())
        return false;
    for (char c : name) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
                     || (c >= '0' && c <= '9') || c == '_' || c == '.';
        if (!ok)
            return false;
    }
    return true;
}

QMap<QByteArray, QByteArray> parse(const QByteArray &ubootImg)
{
    QMap<QByteArray, QByteArray> env;
    int nul = ubootImg.indexOf('\0');
    while (nul >= 0 && nul + 1 < ubootImg.size()) {
        const int start = nul + 1;
        int end = ubootImg.indexOf('\0', start);
        if (end < 0)
            end = ubootImg.size();
        const int eq = ubootImg.indexOf('=', start);
        if (eq > start && eq < end) {
            const QByteArray name = ubootImg.mid(start, eq - start);
            if (validName(name))
                env.insert(name, ubootImg.mid(eq + 1, end - eq - 1));
        }
        nul = end < ubootImg.size() ? end : -1;
    }
    return env;
}

/* An actual "run <name>" invocation, not a longer name or a mention in text */
static bool runs(const QByteArray &script, const QByteArray &name)
{
    const QRegularExpression re(QString::fromLatin1("(?<![A-Za-z0-9_])run\\s+%1(?=[;\\s\"']|$)")
                                    .arg(QRegularExpression::escape(QString::fromLatin1(name))));
    return re.match(QString::fromLatin1(script)).hasMatch();
}

bool entersDfuMode(const QByteArray &ubootImg)
{
    const QMap<QByteArray, QByteArray> env = parse(ubootImg);
    const QByteArray bootcmd = env.value("bootcmd");
    if (runs(bootcmd, "bootcmd_dfu"))
        return true;
    return runs(bootcmd, "distro_bootcmd") && runs(env.value("distro_bootcmd"), "bootcmd_dfu");
}

}
