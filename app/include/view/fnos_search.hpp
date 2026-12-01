#pragma once

#include <api/fnos/types.hpp>
#include <view/recycling_grid.hpp>
#include <functional>
#include <vector>

namespace fnos {

// One entry of the search result list.
struct SearchEntry {
    fnos::PlayListItem item;
    // Name of the actor the entry was found through, empty for direct matches.
    std::string actor;
};

// The fnOS search API returns every media type (Movie / Episode / Season / TV /
// Video / LiveChannel / Directory / Person), all of them are kept in the result
// list. Person entries are expanded with the works of the actor, so searching an
// actor also lists the matching show titles.
class SearchResolver {
public:
    using Callback = std::function<void(const std::vector<SearchEntry>&)>;

    static void resolve(const std::vector<fnos::PlayListItem>& results, Callback callback);
};

// Data source of the search result grid.
class FnosSearchDataSource : public RecyclingGridDataSource {
public:
    using OnItemSelect = std::function<void()>;

    explicit FnosSearchDataSource(const std::vector<fnos::SearchEntry>& entries,
                                  OnItemSelect onSelect = nullptr);

    size_t getItemCount() override;

    RecyclingGridItem* cellForRow(RecyclingView* recycler, size_t index) override;

    void onItemSelected(brls::Box* recycler, size_t index) override;

    void clearData() override;

private:
    std::vector<fnos::SearchEntry> entries;
    OnItemSelect onSelect;
};

}  // namespace fnos