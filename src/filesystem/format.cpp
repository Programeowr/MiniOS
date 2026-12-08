#include "minios/filesystem.hpp"

#include <algorithm>
#include <limits>
#include <set>

namespace minios {
namespace {
constexpr std::string_view magic = "MINIOSF1";
struct MetadataError : std::runtime_error { using std::runtime_error::runtime_error; };

void append(Bytes& out, std::uint32_t word) {
    for (unsigned i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(word >> (i * 8)));
}

std::uint32_t checksum(const Bytes& bytes, std::uint64_t revision) {
    std::uint32_t result = 2166136261u;
    for (unsigned i = 0; i < 8; ++i) {
        result = (result ^ static_cast<std::uint8_t>(revision >> (i * 8))) * 16777619u;
    }
    for (const auto byte : bytes) result = (result ^ byte) * 16777619u;
    return result;
}

class Reader {
public:
    explicit Reader(const Bytes& bytes, std::size_t initial = 0) : bytes_(bytes), position_(initial) {}
    const std::uint8_t* take(std::size_t count) {
        if (count > bytes_.size() - position_) throw MetadataError("truncated filesystem metadata");
        const auto* head = bytes_.data() + position_;
        position_ += count;
        return head;
    }
    std::uint32_t u32() {
        const auto* head = take(4);
        std::uint32_t result = 0;
        for (unsigned i = 0; i < 4; ++i) result |= std::uint32_t(head[i]) << (i * 8);
        return result;
    }
    bool finished() const { return position_ == bytes_.size(); }
private:
    const Bytes& bytes_;
    std::size_t position_;
};
} // namespace

Filesystem::Filesystem(VirtualDisk& disk)
    : disk_(disk), metadata_blocks_(std::max<std::size_t>(2, (disk.swap_base() - 1) / 8)),
      first_data_(1 + 2 * metadata_blocks_) {
    const auto header_a = disk_.read(bank_start(0));
    const auto header_b = disk_.read(bank_start(1));
    auto a = load_bank(0, header_a);
    auto b = load_bank(1, header_b);
    if (a || b) {
        bank_ = !a || (b && b->number > a->number) ? 1 : 0;
        auto& selected = bank_ == 0 ? *a : *b;
        state_ = std::move(selected.state);
        revision_ = selected.number;
    } else {
        const Bytes blank(disk_.block_size());
        if (header_a != blank || header_b != blank) throw std::runtime_error("no valid filesystem metadata bank");
        format();
    }
}

void Filesystem::format() {
    if (!open_.empty()) throw FileError(-16, "close all files before formatting");
    State next;
    next.nodes.emplace(root, Node{root, 0, "", true, 0, {}});
    commit(std::move(next));
}

std::vector<bool> Filesystem::bitmap(const State& state) const {
    const auto first = state.nodes.find(root);
    if (first == state.nodes.end() || first->second.parent || !first->second.directory ||
        !first->second.name.empty() || state.next <= root || state.nodes.size() > max_nodes) {
        throw MetadataError("invalid filesystem root or inode count");
    }
    std::set<std::pair<Word, std::string>> names;
    std::vector<bool> used(data_blocks());
    for (const auto& [id, node] : state.nodes) {
        if (id < root || id >= state.next || node.id != id ||
            (id != root && (!valid_name(node.name) || !names.emplace(node.parent, node.name).second))) {
            throw MetadataError("invalid or duplicate inode");
        }
        auto ancestor = node.parent;
        for (std::size_t depth = 0; id != root && ancestor != root; ++depth) {
            const auto found = state.nodes.find(ancestor);
            if (depth >= state.nodes.size() || found == state.nodes.end() || !found->second.directory) {
                throw MetadataError("invalid directory ancestry");
            }
            ancestor = found->second.parent;
        }
        const auto block_size = disk_.block_size();
        if ((node.directory && (node.size || !node.blocks.empty())) ||
            node.size > data_blocks() * block_size || node.blocks.size() != (node.size + block_size - 1) / block_size) {
            throw MetadataError("invalid inode size");
        }
        for (const auto block : node.blocks) {
            if (block < first_data_ || block >= disk_.swap_base() || used[block - first_data_]) {
                throw MetadataError("invalid or duplicate data block");
            }
            used[block - first_data_] = true;
        }
    }
    return used;
}

Bytes Filesystem::encode(const State& state) const {
    Bytes bytes((data_blocks() + 7) / 8);
    for (std::size_t i = 0; i < state.used.size(); ++i) {
        if (state.used[i]) bytes[i / 8] |= static_cast<std::uint8_t>(1u << (i % 8));
    }
    append(bytes, static_cast<std::uint32_t>(state.next));
    append(bytes, static_cast<std::uint32_t>(state.nodes.size()));
    for (const auto& [id, node] : state.nodes) {
        append(bytes, static_cast<std::uint32_t>(id));
        append(bytes, static_cast<std::uint32_t>(node.parent));
        append(bytes, node.directory ? 1u : 0u);
        append(bytes, static_cast<std::uint32_t>(node.size));
        append(bytes, static_cast<std::uint32_t>(node.name.size()));
        append(bytes, static_cast<std::uint32_t>(node.blocks.size()));
        bytes.insert(bytes.end(), node.name.begin(), node.name.end());
        for (const auto block : node.blocks) append(bytes, static_cast<std::uint32_t>(block));
    }
    return bytes;
}

Filesystem::State Filesystem::decode(const Bytes& bytes) const {
    Reader reader(bytes);
    const auto* bits = reader.take((data_blocks() + 7) / 8);
    State state;
    state.next = word_from_bits(reader.u32());
    const auto count = reader.u32();
    if (count > max_nodes) throw MetadataError("inode count exceeds limit");
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto id = word_from_bits(reader.u32());
        const auto parent_id = word_from_bits(reader.u32());
        const auto kind = reader.u32();
        const auto size = reader.u32();
        const auto length = reader.u32();
        const auto blocks = reader.u32();
        if (kind > 1 || length > 48 || blocks > data_blocks()) throw MetadataError("invalid inode fields");
        const auto* name = reader.take(length);
        Node node{id, parent_id, std::string(reinterpret_cast<const char*>(name), length), kind != 0, size, {}};
        for (std::uint32_t j = 0; j < blocks; ++j) node.blocks.push_back(reader.u32());
        if (!state.nodes.emplace(id, std::move(node)).second) throw MetadataError("duplicate inode identifier");
    }
    if (!reader.finished()) throw MetadataError("extra bytes after filesystem metadata");
    state.used = bitmap(state);
    for (std::size_t i = 0; i < data_blocks(); ++i) {
        if (state.used[i] != ((bits[i / 8] >> (i % 8)) & 1u)) throw MetadataError("invalid allocation bitmap");
    }
    return state;
}

std::optional<Filesystem::Revision> Filesystem::load_bank(std::size_t bank, const Bytes& header) const {
    if (!std::equal(magic.begin(), magic.end(), header.begin())) return std::nullopt;
    Reader reader(header, magic.size());
    const auto low = reader.u32();
    const auto revision = (std::uint64_t(reader.u32()) << 32) | low;
    const auto length = reader.u32();
    const auto expected = reader.u32();
    if (!revision || !length || length > (metadata_blocks_ - 1) * disk_.block_size()) return std::nullopt;
    Bytes bytes;
    bytes.reserve(length);
    for (std::size_t n = 0; bytes.size() < length; ++n) {
        const auto block = disk_.read(bank_start(bank) + 1 + n);
        const auto count = std::min(block.size(), static_cast<std::size_t>(length) - bytes.size());
        bytes.insert(bytes.end(), block.data(), block.data() + count);
    }
    if (checksum(bytes, revision) != expected) return std::nullopt;
    try {
        return Revision{revision, decode(bytes)};
    } catch (const MetadataError&) {
        return std::nullopt;
    }
}

void Filesystem::commit(State next) {
    if (failed_) throw FileError(-5, "filesystem writes frozen after a failed metadata commit");
    if (revision_ == std::numeric_limits<std::uint64_t>::max()) throw FileError(-28, "revision limit reached");
    next.used = bitmap(next);
    const auto bytes = encode(next);
    const auto block_size = disk_.block_size();
    if (bytes.size() > (metadata_blocks_ - 1) * block_size) throw FileError(-28, "filesystem metadata full");
    const auto revision = revision_ + 1;
    const auto bank = 1 - bank_;
    Bytes header(magic.begin(), magic.end());
    append(header, static_cast<std::uint32_t>(revision));
    append(header, static_cast<std::uint32_t>(revision >> 32));
    append(header, static_cast<std::uint32_t>(bytes.size()));
    append(header, checksum(bytes, revision));
    header.resize(block_size);
    try {
        for (std::size_t i = 0; i * block_size < bytes.size(); ++i) {
            Bytes block(block_size);
            const auto offset = i * block_size;
            std::copy_n(bytes.data() + offset, std::min(block_size, bytes.size() - offset), block.data());
            disk_.write(bank_start(bank) + 1 + i, block);
        }
        // Flush the data and metadata payload before publishing this revision.
        disk_.sync();
        disk_.write(bank_start(bank), header);
        disk_.sync();
    } catch (...) {
        failed_ = true;
        throw;
    }
    state_ = std::move(next);
    revision_ = revision;
    bank_ = bank;
}

} // namespace minios
