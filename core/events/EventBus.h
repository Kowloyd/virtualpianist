#pragma once
/// \file EventBus.h  Typed publish/subscribe between modules, on the message thread only.
/// Audio-thread communication uses atomics and SpscQueue instead.
#include <algorithm>
#include <any>
#include <functional>
#include <memory>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace va {

class EventBus {
    struct Slot { std::function<void(const void*)> callback; bool alive = true; };
    using SlotPtr = std::shared_ptr<Slot>;
public:
    /// Unsubscribes when destroyed. Safe to destroy while an event is being published.
    class Subscription {
    public:
        Subscription() = default;
        explicit Subscription(SlotPtr slot) : slot_(std::move(slot)) {}
        Subscription(Subscription&&) noexcept = default;
        Subscription& operator=(Subscription&& other) noexcept {
            if (this != &other) { reset(); slot_ = std::move(other.slot_); }
            return *this;
        }
        ~Subscription() { reset(); }
        void reset() { if (slot_) { slot_->alive = false; slot_.reset(); } }
    private:
        SlotPtr slot_;
    };

    /// Calls `handler` for every published event of type Event.
    template <typename Event>
    [[nodiscard]] Subscription subscribe(std::function<void(const Event&)> handler) {
        auto slot = std::make_shared<Slot>();
        slot->callback = [h = std::move(handler)](const void* e) { h(*static_cast<const Event*>(e)); };
        slots_[std::type_index(typeid(Event))].push_back(slot);
        return Subscription{std::move(slot)};
    }

    /// Delivers synchronously, in subscription order. Handlers may subscribe or unsubscribe.
    template <typename Event>
    void publish(const Event& event) {
        const auto it = slots_.find(std::type_index(typeid(Event)));
        if (it == slots_.end()) return;
        const auto snapshot = it->second;
        for (const auto& slot : snapshot)
            if (slot->alive) slot->callback(&event);
        auto& live = slots_[std::type_index(typeid(Event))];
        live.erase(std::remove_if(live.begin(), live.end(), [](const SlotPtr& s) { return !s->alive; }), live.end());
    }
private:
    std::unordered_map<std::type_index, std::vector<SlotPtr>> slots_;
};

} // namespace va
