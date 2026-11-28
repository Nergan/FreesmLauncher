// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <memory>
#include <vector>

#include "ui/pages/modplatform/ModPage.h"

class ResourceAPI;

namespace ResourceDownload {

class AggregatedModPage : public ModPage {
    Q_OBJECT

   public:
    static AggregatedModPage* create(ModDownloadDialog* dialog, BaseInstance& instance, std::vector<std::unique_ptr<ResourceAPI>> apis);

    AggregatedModPage(ModDownloadDialog* dialog, BaseInstance& instance, std::vector<std::unique_ptr<ResourceAPI>> apis);
    ~AggregatedModPage() override = default;

    bool shouldDisplay() const override { return true; }

    inline auto displayName() const -> QString override { return tr("All platforms"); }
    inline auto icon() const -> QIcon override { return QIcon::fromTheme("search"); }
    inline auto id() const -> QString override { return "all-platforms"; }
    inline auto debugName() const -> QString override { return "AllPlatforms"; }
    inline auto metaEntryBase() const -> QString override { return "AllPlatformPacks"; }
    inline auto helpPage() const -> QString override { return "Mod-platform"; }

    std::unique_ptr<ModFilterWidget> createFilterWidget() override;

   protected:
    void prepareProviderCategories() override {}
};

}  // namespace ResourceDownload
