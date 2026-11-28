// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include "modplatform/ModIndex.h"

namespace ModPlatform {

// Normalized key for merging the same project across aggregators.
// Numeric slugs (Nexus mod ids) fall back to the display name.
QString projectMatchKey(const QString& slug, const QString& name);

// Lower rank is the preferred download source when a row lists several aggregators.
int providerRank(ResourceProvider provider);

enum class ListingAttach { Ignored, Appended, Promoted, ProviderTaken };

// Adds incoming to row, or promotes it to the primary listing. row is replaced on promotion.
ListingAttach attachListing(IndexedPack::Ptr& row, const IndexedPack::Ptr& incoming);

// Round-robin merge. providerLists must already be ordered by providerRank.
QList<IndexedPack::Ptr> interleaveProjectLists(const QList<QList<IndexedPack::Ptr>>& providerLists);

struct FoldedProjects {
    QList<int> changedRows;
    QList<IndexedPack::Ptr> appended;
};

// Merges incoming into rows that are already on screen. New rows are returned, not inserted.
FoldedProjects foldProjects(QList<IndexedPack::Ptr>& rows, const QList<IndexedPack::Ptr>& incoming);

}  // namespace ModPlatform
