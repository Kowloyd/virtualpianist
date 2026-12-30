#pragma once
/// \file ProjectStore.h  The single source of truth for project state, with undo and redo.
#include "core/events/EventBus.h"
#include "core/projects/Project.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace va {

/// Published after every change to the project, including undo and redo.
struct ProjectChanged {
    bool replaced = false; ///< A different project was opened.
};

/// Message thread only. All edits go through edit(), so every one of them can be undone.
class ProjectStore {
public:
    explicit ProjectStore(EventBus& bus) : bus_(bus) {}

    [[nodiscard]] const Project& project() const noexcept { return current_; }

    /// Applies `change` as one undo step. Consecutive edits with the same non-empty `mergeKey`
    /// (a slider drag, say) become a single step until endMerge() is called.
    void edit(const std::string& label, const std::function<void(Project&)>& change, const std::string& mergeKey = {});
    void endMerge() { mergeKey_.clear(); }

    bool undo();
    bool redo();
    [[nodiscard]] bool canUndo() const noexcept { return !undo_.empty(); }
    [[nodiscard]] bool canRedo() const noexcept { return !redo_.empty(); }
    [[nodiscard]] std::string undoLabel() const { return undo_.empty() ? "" : undo_.back().label; }

    /// Replaces the project and clears the history.
    void replace(Project project, bool saved);
    void markSaved() { savedRevision_ = revision_; endMerge(); }
    /// True when the current state differs from the last saved one. Undoing back to it clears the flag.
    [[nodiscard]] bool dirty() const noexcept { return revision_ != savedRevision_; }
    /// Identifies the current state; undo and redo restore the earlier number.
    [[nodiscard]] std::uint64_t revision() const noexcept { return revision_; }

    static constexpr std::size_t kMaxUndoSteps = 200;
private:
    struct Step { std::string label; Project state; std::uint64_t revision; };
    bool travel(std::vector<Step>& from, std::vector<Step>& to);
    EventBus& bus_;
    Project current_;
    std::vector<Step> undo_, redo_;
    std::string mergeKey_;
    std::uint64_t revision_ = 1, nextRevision_ = 2, savedRevision_ = 1;
};

} // namespace va
