// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include "ui/pages/modplatform/ModPage.h"

namespace ResourceDownload {

namespace Nexus {
inline QString displayName()
{
    return "Nexus Mods";
}
inline QIcon icon()
{
    return QIcon::fromTheme("applications-internet");
}
inline QString id()
{
    return "nexus";
}
inline QString debugName()
{
    return "Nexus";
}
inline QString metaEntryBase()
{
    return "NexusMods";
}
}  // namespace Nexus

class NexusModPage : public ModPage {
    Q_OBJECT

   public:
    static NexusModPage* create(ModDownloadDialog* dialog, BaseInstance& instance)
    {
        return ModPage::create<NexusModPage>(dialog, instance);
    }

    NexusModPage(ModDownloadDialog* dialog, BaseInstance& instance);
    ~NexusModPage() override = default;

    bool shouldDisplay() const override { return true; }
    bool supportsFiltering() const override { return false; }

    inline auto displayName() const -> QString override { return Nexus::displayName(); }
    inline auto icon() const -> QIcon override { return Nexus::icon(); }
    inline auto id() const -> QString override { return Nexus::id(); }
    inline auto debugName() const -> QString override { return Nexus::debugName(); }
    inline auto metaEntryBase() const -> QString override { return Nexus::metaEntryBase(); }
    inline auto helpPage() const -> QString override { return "Mod-platform"; }

    std::unique_ptr<ModFilterWidget> createFilterWidget() override;

   protected:
    void prepareProviderCategories() override {}
};

}  // namespace ResourceDownload
