#include "core/projects/ProjectStore.h"

namespace va {

void ProjectStore::edit(const std::string& label, const std::function<void(Project&)>& change, const std::string& mergeKey) {
    Project next = current_;
    change(next);
    if (next == current_) return;
    const bool merge = !mergeKey.empty() && mergeKey == mergeKey_ && !undo_.empty();
    if (!merge) {
        undo_.push_back({label, std::move(current_), revision_});
        if (undo_.size() > kMaxUndoSteps) undo_.erase(undo_.begin());
    }
    mergeKey_ = mergeKey;
    redo_.clear();
    current_ = std::move(next);
    revision_ = nextRevision_++;
    bus_.publish(ProjectChanged{false});
}

bool ProjectStore::travel(std::vector<Step>& from, std::vector<Step>& to) {
    if (from.empty()) return false;
    Step step = std::move(from.back());
    from.pop_back();
    to.push_back({step.label, std::move(current_), revision_});
    current_ = std::move(step.state);
    revision_ = step.revision;
    mergeKey_.clear();
    bus_.publish(ProjectChanged{false});
    return true;
}

bool ProjectStore::undo() { return travel(undo_, redo_); }
bool ProjectStore::redo() { return travel(redo_, undo_); }

void ProjectStore::replace(Project project, bool saved) {
    current_ = std::move(project);
    undo_.clear();
    redo_.clear();
    mergeKey_.clear();
    revision_ = nextRevision_++;
    savedRevision_ = saved ? revision_ : 0;
    bus_.publish(ProjectChanged{true});
}

} // namespace va
