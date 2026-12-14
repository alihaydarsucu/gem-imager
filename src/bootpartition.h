/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (C) 2026 T3 Gemstone
 */

#ifndef BOOTPARTITION_H
#define BOOTPARTITION_H

/*
 * Inspection of the boot partition (partition 1) of an uncompressed disk
 * image, or of the decompressed start of one.
 */

#include <QByteArray>
#include <QString>

enum class BootBinariesResult { Found, Absent, Unreadable };

struct BootBinaries {
    BootBinariesResult result = BootBinariesResult::Absent;
    QByteArray contents[3];   /* tiboot3.bin, tispl.bin, u-boot.img */
    QString reason;
};

/* Absent: no partition table, partition 1 is not FAT, or a file is missing.
   Unreadable: partition 1 is FAT but cannot be read (unsupported FAT type,
   or any error once a file is known to be there). */
BootBinaries readBootBinaries(const QString &rawImagePath);

enum class CustomizationSupport { Supported = 0, NotGemstone = 1, Unreadable = 2, NotInspected = 3 };

struct BootPartitionInspection {
    CustomizationSupport support = CustomizationSupport::NotInspected;
    QString reason;
};

/* Supported: partition 1 is a readable FAT holding config.ini,
   gemstone-image-rd-t3-gem-o1.cpio.gz or gemstone-image-rd-beagley-ai.cpio.gz.
   NotGemstone: readable, but none of them, or
   no partition table / not FAT. Unreadable: unsupported FAT type or read error.
   NotInspected: the file cannot be opened. */
BootPartitionInspection inspectBootPartition(const QString &rawImagePath);

#endif // BOOTPARTITION_H
