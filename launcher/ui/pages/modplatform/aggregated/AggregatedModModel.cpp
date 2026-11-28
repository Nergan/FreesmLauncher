// SPDX-License-Identifier: GPL-3.0-only

#include "AggregatedModModel.h"

#include <QMessageBox>
#include <algorithm>

#include "modplatform/helpers/ProjectMatch.h"
#include "tasks/Task.h"
#include "ui/widgets/ProjectItem.h"

namespace ResourceDownload {

namespace {

constexpr int s_pageSize = 25;

class SearchBarrier : public Task {
   public:
    SearchBarrier() : Task(false)
    {
        setObjectName("AllPlatforms::Search");
        setAbortable(true);
    }

    void track(Task::Ptr job) { m_jobs.append(std::move(job)); }
    bool wasAborted() const { return m_aborted; }

    void completeOk()
    {
        if (isRunning())
            emitSucceeded();
    }

    bool abort() override
    {
        m_aborted = true;
        const auto jobs = m_jobs;
        for (const auto& job : jobs) {
            if (job && job->isRunning())
                job->abort();
        }
        if (isRunning())
            emitAborted();
        return true;
    }

   protected:
    void executeTask() override {}

   private:
    QList<Task::Ptr> m_jobs;
    bool m_aborted = false;
};

std::optional<ResourceAPI::SortingMethod> mapSort(ResourceAPI* api, const std::optional<ResourceAPI::SortingMethod>& selected)
{
    QString want = "relevance";
    if (selected.has_value()) {
        const QString common = selected->name;
        switch (api->provider()) {
            case ModPlatform::ResourceProvider::MODRINTH:
                if (common == "downloads" || common == "updated" || common == "relevance")
                    want = common;
                break;
            case ModPlatform::ResourceProvider::FLAME:
                if (common == "downloads")
                    want = "TotalDownloads";
                else if (common == "updated")
                    want = "LastUpdated";
                else
                    want = "Featured";
                break;
            case ModPlatform::ResourceProvider::NEXUS:
                if (common == "downloads")
                    want = "downloads";
                else if (common == "updated")
                    want = "updatedAt";
                else
                    want = "relevance";
                break;
        }
    }

    const auto methods = api->getSortingMethods();
    for (const auto& method : methods) {
        if (method.name == want)
            return method;
    }
    if (methods.isEmpty())
        return {};
    return methods.first();
}

}  // namespace

struct AggregatedModModel::SearchAccum {
    int pending = 0;
    bool sealed = false;
    bool finished = false;
    bool anyFullPage = false;
    QHash<int, QList<ModPlatform::IndexedPack::Ptr>> byProvider;
    QSet<int> exhausted;
    QStringList errors;
    SearchBarrier* barrier = nullptr;
};

AggregatedModModel::AggregatedModModel(BaseInstance& instance, std::vector<std::unique_ptr<ResourceAPI>> apis)
    : ModModel(instance, apis.at(0).release(), QStringLiteral("All platforms"), QStringLiteral("AllPlatformPacks"))
{
    m_apis.append(m_api.get());
    for (size_t i = 1; i < apis.size(); ++i) {
        if (!apis[i])
            continue;
        m_extraApis.push_back(std::move(apis[i]));
        m_apis.append(m_extraApis.back().get());
    }
}

QVariant AggregatedModModel::data(const QModelIndex& index, int role) const
{
    if (role != UserDataTypes::PROVIDERS)
        return ModModel::data(index, role);

    const auto pack = ModModel::data(index, Qt::UserRole).value<ModPlatform::IndexedPack::Ptr>();
    if (!pack)
        return {};

    QList<ModPlatform::IndexedPack::Ptr> listings;
    listings.append(pack);
    listings.append(pack->alternates);
    std::sort(listings.begin(), listings.end(), [](const ModPlatform::IndexedPack::Ptr& left, const ModPlatform::IndexedPack::Ptr& right) {
        if (!left || !right)
            return static_cast<bool>(left);
        return ModPlatform::providerRank(left->provider) < ModPlatform::providerRank(right->provider);
    });

    QStringList names;
    for (const auto& listing : listings) {
        if (!listing)
            continue;
        const QString name = ModPlatform::ProviderCapabilities::readableName(listing->provider);
        if (!name.isEmpty() && !names.contains(name))
            names.append(name);
    }
    return names.join(", ");
}

QList<ResourceAPI::SortingMethod> AggregatedModModel::getSortingMethods() const
{
    return { { 1, "relevance", tr("Sort by Relevance") },
             { 2, "downloads", tr("Sort by Downloads") },
             { 3, "updated", tr("Sort by Last Updated") } };
}

bool AggregatedModModel::activateListing(const QModelIndex& index, ModPlatform::ResourceProvider provider)
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_packs.size())
        return false;
    auto row = m_packs[index.row()];
    if (!row)
        return false;
    if (row->provider == provider)
        return true;

    ModPlatform::IndexedPack::Ptr chosen;
    for (const auto& alternate : row->alternates) {
        if (alternate && alternate->provider == provider) {
            chosen = alternate;
            break;
        }
    }
    if (!chosen)
        return false;

    QList<ModPlatform::IndexedPack::Ptr> rest;
    rest.append(row);
    for (const auto& alternate : row->alternates) {
        if (alternate && alternate->provider != provider)
            rest.append(alternate);
    }
    row->alternates.clear();
    chosen->alternates = rest;
    m_packs[index.row()] = chosen;
    emit dataChanged(index, index);
    emit providerListingsChanged(index);
    return true;
}

QVariant AggregatedModModel::getInstalledPackVersion(ModPlatform::IndexedPack::Ptr pack) const
{
    if (auto version = ModModel::getInstalledPackVersion(pack); version.isValid())
        return version;
    if (!pack)
        return {};
    for (const auto& alternate : pack->alternates) {
        if (!alternate)
            continue;
        if (auto version = ModModel::getInstalledPackVersion(alternate); version.isValid())
            return version;
    }
    return {};
}

bool AggregatedModModel::isPackInstalled(ModPlatform::IndexedPack::Ptr pack) const
{
    if (ModModel::isPackInstalled(pack))
        return true;
    if (!pack)
        return false;
    for (const auto& alternate : pack->alternates) {
        if (alternate && ModModel::isPackInstalled(alternate))
            return true;
    }
    return false;
}

ResourceAPI* AggregatedModModel::apiFor(ModPlatform::ResourceProvider provider) const
{
    for (auto* api : m_apis) {
        if (api && api->provider() == provider)
            return api;
    }
    return ModModel::apiFor(provider);
}

ModPlatform::IndexedPack::Ptr AggregatedModModel::reuseSelected(ModPlatform::IndexedPack::Ptr pack) const
{
    if (!pack)
        return pack;
    for (const auto& selected : m_selected) {
        const auto existing = selected->getPack();
        if (existing && existing->provider == pack->provider && existing->addonId == pack->addonId)
            return existing;
    }
    return pack;
}

void AggregatedModModel::refresh()
{
    ++m_searchGeneration;
    if (hasActiveSearchJob())
        m_search_state = SearchState::ResetRequested;
    ModModel::refresh();
}

void AggregatedModModel::search()
{
    if (hasActiveSearchJob())
        return;

    const int generation = ++m_searchGeneration;
    if (m_next_search_offset == 0)
        m_providerExhausted.clear();

    auto args = createSearchArguments();
    // Category ids belong to one provider and would be sent unchanged to the others.
    args.categoryIds.reset();
    const auto selectedSort = args.sorting;

    QList<ResourceAPI*> active;
    for (auto* api : m_apis) {
        if (api && !m_providerExhausted.contains(static_cast<int>(api->provider())))
            active.append(api);
    }
    if (active.isEmpty()) {
        m_search_state = SearchState::Finished;
        return;
    }

    auto accum = std::make_shared<SearchAccum>();
    auto barrier = makeShared<SearchBarrier>();
    accum->barrier = barrier.get();
    QList<Task::Ptr> jobs;

    for (auto* api : active) {
        auto localArgs = args;
        localArgs.sorting = mapSort(api, selectedSort);
        if (api->provider() != ModPlatform::ResourceProvider::MODRINTH)
            localArgs.openSource = false;

        const auto provider = api->provider();
        ResourceAPI::Callback<QList<ModPlatform::IndexedPack::Ptr>> callbacks;
        callbacks.on_succeed = [this, generation, accum, provider](QList<ModPlatform::IndexedPack::Ptr>& list) {
            if (!s_running_models.constFind(this).value() || generation != m_searchGeneration)
                return;
            if (list.size() >= s_pageSize)
                accum->anyFullPage = true;
            else
                accum->exhausted.insert(static_cast<int>(provider));
            accum->byProvider.insert(static_cast<int>(provider), list);
            finishProvider(generation, accum);
        };
        callbacks.on_fail = [this, generation, accum, provider](QString reason, int) {
            if (!s_running_models.constFind(this).value() || generation != m_searchGeneration)
                return;
            accum->exhausted.insert(static_cast<int>(provider));
            accum->errors.append(QString("%1: %2").arg(ModPlatform::ProviderCapabilities::readableName(provider), reason));
            finishProvider(generation, accum);
        };
        callbacks.on_abort = [this, generation, accum] {
            if (!s_running_models.constFind(this).value() || generation != m_searchGeneration)
                return;
            finishProvider(generation, accum);
        };

        auto job = api->searchProjects(std::move(localArgs), std::move(callbacks));
        if (!job) {
            // searchProjects reports a synchronous failure through on_fail. Record it if that did not run.
            if (!accum->exhausted.contains(static_cast<int>(provider))) {
                accum->exhausted.insert(static_cast<int>(provider));
                accum->errors.append(ModPlatform::ProviderCapabilities::readableName(provider));
            }
            continue;
        }
        barrier->track(job);
        jobs.append(job);
    }

    accum->pending = jobs.size();
    accum->sealed = true;
    if (jobs.isEmpty()) {
        m_providerExhausted.unite(accum->exhausted);
        m_search_state = SearchState::Finished;
        if (!accum->errors.isEmpty() && m_packs.isEmpty()) {
            QMessageBox::critical(nullptr, tr("Error"), tr("Could not search mod providers.\n%1").arg(accum->errors.join("\n")));
        }
        return;
    }

    connect(barrier.get(), &Task::aborted, this, [this] {
        if (!s_running_models.constFind(this).value())
            return;
        if (m_search_state == SearchState::ResetRequested)
            searchRequestAborted();
        else
            m_search_state = SearchState::Finished;
    });

    runSearchJob(barrier);
    for (const auto& job : jobs)
        job->start();
}

void AggregatedModModel::finishProvider(int generation, const std::shared_ptr<SearchAccum>& accum)
{
    if (!s_running_models.constFind(this).value() || generation != m_searchGeneration)
        return;
    // A provider can fail inside searchProjects before the pending count is armed.
    if (!accum->sealed || accum->finished)
        return;

    accum->pending--;
    if (accum->pending > 0)
        return;
    accum->finished = true;

    const QList<ModPlatform::ResourceProvider> order = { ModPlatform::ResourceProvider::MODRINTH, ModPlatform::ResourceProvider::FLAME,
                                                         ModPlatform::ResourceProvider::NEXUS };
    QList<QList<ModPlatform::IndexedPack::Ptr>> groups;
    for (auto provider : order) {
        const auto it = accum->byProvider.constFind(static_cast<int>(provider));
        if (it == accum->byProvider.constEnd())
            continue;
        QList<ModPlatform::IndexedPack::Ptr> filtered;
        for (auto pack : it.value()) {
            pack = reuseSelected(pack);
            if (pack && checkFilters(pack))
                filtered.append(pack);
        }
        if (!filtered.isEmpty())
            groups.append(filtered);
    }

    const auto merged = ModPlatform::interleaveProjectLists(groups);
    const auto folded = ModPlatform::foldProjects(m_packs, merged);
    for (int row : folded.changedRows) {
        if (row < 0 || row >= m_packs.size())
            continue;
        const QModelIndex modelIndex = index(row, 0);
        emit dataChanged(modelIndex, modelIndex);
        emit providerListingsChanged(modelIndex);
    }
    if (!folded.appended.isEmpty()) {
        const int first = m_packs.size();
        beginInsertRows(QModelIndex(), first, first + folded.appended.size() - 1);
        m_packs.append(folded.appended);
        endInsertRows();
    }

    m_providerExhausted.unite(accum->exhausted);
    if (accum->anyFullPage) {
        m_next_search_offset += s_pageSize;
        m_search_state = SearchState::CanFetchMore;
    } else {
        m_search_state = SearchState::Finished;
    }

    if (!accum->errors.isEmpty()) {
        qWarning() << "Aggregated mod search:" << accum->errors.join("; ");
        if (m_packs.isEmpty()) {
            QMessageBox::critical(nullptr, tr("Error"), tr("Could not search mod providers.\n%1").arg(accum->errors.join("\n")));
        }
    }

    if (accum->barrier && accum->barrier->isRunning() && !accum->barrier->wasAborted())
        accum->barrier->completeOk();
}

}  // namespace ResourceDownload
