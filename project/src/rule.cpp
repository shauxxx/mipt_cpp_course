#include "rule.h"

#include <algorithm>
#include <ranges>
#include <vector>
#include <cctype>

namespace nano_edr {
RuleBase::RuleBase(const std::string& id, Severity severity) : id_(id), severity_(severity) {}

void RuleBase::AddAction(const std::string& action) {
    actions_.push_back(action);
}

MatchRule::MatchRule(const std::string& id, Severity severity) : RuleBase(id, severity) {}

void MatchRule::AddCondition(std::unique_ptr<ICondition> condition) {
    conditions_.push_back(std::move(condition));
}

bool MatchRule::Check(const Event& event) {
    const bool matched = std::ranges::all_of(
        conditions_,
        [&event](const auto& condition) {
            return condition->Matches(event);
        });

    if (matched) {
        CountHit();
    }
    return matched;
}

SequenceRule::SequenceRule(const std::string& id, Severity severity,
                           uint64_t window_ms)
    : RuleBase(id, severity), window_ms_(window_ms) {}

void SequenceRule::SetFirst(std::unique_ptr<ICondition> condition) {
    first_ = std::move(condition);
}

void SequenceRule::SetSecond(std::unique_ptr<ICondition> condition) {
    second_ = std::move(condition);
}

bool SequenceRule::Check(const Event& event) {
    if (!first_ || !second_) {
        return false;
    }

    std::erase_if(pending_, [&](const Pending& p) {
        return p.ts_ms + window_ms_ < event.ts().ms;
    });

    if (second_->Matches(event)) {
        auto it = std::ranges::find_if(
            pending_,
            [&](const Pending& p) {
                return Linked(p, event);
            });

        if (it != pending_.end()) {
            pending_.erase(it);
            CountHit();
            return true;
        }
    }

    if (first_->Matches(event)) {
        pending_.push_back(Pending(event.ts().ms, event.pid()));
    }

    return false;
} 
LambdaRule::LambdaRule(const std::string& id, Severity severity, Predicate predicate)
    : RuleBase(id, severity), predicate_(std::move(predicate)) {}

bool LambdaRule::Check(const Event& event) {
    if (!predicate_) {
        return false;
    }
    if (predicate_(event)) {
        CountHit();
        return true;
    }
    return false;
}

bool SequenceRule::Linked(const Pending& first, const Event& second) const {
    if (child_of_prev_) {
        if (!model_) {
            return false;
        }
        const ProcessRecord* process = model_->FindProcess(second.pid());
        if (!process) {
            return false;
        }
        return process->ppid == first.pid;
    } else if (same_pid_) {
        return first.pid == second.pid();
    }
    return true;
}
}  // namespace nano_edr