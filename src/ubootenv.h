/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (C) 2026 T3 Gemstone
 */

#ifndef UBOOTENV_H
#define UBOOTENV_H

#include <QByteArray>
#include <QMap>

namespace UBootEnv {

// Default environment embedded in a u-boot.img: NUL-separated "name=value" strings.
// Only strings that start right after a NUL count; a later definition of a name replaces an earlier one.
QMap<QByteArray, QByteArray> parse(const QByteArray &ubootImg);

// True when the effective bootcmd runs bootcmd_dfu, directly or via a distro_bootcmd that runs it.
bool entersDfuMode(const QByteArray &ubootImg);

}

#endif
