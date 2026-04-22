#ifndef BPTREE_HPP
#define BPTREE_HPP

#include <string>
#include <vector>
#include <fstream>
#include <memory>
#include <algorithm>

const int MAX_KEYS = 127;  // Maximum keys per node
const int MIN_KEYS = 63;   // Minimum keys per node (except root)

struct Record {
    std::string key;
    int value;

    Record() = default;
    Record(const std::string& k, int v) : key(k), value(v) {}

    bool operator<(const Record& other) const {
        if (key != other.key) return key < other.key;
        return value < other.value;
    }
};

class BPTree {
private:
    struct Node {
        bool is_leaf;
        std::vector<std::string> keys;
        std::vector<int> values;  // Only for leaf nodes
        std::vector<int> children; // Only for internal nodes (file offsets)
        int next_leaf; // Only for leaf nodes (file offset of next leaf)
        int offset;    // Position in file

        Node(bool leaf = true) : is_leaf(leaf), next_leaf(-1), offset(-1) {}
    };

    std::fstream file;
    std::string filename;
    int root_offset;
    int node_count;

    // File operations
    void write_node(const Node& node);
    Node read_node(int offset);
    int allocate_node();

    // B+ tree operations
    void insert_internal(const std::string& key, int left_child, int right_child);
    void split_leaf(Node& leaf, const std::string& key, int value);
    void split_internal(Node& internal, const std::string& key, int left_child, int right_child);
    void remove_from_leaf(Node& leaf, int pos);
    void remove_from_internal(Node& internal, int pos);
    int find_key_position(const Node& node, const std::string& key);

public:
    BPTree(const std::string& fname);
    ~BPTree();

    void insert(const std::string& key, int value);
    void remove(const std::string& key, int value);
    std::vector<int> find(const std::string& key);
    bool contains(const std::string& key, int value);
};

#endif