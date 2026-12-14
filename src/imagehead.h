/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (C) 2026 T3 Gemstone
 */

#ifndef IMAGEHEAD_H
#define IMAGEHEAD_H

/*
 * The start of a disk image, up to the end of its first partition: what
 * customization writes into and what the boot binaries are read from.
 */

#include <functional>
#include <QString>
#include "bootpartition.h"

/* Nothing larger than this is held back for customization. The Gemstone boot
   partition ends at 129 MiB; a layout far beyond that is not one this was
   written for, and asking for gigabytes of temp space is what streaming avoids. */
extern const qint64 kMaxHeadSize; // 512 MiB

/*
 * Where the first partition ends, from the partition table at the start of the
 * image, or -1 if there is no table to read. Customization only ever touches
 * partition 1 (DeviceWrapper::fatPartition(1)), so everything it can change
 * lies before this offset.
 */
qint64 firstPartitionEnd(const char *buf, qint64 len);

/* Whether the file starts with a partition table: an uncompressed disk image.
   False with error set if it cannot be read. */
bool hasPartitionTable(const QString &imagePath, QString *error);

/* Extracted: headPath holds the image up to the end of partition 1.
   NotDiskImage: it decompresses into something without a partition table.
   TooLarge: partition 1 ends beyond kMaxHeadSize, a limit of this code and
   not a fault of the image. Failed: it could not be read or decompressed,
   or was cancelled. failure, if given, says why for TooLarge and Failed and
   is left empty otherwise. */
enum class HeadExtraction { Extracted, NotDiskImage, TooLarge, Failed };

// Decompresses imagePath up to the end of partition 1 into headPath.
HeadExtraction extractImageHead(const QString &imagePath, const QString &headPath,
                                const std::function<bool()> &isCancelled = {}, QString *failure = nullptr);

// Inspection of a local image, raw or compressed (tries raw first, then a temporary extracted head in CacheLocation).
// NotInspected (with the reason) when the inspection itself fails, e.g. no room for the temporary head.
BootPartitionInspection inspectLocalImage(const QString &imagePath, const std::function<bool()> &isCancelled = {});

#endif // IMAGEHEAD_H
