// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <memory>
#include <vector>

#include "ui/pages/modplatform/ModModel.h"

namespace ResourceDownload {

class AggregatedModModel : public ModModel {
    Q_OBJECT

   public:
    AggregatedModModel(BaseInstance& instance, std::vector<std::unique_ptr<ResourceAPI>> apis);

    auto data(const QModelIndex& index, int role) const -> QVariant override;
    auto getSortingMethods() const -> QList<ResourceAPI::SortingMethod> override;
    bool activateListing(const QModelIndex& index, ModPlatform::ResourceProvider provider) override;
    auto getInstalledPackVersion(ModPlatform::IndexedPack::Ptr pack) const -> QVariant override;

   public slots:
    void search() override;
    void refresh() override;

   protected:
    auto apiFor(ModPlatform::ResourceProvider provider) const -> ResourceAPI* override;
    bool isPackInstalled(ModPlatform::IndexedPack::Ptr pack) const override;

   private:
    struct SearchAccum;

    void finishProvider(int generation, const std::shared_ptr<SearchAccum>& accum);
    ModPlatform::IndexedPack::Ptr reuseSelected(ModPlatform::IndexedPack::Ptr pack) const;

    QList<ResourceAPI*> m_apis;
    std::vector<std::unique_ptr<ResourceAPI>> m_extraApis;
    QSet<int> m_providerExhausted;
    int m_searchGeneration = 0;
};

}  // namespace ResourceDownload
