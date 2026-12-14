/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (C) 2026 T3 Gemstone
 */

#ifndef FATIMAGE_H
#define FATIMAGE_H

#include <QByteArray>
#include <QList>
#include <QString>
#include <QTemporaryFile>

enum class FatKind { Fat12, Fat16 };

struct FatFile {
    QByteArray shortName83;        // e.g. "TIBOOT3 BIN" (11 bytes, space padded)
    QByteArray contents;
    quint8 attr = 0x20;
    quint8 ntRes = 0x18;           // lower-case base and extension
    QString longName;              // empty: no LFN entries; else LFN entries precede the short entry
};

// Whole disk image: partition table (MBR, or GPT when gpt=true) + partition 1 at LBA 2048 holding the FAT.
// volumeLabel non-empty: first root entry is a volume label (attr 0x08).
// A non-empty longName is written as VFAT long file name entries ahead of the short entry.
QByteArray makeFatDisk(FatKind kind, const QList<FatFile> &files, const QByteArray &volumeLabel = {},
                       bool gpt = false, int clustersPerFile = 1);

// Writes bytes to a QTemporaryFile and returns its path.
QString writeTemp(QTemporaryFile &f, const QByteArray &bytes);

#endif
