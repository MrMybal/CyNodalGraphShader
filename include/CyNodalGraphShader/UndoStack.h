#pragma once
#include "Graph.h"
#include <functional>

namespace CyNodalGraphShader {
class ICommand {
  public:
    virtual ~ICommand() = default;
    virtual void redo() = 0;
    virtual void undo() = 0;
};
class CommandStack {
  public:
    void execute(std::unique_ptr<ICommand> cmd) {
        cmd->redo();
        commands_.erase(commands_.begin() + static_cast<std::ptrdiff_t>(cursor_), commands_.end());
        commands_.push_back(std::move(cmd));
        ++cursor_;
        ++revision_;
    }
    void edit(NodeGraph &graph, const std::function<void(NodeGraph &)> &mutation) {
        class Snapshot final : public ICommand {
          public:
            Snapshot(NodeGraph &g, NodeGraph before, NodeGraph after)
                : graph(g), old(std::move(before)), next(std::move(after)) {}
            void redo() override {
                graph = next;
            }
            void undo() override {
                graph = old;
            }
            NodeGraph &graph;
            NodeGraph old, next;
        };
        NodeGraph after = graph;
        mutation(after);
        execute(std::make_unique<Snapshot>(graph, graph, std::move(after)));
    }
    bool undo() {
        if (!cursor_)
            return false;
        commands_[--cursor_]->undo();
        ++revision_;
        return true;
    }
    bool redo() {
        if (cursor_ == commands_.size())
            return false;
        commands_[cursor_++]->redo();
        ++revision_;
        return true;
    }
    std::uint64_t revision() const {
        return revision_;
    }
    bool canUndo() const {
        return cursor_ != 0;
    }
    bool canRedo() const {
        return cursor_ != commands_.size();
    }

  private:
    std::vector<std::unique_ptr<ICommand>> commands_;
    std::size_t cursor_ = 0;
    std::uint64_t revision_ = 0;
};
} // namespace CyNodalGraphShader
