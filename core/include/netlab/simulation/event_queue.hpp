#pragma once

#include "netlab/simulation/topology.hpp"

#include <functional>
#include <queue>
#include <tuple>

namespace netlab {

class EventQueue {
  public:
    struct Task {
        Time time;
        std::uint64_t order;
        std::function<void()> action;
    };

    void schedule(Time time, std::function<void()> action) {
        tasks_.push({time, nextOrder_++, std::move(action)});
    }

    std::optional<Time> nextTime() const {
        return tasks_.empty() ? std::nullopt : std::optional{tasks_.top().time};
    }

    Task pop() {
        auto task = tasks_.top();
        tasks_.pop();
        return task;
    }

  private:
    struct LaterFirst {
        bool operator()(const Task& lhs, const Task& rhs) const {
            return std::tie(lhs.time, lhs.order) > std::tie(rhs.time, rhs.order);
        }
    };

    std::priority_queue<Task, std::vector<Task>, LaterFirst> tasks_;
    std::uint64_t nextOrder_{};
};

} // namespace netlab
