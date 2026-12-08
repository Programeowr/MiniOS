#include "minios/filesystem.hpp"

#include <algorithm>
#include <limits>

namespace minios {

bool Filesystem::valid_name(std::string_view name) {
    return !name.empty() && name.size() <= 48 && name != "." && name != ".." &&
           std::all_of(name.begin(), name.end(), [](unsigned char ch) {
               return ch >= 32 && ch <= 126 && ch != '/' && ch != '\\' && ch != ':';
           });
}

std::string Filesystem::absolute(std::string_view path, std::string_view cwd) {
    if (path.empty() || path.size() > 256 || cwd.empty() || cwd.front() != '/' || cwd.size() > 256) {
        throw FileError(-22, "invalid virtual path length");
    }
    std::vector<std::string_view> components;
    const auto append_parts = [&](std::string_view text) {
        while (!text.empty()) {
            const auto slash = text.find('/');
            const auto part = text.substr(0, slash);
            if (slash == text.npos) text = {};
            else text.remove_prefix(slash + 1);
            if (part.empty() || part == ".") continue;
            if (part == "..") {
                if (components.empty()) throw FileError(-13, "virtual path escapes root");
                components.pop_back();
            } else {
                if (!valid_name(part)) throw FileError(-22, "invalid virtual path component");
                components.push_back(part);
            }
        }
    };
    if (path.front() != '/') append_parts(cwd);
    append_parts(path);
    std::string normalized;
    for (const auto part : components) {
        normalized += '/';
        normalized += part;
    }
    if (normalized.size() > 256) throw FileError(-22, "virtual path is too long");
    return normalized.empty() ? "/" : normalized;
}

Word Filesystem::child(const State& state, Word parent_id, std::string_view name) {
    for (const auto& [id, node] : state.nodes) {
        if (node.parent == parent_id && node.name == name) return id;
    }
    return 0;
}
Word Filesystem::locate(const State& state, std::string_view path) {
    path.remove_prefix(1);
    auto id = root;
    while (!path.empty()) {
        if (!state.nodes.at(id).directory) throw FileError(-20, "path parent is not a directory");
        const auto slash = path.find('/');
        id = child(state, id, path.substr(0, slash));
        if (!id) throw FileError(-2, "virtual path not found");
        if (slash == path.npos) break;
        path.remove_prefix(slash + 1);
    }
    return id;
}
std::pair<Word, std::string> Filesystem::parent(const State& state, std::string_view path) {
    if (path == "/") throw FileError(-16, "operation requires a path below the root");
    const auto slash = path.rfind('/');
    const auto id = locate(state, path.substr(0, slash ? slash : 1));
    if (!state.nodes.at(id).directory) throw FileError(-20, "path parent is not a directory");
    return {id, std::string(path.substr(slash + 1))};
}
Filesystem::Node& Filesystem::insert(State& state, Word parent_id, std::string name, bool directory) {
    if (state.nodes.size() == max_nodes || state.next == std::numeric_limits<Word>::max()) {
        throw FileError(-28, "inode limit reached");
    }
    const auto id = state.next++;
    return state.nodes.emplace(id, Node{id, parent_id, std::move(name), directory, 0, {}}).first->second;
}

void Filesystem::create(std::string_view path, bool directory) {
    auto next = state_;
    auto [container, name] = parent(next, absolute(path));
    if (child(next, container, name)) throw FileError(-17, "virtual path already exists");
    insert(next, container, std::move(name), directory);
    commit(std::move(next));
}
void Filesystem::remove(std::string_view path, bool directory) {
    const auto id = locate(state_, absolute(path));
    if (id == root || open_.count(id)) throw FileError(-16, "root or open files cannot be removed");
    const auto& node = state_.nodes.at(id);
    if (node.directory != directory) throw FileError(directory ? -20 : -21, "wrong virtual path type");
    if (directory && std::any_of(state_.nodes.begin(), state_.nodes.end(), [&](const auto& item) {
        return item.second.parent == id;
    })) {
        throw FileError(-39, "directory is not empty");
    }
    auto next = state_;
    next.nodes.erase(id);
    commit(std::move(next));
}
void Filesystem::rename(std::string_view from, std::string_view to) {
    const auto source = absolute(from);
    const auto destination = absolute(to);
    const auto id = locate(state_, source);
    if (id == root) throw FileError(-16, "root cannot be renamed");
    if (source == destination) return;
    auto [container, name] = parent(state_, destination);
    if (child(state_, container, name)) throw FileError(-17, "destination already exists");
    for (auto ancestor = container; ancestor; ancestor = state_.nodes.at(ancestor).parent) {
        if (ancestor == id) throw FileError(-22, "cannot move a directory into itself");
    }
    auto next = state_;
    auto& node = next.nodes.at(id);
    node.parent = container;
    node.name = std::move(name);
    commit(std::move(next));
}

DirectoryEntry Filesystem::stat(std::string_view path) const {
    const auto& node = state_.nodes.at(locate(state_, absolute(path)));
    return {node.name, node.size, node.directory};
}
bool Filesystem::is_directory(std::string_view path) const {
    return stat(path).directory;
}
std::vector<DirectoryEntry> Filesystem::list(std::string_view path) const {
    const auto directory = locate(state_, absolute(path));
    if (!state_.nodes.at(directory).directory) throw FileError(-20, "virtual path is not a directory");
    std::vector<DirectoryEntry> result;
    for (const auto& item : state_.nodes) {
        const auto& node = item.second;
        if (node.parent == directory) result.push_back({node.name, node.size, node.directory});
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    return result;
}
Word Filesystem::open(std::string_view path) {
    const auto id = locate(state_, absolute(path));
    if (state_.nodes.at(id).directory) throw FileError(-21, "cannot open a directory as a file");
    ++open_[id];
    return id;
}
void Filesystem::close(Word inode) {
    const auto it = open_.find(inode);
    if (it == open_.end()) throw FileError(-9, "invalid open inode");
    if (--it->second == 0) open_.erase(it);
}
const Filesystem::Node& Filesystem::file(Word inode) const {
    if (!open_.count(inode)) throw FileError(-9, "invalid open inode");
    return state_.nodes.at(inode);
}
std::size_t Filesystem::size(Word inode) const { return file(inode).size; }
std::size_t Filesystem::free_blocks() const {
    return static_cast<std::size_t>(std::count(state_.used.begin(), state_.used.end(), false));
}

Bytes Filesystem::read(Word inode, std::size_t offset, std::size_t count) const {
    const auto& node = file(inode);
    if (offset >= node.size) return {};
    Bytes result(std::min(count, node.size - offset));
    const auto block_size = disk_.block_size();
    for (std::size_t copied = 0; copied < result.size();) {
        const auto block = disk_.read(node.blocks[offset / block_size]);
        const auto start = offset % block_size;
        const auto amount = std::min(result.size() - copied, block_size - start);
        std::copy_n(block.data() + start, amount, result.data() + copied);
        copied += amount;
        offset += amount;
    }
    return result;
}
void Filesystem::write(Word inode, std::size_t offset, const Bytes& bytes) {
    file(inode);
    if (bytes.empty()) return;
    auto next = state_;
    change_data(next.nodes.at(inode), offset, bytes, false);
    commit(std::move(next));
}
void Filesystem::put(std::string_view path, const Bytes& bytes) {
    auto next = state_;
    auto [container, name] = parent(next, absolute(path));
    const auto id = child(next, container, name);
    auto& node = id ? next.nodes.at(id) : insert(next, container, std::move(name), false);
    if (node.directory) throw FileError(-21, "cannot write a directory");
    change_data(node, 0, bytes, true);
    commit(std::move(next));
}

void Filesystem::change_data(Node& node, std::size_t offset, const Bytes& bytes, bool truncate) {
    if (failed_) throw FileError(-5, "filesystem writes frozen after a failed metadata commit");
    const auto block_size = disk_.block_size();
    const auto maximum = data_blocks() * block_size;
    if (offset > maximum || bytes.size() > maximum - offset) throw FileError(-28, "file exceeds disk capacity");

    const auto old_blocks = node.blocks;
    const auto old_size = truncate ? 0 : node.size;
    const auto end = offset + bytes.size();
    node.size = std::max(old_size, end);
    node.blocks.resize((node.size + block_size - 1) / block_size);
    auto free = state_.used.begin();
    // Preserve all blocks in the current revision until new metadata is durable.
    for (auto index = std::min(old_size, offset) / block_size;
         index < (end + block_size - 1) / block_size; ++index) {
        free = std::find(free, state_.used.end(), false);
        if (free == state_.used.end()) throw FileError(-28, "no free data blocks for this write");
        const auto destination = first_data_ + static_cast<std::size_t>(free - state_.used.begin());
        ++free;
        const auto position = index * block_size;
        Bytes block = !truncate && index < old_blocks.size() ? disk_.read(old_blocks[index]) : Bytes(block_size);
        const auto first = std::max(offset, position);
        const auto last = std::min(end, position + block_size);
        if (first < last) std::copy_n(bytes.data() + (first - offset), last - first, block.data() + (first - position));
        disk_.write(destination, block);
        node.blocks[index] = destination;
    }
}

} // namespace minios
