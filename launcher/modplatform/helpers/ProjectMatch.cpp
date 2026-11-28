// SPDX-License-Identifier: GPL-3.0-only

#include "ProjectMatch.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace ModPlatform {

QString projectMatchKey(const QString& slug, const QString& name)
{
    const QString slugTrimmed = slug.trimmed();
    bool numeric = false;
    if (!slugTrimmed.isEmpty())
        slugTrimmed.toLongLong(&numeric);

    QString raw = (slugTrimmed.isEmpty() || numeric) ? name : slugTrimmed;
    raw = raw.toLower();
    raw.replace(QRegularExpression("\\([^)]*\\)"), " ");
    raw.replace(QRegularExpression("[-_\\s]+(fabric|forge|neoforge|quilt|liteloader)\\b"), " ");
    raw.remove(QRegularExpression("[^a-z0-9]+"));
    return raw;
}

int providerRank(ResourceProvider provider)
{
    switch (provider) {
        case ResourceProvider::MODRINTH:
            return 0;
        case ResourceProvider::FLAME:
            return 1;
        case ResourceProvider::NEXUS:
            return 2;
        default:
            return 100;
    }
}

namespace {

bool sameListing(const IndexedPack& left, const IndexedPack& right)
{
    return left.provider == right.provider && left.addonId == right.addonId;
}

bool hasProvider(const IndexedPack& row, ResourceProvider provider)
{
    if (row.provider == provider)
        return true;
    for (const auto& alternate : row.alternates) {
        if (alternate && alternate->provider == provider)
            return true;
    }
    return false;
}

}  // namespace

ListingAttach attachListing(IndexedPack::Ptr& row, const IndexedPack::Ptr& incoming)
{
    if (!row || !incoming)
        return ListingAttach::Ignored;
    if (sameListing(*row, *incoming))
        return ListingAttach::Ignored;
    for (const auto& alternate : row->alternates) {
        if (alternate && sameListing(*alternate, *incoming))
            return ListingAttach::Ignored;
    }
    if (hasProvider(*row, incoming->provider))
        return ListingAttach::ProviderTaken;

    if (providerRank(incoming->provider) < providerRank(row->provider)) {
        QList<IndexedPack::Ptr> alternates = row->alternates;
        row->alternates.clear();
        alternates.prepend(row);
        incoming->alternates = alternates;
        row = incoming;
        return ListingAttach::Promoted;
    }

    row->alternates.append(incoming);
    return ListingAttach::Appended;
}

QList<IndexedPack::Ptr> interleaveProjectLists(const QList<QList<IndexedPack::Ptr>>& providerLists)
{
    QList<IndexedPack::Ptr> rows;
    QList<int> cursors(providerLists.size(), 0);
    QHash<QString, int> keyIndex;
    bool progressed = true;
    while (progressed) {
        progressed = false;
        for (int group = 0; group < providerLists.size(); ++group) {
            if (cursors[group] >= providerLists[group].size())
                continue;
            auto pack = providerLists[group][cursors[group]++];
            progressed = true;
            if (!pack)
                continue;

            const QString key = projectMatchKey(pack->slug, pack->name);
            if (!key.isEmpty() && keyIndex.contains(key)) {
                const auto action = attachListing(rows[keyIndex.value(key)], pack);
                if (action == ListingAttach::ProviderTaken)
                    rows.append(pack);
                continue;
            }
            if (!key.isEmpty())
                keyIndex.insert(key, rows.size());
            rows.append(pack);
        }
    }
    return rows;
}

FoldedProjects foldProjects(QList<IndexedPack::Ptr>& rows, const QList<IndexedPack::Ptr>& incoming)
{
    FoldedProjects result;
    QHash<QString, int> keyIndex;
    QSet<const IndexedPack*> seen;
    for (int row = 0; row < rows.size(); ++row) {
        if (!rows[row])
            continue;
        const QString key = projectMatchKey(rows[row]->slug, rows[row]->name);
        if (!key.isEmpty() && !keyIndex.contains(key))
            keyIndex.insert(key, row);
    }

    const auto listed = [&rows, &result](const IndexedPack::Ptr& pack) {
        const auto contains = [&pack](const QList<IndexedPack::Ptr>& list) {
            for (const auto& row : list) {
                if (!row)
                    continue;
                if (row.get() == pack.get())
                    return true;
                for (const auto& alternate : row->alternates) {
                    if (alternate && alternate.get() == pack.get())
                        return true;
                }
            }
            return false;
        };
        return contains(rows) || contains(result.appended);
    };

    const auto place = [&](auto& self, const IndexedPack::Ptr& pack) -> void {
        if (!pack || seen.contains(pack.get()))
            return;
        seen.insert(pack.get());

        const bool present = listed(pack);
        const auto extras = pack->alternates;
        if (!present)
            pack->alternates.clear();

        if (!present) {
            const QString key = projectMatchKey(pack->slug, pack->name);
            if (!key.isEmpty() && keyIndex.contains(key)) {
                const int index = keyIndex.value(key);
                ListingAttach action = ListingAttach::Ignored;
                if (index < rows.size())
                    action = attachListing(rows[index], pack);
                else if (index - rows.size() < result.appended.size())
                    action = attachListing(result.appended[index - rows.size()], pack);

                if (action == ListingAttach::Appended || action == ListingAttach::Promoted)
                    result.changedRows.append(index);
                else if (action == ListingAttach::ProviderTaken)
                    result.appended.append(pack);
            } else {
                result.appended.append(pack);
                if (!key.isEmpty())
                    keyIndex.insert(key, rows.size() + result.appended.size() - 1);
            }
        }

        for (const auto& extra : extras)
            self(self, extra);
    };

    for (const auto& pack : incoming)
        place(place, pack);
    return result;
}

}  // namespace ModPlatform
