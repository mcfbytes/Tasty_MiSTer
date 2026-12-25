// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/page_stack.h"

#include <memory>
#include <utility>

#include "infra/tally.h"

namespace mister::ui {

void PageStack::push(std::unique_ptr<Page> p) {
    if (p == nullptr)
        return;
    pages_.push_back(static_cast<std::unique_ptr<Page>&&>(p));
}

void PageStack::pop() {
    if (pages_.empty())
        return;
    retired_refusals_.add(pages_.back()->refusals());
    pages_.pop_back();
}

void PageStack::replace(std::unique_ptr<Page> p) {
    if (!pages_.empty()) {
        retired_refusals_.add(pages_.back()->refusals());
        pages_.pop_back();
    }
    push(static_cast<std::unique_ptr<Page>&&>(p));
}

void PageStack::clear() noexcept {
    for (const std::unique_ptr<Page>& p : pages_)
        retired_refusals_.add(p->refusals());
    pages_.clear();
}

std::unique_ptr<Page> PageStack::take_top() noexcept {
    if (pages_.empty())
        return nullptr;
    std::unique_ptr<Page> top = std::move(pages_.back());
    pages_.pop_back();
    return top;
}

infra::Tally PageStack::page_refusals() const noexcept {
    infra::Tally n = retired_refusals_;
    for (const std::unique_ptr<Page>& p : pages_)
        n.add(p->refusals());
    return n;
}

bool PageStack::any_bt_pairing() const noexcept {
    for (const std::unique_ptr<Page>& p : pages_) {
        if (p->bt_pairing_active())
            return true;
    }
    return false;
}

ConnectDemand PageStack::connect_demand() const noexcept {
    ConnectDemand demand{};
    for (const std::unique_ptr<Page>& p : pages_)
        demand = demand.merged_with(p->connect_demand());
    return demand;
}

app::StatusDemand PageStack::status_demand() const noexcept {
    app::StatusDemand demand{};
    for (const std::unique_ptr<Page>& p : pages_)
        demand = demand.merged_with(p->status_demand());
    return demand;
}

bool PageStack::any_runs_a_process() const noexcept {
    for (const std::unique_ptr<Page>& p : pages_) {
        if (p->runs_a_process())
            return true;
    }
    return false;
}

bool PageStack::holds(PageId id) const noexcept {
    for (const std::unique_ptr<Page>& p : pages_) {
        if (p->id() == id)
            return true;
    }
    return false;
}

bool PageStack::any_takes_focus() const noexcept {
    return focus_top().has_value();
}

infra::OptRef<const std::unique_ptr<Page>> PageStack::focus_slot_() const noexcept {
    for (auto it = pages_.rbegin(); it != pages_.rend(); ++it) {
        const PageKeys keys = (*it)->facts().keys;
        if (keys == PageKeys::Below)
            continue;
        if (keys == PageKeys::Menu)
            return infra::OptRef<const std::unique_ptr<Page>>{*it};
        return {};
    }
    return {};
}

infra::OptRef<const Page> PageStack::focus_top() const noexcept {
    const infra::OptRef<const std::unique_ptr<Page>> slot = focus_slot_();
    return slot ? infra::opt_ref_of<const Page>(slot->get()) : infra::OptRef<const Page>{};
}

infra::OptRef<Page> PageStack::focus_top() noexcept {
    const infra::OptRef<const std::unique_ptr<Page>> slot = focus_slot_();
    return slot ? infra::opt_ref_of(slot->get()) : infra::OptRef<Page>{};
}

PageId PageStack::focus_id() const noexcept {
    const infra::OptRef<const Page> page = focus_top();
    return page ? page->id() : PageId::None;
}

PageKeys PageStack::key_owner() const noexcept {
    for (auto it = pages_.rbegin(); it != pages_.rend(); ++it) {
        const PageKeys keys = (*it)->facts().keys;
        if (keys != PageKeys::Below)
            return keys;
    }
    return PageKeys::Menu;
}

}
