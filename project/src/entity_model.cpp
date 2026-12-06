#include "entity_model.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <ranges>
#include <string>
#include <vector>

#include "fields.h"

namespace nano_edr {
namespace {

std::string FieldOrEmpty(const Event& event, const std::string& key) {
    const std::string* value = FindField(event, key);
    return value != nullptr ? *value : std::string();
}

constexpr std::size_t kMaxDepth = 64;

constexpr uint64_t kSpawnSourceWindowMs = 60000;

char LowerAscii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

bool PathMentioned(const std::string& cmdline, const std::string& path) {
    if (path.empty() || path.size() > cmdline.size()) {
        return false;
    }
    for (std::size_t at = 0; at + path.size() <= cmdline.size(); ++at) {
        std::size_t i = 0;
        while (i < path.size() &&
               LowerAscii(cmdline[at + i]) == LowerAscii(path[i])) {
            ++i;
        }
        if (i == path.size()) {
            return true;
        }
    }
    return false;
}

std::string FileName(const std::string& path) {
    const std::size_t at = path.find_last_of("\\/");
    return at == std::string::npos ? path : path.substr(at + 1);
}

bool Contains(const std::vector<std::string>& list, const std::string& value) {
    return std::ranges::find(list, value) != list.end();
}

}  // namespace

ProcessRecord* EntityModel::MutableProcess(const std::string& pid) {
    auto [it, inserted] = processes_.try_emplace(pid);
    if (inserted) {
        it->second.pid = pid;
    }
    return &it->second;
}

FileRecord* EntityModel::MutableFile(const std::string& path) {
    auto [it, inserted] = files_.try_emplace(path);
    if (inserted) {
        it->second.path = path;
    }
    return &it->second;
}

void EntityModel::NoteFileWrite(const Event& event, const std::string& path,
                                bool created, bool from_move) {
    if (path.empty()) {
        return;
    }
    FileRecord* file = MutableFile(path);
    file->writer_pid = event.pid();
    file->last_write = event.ts();
    file->deleted = false;
    if (created || file->creator_pid.empty()) {
        file->creator_pid = event.pid();
        file->from_move = from_move;
    }
}

void EntityModel::Observe(const Event& event) {
    if (!event.pid().empty()) {
        MutableProcess(event.pid());
    }

    switch (event.event_type()) {
        case EventType::kProcessStart: {
            if (event.pid().empty()) {
                return;
            }
            ProcessRecord* process = MutableProcess(event.pid());
            process->ppid = FieldOrEmpty(event, "ppid");
            process->image = FieldOrEmpty(event, "image");
            process->cmdline = FieldOrEmpty(event, "cmdline");
            process->start = event.ts();
            process->alive = true;
            break;
        }
        case EventType::kProcessEnd: {
            if (!event.pid().empty()) {
                MutableProcess(event.pid())->alive = false;
            }
            break;
        }
        case EventType::kFileCreate:
            NoteFileWrite(event, FieldOrEmpty(event, "path"), true);
            break;
        case EventType::kFileWrite:
            NoteFileWrite(event, FieldOrEmpty(event, "path"), false);
            break;
        case EventType::kFileDelete: {
            const std::string path = FieldOrEmpty(event, "path");
            if (!path.empty()) {
                MutableFile(path)->deleted = true;
            }
            break;
        }
        case EventType::kFileMove: {
            const std::string from = FieldOrEmpty(event, "from");
            if (!from.empty()) {
                MutableFile(from)->deleted = true;
            }
            NoteFileWrite(event, FieldOrEmpty(event, "to"), true, true);
            break;
        }
        case EventType::kNetConnect:
        case EventType::kOther:
            break;
    }
}

const ProcessRecord* EntityModel::FindProcess(const std::string& pid) const {
    const auto found = processes_.find(pid);
    return found == processes_.end() ? nullptr : &found->second;
}

const FileRecord* EntityModel::FindFile(const std::string& path) const {
    const auto found = files_.find(path);
    return found == files_.end() ? nullptr : &found->second;
}

std::vector<std::string> EntityModel::GetAncestorChain(
    const std::string& pid) const {
    std::vector<std::string> chain;

    std::string current = pid;
    while (!current.empty() && chain.size() < kMaxDepth) {
        const ProcessRecord* process = FindProcess(current);
        if (process == nullptr) {
            break;
        }
        if (Contains(chain, current)) {
            break;
        }
        chain.push_back(current);
        current = process->ppid;
    }

    return chain;
}

std::vector<std::string> EntityModel::GetProcessTree(
    const std::string& pid) const {
    std::vector<std::string> tree;
    if (FindProcess(pid) == nullptr) {
        return tree;
    }
    tree.push_back(pid);

    for (std::size_t i = 0; i < tree.size() && tree.size() < kMaxDepth; ++i) {
        std::vector<const ProcessRecord*> children;
        for (const auto& [child_pid, record] : processes_) {
            if (record.ppid == tree[i] && !Contains(tree, child_pid)) {
                children.push_back(&record);
            }
        }

        std::ranges::sort(children, [](const ProcessRecord* a,
                                       const ProcessRecord* b) {
            if (a->start.ms != b->start.ms) {
                return a->start.ms < b->start.ms;
            }
            return a->pid < b->pid;
        });

        for (const ProcessRecord* child : children) {
            tree.push_back(child->pid);
        }
    }

    return tree;
}

std::vector<std::string> EntityModel::GetFilesCreatedBy(
    const std::string& pid, bool brought_only) const {
    std::vector<std::string> paths;
    if (pid.empty()) {
        return paths;
    }
    for (const auto& [path, file] : files_) {
        if (file.creator_pid != pid) {
            continue;
        }
        if (brought_only && file.from_move) {
            continue;
        }
        paths.push_back(path);
    }

    std::ranges::sort(paths);
    return paths;
}

const FileRecord* EntityModel::FindSpawnSource(const std::string& pid) const {
    const ProcessRecord* process = FindProcess(pid);
    if (process == nullptr || process->cmdline.empty()) {
        return nullptr;
    }

    const FileRecord* best = nullptr;
    for (const auto& [path, file] : files_) {
        if (file.path.empty() || file.path.size() > process->cmdline.size()) {
            continue;
        }
        if (process->start.ms < file.last_write.ms ||
            process->start.ms - file.last_write.ms > kSpawnSourceWindowMs) {
            continue;
        }
        if (!PathMentioned(process->cmdline, file.path)) {
            continue;
        }
        if (best == nullptr || best->last_write.ms < file.last_write.ms ||
            (best->last_write.ms == file.last_write.ms &&
             file.path < best->path)) {
            best = &file;
        }
    }
    return best;
}

std::string EntityModel::DescribeChain(const std::string& pid) const {
    const std::vector<std::string> chain = GetAncestorChain(pid);
    if (chain.empty()) {
        return std::string();
    }

    std::string text;
    for (std::size_t i = chain.size(); i > 0; --i) {
        if (!text.empty()) {
            text += '>';
        }
        const std::string& current = chain[i - 1];
        const ProcessRecord* process = FindProcess(current);
        text += current;
        if (process != nullptr && !process->image.empty()) {
            text += std::format("({})", FileName(process->image));
        }
    }
    return text;
}

}  // namespace nano_edr