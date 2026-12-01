#include "view/fnos_search.hpp"
#include "view/fnos_source.hpp"
#include "view/video_card.hpp"
#include "api/fnos/client.hpp"
#include "utils/image.hpp"

#include <borealis/core/logger.hpp>

namespace fnos {

namespace {
// Number of works loaded for a matched actor.
constexpr int PERSON_PAGE_SIZE = 30;
}  // namespace

void SearchResolver::resolve(const std::vector<fnos::PlayListItem>& results, Callback callback) {
    std::vector<fnos::PlayListItem> medias;
    std::vector<fnos::PlayListItem> persons;
    for (const auto& item : results) {
        if (item.isPerson()) {
            persons.push_back(item);
        } else {
            medias.push_back(item);
        }
    }

    if (persons.empty()) {
        std::vector<SearchEntry> entries;
        entries.reserve(medias.size());
        for (const auto& item : medias) {
            entries.push_back({item, ""});
        }
        if (callback) callback(entries);
        return;
    }

    auto pending = std::make_shared<int>(static_cast<int>(persons.size()));
    auto works = std::make_shared<std::vector<std::vector<fnos::PlayListItem>>>(persons.size());

    auto finish = [pending, works, medias, persons, callback]() {
        if (--(*pending) > 0) return;

        std::vector<SearchEntry> entries;
        entries.reserve(medias.size());
        for (const auto& item : medias) {
            entries.push_back({item, ""});
        }

        for (size_t i = 0; i < persons.size(); i++) {
            const auto& list = (*works)[i];
            // Keep the actor entry itself, so every result type stays searchable
            entries.push_back({persons[i], ""});
            // The works of the actor are listed right below it
            for (const auto& item : list) {
                bool duplicated = false;
                for (const auto& entry : entries) {
                    if (!item.guid.empty() && entry.item.guid == item.guid) {
                        duplicated = true;
                        break;
                    }
                }
                if (!duplicated) {
                    entries.push_back({item, persons[i].title});
                }
            }
        }

        if (callback) callback(entries);
    };

    for (size_t i = 0; i < persons.size(); i++) {
        std::string guid = persons[i].getPersonGuid();
        if (guid.empty()) {
            finish();
            continue;
        }
        FnosClient::instance().getActorMediaList(
            guid, 1, PERSON_PAGE_SIZE,
            [pending, works, finish, i](const ItemListResponse& resp) {
                (*works)[i] = resp.list;
                finish();
            },
            [pending, works, finish, i](const std::string& err) {
                brls::Logger::warning("SearchResolver: person media list failed: {}", err);
                (*works)[i] = {};
                finish();
            });
    }
}

FnosSearchDataSource::FnosSearchDataSource(const std::vector<fnos::SearchEntry>& entries,
                                           OnItemSelect onSelect)
    : entries(entries), onSelect(std::move(onSelect)) {}

size_t FnosSearchDataSource::getItemCount() { return this->entries.size(); }

RecyclingGridItem* FnosSearchDataSource::cellForRow(RecyclingView* recycler, size_t index) {
    VideoCardCell* cell = dynamic_cast<VideoCardCell*>(recycler->dequeueReusableCell("Cell"));
    if (!cell) {
        cell = VideoCardCell::create();
    }
    if (index >= this->entries.size()) return cell;

    const auto& entry = this->entries[index];
    const auto& item = entry.item;

    cell->labelTitle->setText(item.getDisplayTitle());
    // Subtitle shows the result type, or the actor the entry was found through
    cell->labelExt->setText(entry.actor.empty() ? fnos::typeLabel(item.type) : entry.actor);
    cell->labelRating->setText(fnos::formatVoteAverage(item.vote_average));
    cell->setWatched(item.watched == 1);

    if (item.duration > 0 && item.ts > 0) {
        float progress = static_cast<float>(item.ts) / static_cast<float>(item.duration);
        if (progress > 0.0f && progress < 1.0f) {
            cell->rectProgress->setVisibility(brls::Visibility::VISIBLE);
            cell->rectProgress->setWidthPercentage(progress * 100.0f);
        } else {
            cell->rectProgress->setVisibility(brls::Visibility::GONE);
        }
    } else {
        cell->rectProgress->setVisibility(brls::Visibility::GONE);
    }

    // Load scaled cover image (w=300 to minimize Switch RAM consumption)
    std::string posterUrl = fnos::FnosClient::instance().getPosterUrl(item.poster, 300);
    if (!posterUrl.empty()) {
        Image::with(cell->picture, posterUrl, fnos::FnosClient::instance().getImageHeaders(posterUrl));
    } else {
        cell->picture->setImageFromRes("img/video-card-bg.png");
    }

    auto onSelectCb = this->onSelect;
    cell->registerClickAction([item, onSelectCb](brls::View* view) {
        if (onSelectCb) onSelectCb();
        FnosDataSource::handleItemClick(item);
        return true;
    });

    return cell;
}

void FnosSearchDataSource::onItemSelected(brls::Box* recycler, size_t index) {
    if (index < this->entries.size()) {
        if (this->onSelect) this->onSelect();
        FnosDataSource::handleItemClick(this->entries[index].item);
    }
}

void FnosSearchDataSource::clearData() { this->entries.clear(); }

}  // namespace fnos