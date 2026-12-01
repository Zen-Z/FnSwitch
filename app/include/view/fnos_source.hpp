#pragma once

#include "api/fnos/types.hpp"
#include "view/recycling_grid.hpp"
#include <functional>
#include <vector>

class FnosDataSource : public RecyclingGridDataSource {
public:
    FnosDataSource(const std::vector<fnos::PlayListItem>& items, bool isContinueWatch = false,
                   std::function<void()> onRefresh = nullptr);
    ~FnosDataSource() override = default;

    size_t getItemCount() override { return items.size(); }
    RecyclingGridItem* cellForRow(RecyclingView* recycler, size_t index) override;
    void onItemSelected(brls::Box* recycler, size_t index) override;
    void clearData() override { items.clear(); }

    void appendData(const std::vector<fnos::PlayListItem>& data);
    const std::vector<fnos::PlayListItem>& getItems() const { return items; }
    void setItems(const std::vector<fnos::PlayListItem>& newItems) { items = newItems; }

    static void handleItemClick(const fnos::PlayListItem& item);
    static void playItem(const fnos::PlayListItem& item, bool fromStart = false);

private:
    std::vector<fnos::PlayListItem> items;
    bool isContinueWatch = false;
    std::function<void()> onRefresh;
};
