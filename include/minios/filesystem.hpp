#pragma once
#include "minios/disk.hpp"

#include <map>
#include <optional>

namespace minios {

struct FileError : std::runtime_error {
    FileError(Word result, const char* message) : std::runtime_error(message), code(result) {}
    Word code;
};

struct DirectoryEntry {
    std::string name;
    std::size_t size;
    bool directory;
};

class Filesystem {
public:
    explicit Filesystem(VirtualDisk& disk);
    static std::string absolute(std::string_view path, std::string_view cwd = "/");
    void format();
    void create(std::string_view path, bool directory = false);
    void remove(std::string_view path, bool directory = false);
    void rename(std::string_view from, std::string_view to);
    DirectoryEntry stat(std::string_view path) const;
    bool is_directory(std::string_view path) const;
    std::vector<DirectoryEntry> list(std::string_view path) const;
    Word open(std::string_view path);
    void close(Word inode);
    std::size_t size(Word inode) const;
    Bytes read(Word inode, std::size_t offset, std::size_t count) const;
    void write(Word inode, std::size_t offset, const Bytes& bytes);
    void put(std::string_view path, const Bytes& bytes);
    std::size_t free_blocks() const;
    std::size_t data_blocks() const { return disk_.swap_base() - first_data_; }
    std::size_t block_size() const { return disk_.block_size(); }
    std::size_t open_files() const { return open_.size(); }

private:
    static constexpr Word root = 1;
    static constexpr std::size_t max_nodes = 256;
    struct Node {
        Word id, parent;
        std::string name;
        bool directory;
        std::size_t size = 0;
        std::vector<std::size_t> blocks;
    };
    struct State {
        Word next = 2;
        std::map<Word, Node> nodes;
        std::vector<bool> used;
    };
    struct Revision {
        std::uint64_t number;
        State state;
    };
    static bool valid_name(std::string_view name);
    static Word child(const State& state, Word parent, std::string_view name);
    static Word locate(const State& state, std::string_view absolute_path);
    static std::pair<Word, std::string> parent(const State& state, std::string_view absolute_path);
    static Node& insert(State& state, Word parent, std::string name, bool directory);
    const Node& file(Word inode) const;

    std::vector<bool> bitmap(const State& state) const;
    Bytes encode(const State& state) const;
    State decode(const Bytes& bytes) const;
    std::optional<Revision> load_bank(std::size_t bank, const Bytes& header) const;
    std::size_t bank_start(std::size_t bank) const { return 1 + bank * metadata_blocks_; }
    void commit(State next);
    void change_data(Node& node, std::size_t offset, const Bytes& bytes, bool truncate);

    VirtualDisk& disk_;
    const std::size_t metadata_blocks_, first_data_;
    State state_;
    std::map<Word, std::size_t> open_;
    std::uint64_t revision_ = 0;
    std::size_t bank_ = 1;
    bool failed_ = false;
};

} // namespace minios
