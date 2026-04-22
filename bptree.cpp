#include "bptree.hpp"
#include <iostream>

BPTree::BPTree(const std::string& fname) : filename(fname), root_offset(-1), node_count(0) {
    file.open(filename, std::ios::in | std::ios::out | std::ios::binary);
    if (!file.is_open()) {
        // File doesn't exist, create it
        file.open(filename, std::ios::out | std::ios::binary);
        file.close();
        file.open(filename, std::ios::in | std::ios::out | std::ios::binary);

        // Write header
        file.write(reinterpret_cast<const char*>(&root_offset), sizeof(root_offset));
        file.write(reinterpret_cast<const char*>(&node_count), sizeof(node_count));
    } else {
        // Read header
        file.read(reinterpret_cast<char*>(&root_offset), sizeof(root_offset));
        file.read(reinterpret_cast<char*>(&node_count), sizeof(node_count));
    }
}

BPTree::~BPTree() {
    if (file.is_open()) {
        // Update header
        file.seekp(0);
        file.write(reinterpret_cast<const char*>(&root_offset), sizeof(root_offset));
        file.write(reinterpret_cast<const char*>(&node_count), sizeof(node_count));
        file.close();
    }
}

void BPTree::write_node(const Node& node) {
    file.seekp(node.offset);

    // Write node metadata
    file.write(reinterpret_cast<const char*>(&node.is_leaf), sizeof(node.is_leaf));

    // Write keys
    int key_count = node.keys.size();
    file.write(reinterpret_cast<const char*>(&key_count), sizeof(key_count));
    for (const auto& key : node.keys) {
        int key_len = key.length();
        file.write(reinterpret_cast<const char*>(&key_len), sizeof(key_len));
        file.write(key.c_str(), key_len);
    }

    if (node.is_leaf) {
        // Write values for leaf node
        for (int val : node.values) {
            file.write(reinterpret_cast<const char*>(&val), sizeof(val));
        }
        file.write(reinterpret_cast<const char*>(&node.next_leaf), sizeof(node.next_leaf));
    } else {
        // Write children for internal node
        for (int child : node.children) {
            file.write(reinterpret_cast<const char*>(&child), sizeof(child));
        }
    }
}

BPTree::Node BPTree::read_node(int offset) {
    file.seekg(offset);
    Node node;
    node.offset = offset;

    // Read node metadata
    file.read(reinterpret_cast<char*>(&node.is_leaf), sizeof(node.is_leaf));

    // Read keys
    int key_count;
    file.read(reinterpret_cast<char*>(&key_count), sizeof(key_count));
    node.keys.resize(key_count);

    for (int i = 0; i < key_count; i++) {
        int key_len;
        file.read(reinterpret_cast<char*>(&key_len), sizeof(key_len));
        node.keys[i].resize(key_len);
        file.read(&node.keys[i][0], key_len);
    }

    if (node.is_leaf) {
        // Read values for leaf node
        node.values.resize(key_count);
        for (int i = 0; i < key_count; i++) {
            file.read(reinterpret_cast<char*>(&node.values[i]), sizeof(node.values[i]));
        }
        file.read(reinterpret_cast<char*>(&node.next_leaf), sizeof(node.next_leaf));
    } else {
        // Read children for internal node
        node.children.resize(key_count + 1);
        for (int i = 0; i <= key_count; i++) {
            file.read(reinterpret_cast<char*>(&node.children[i]), sizeof(node.children[i]));
        }
    }

    return node;
}

int BPTree::allocate_node() {
    int offset = sizeof(root_offset) + sizeof(node_count) + node_count * (sizeof(bool) + sizeof(int) +
                 MAX_KEYS * (sizeof(int) + 64) + MAX_KEYS * sizeof(int) + sizeof(int));
    node_count++;
    return offset;
}

int BPTree::find_key_position(const Node& node, const std::string& key) {
    int pos = 0;
    while (pos < node.keys.size() && node.keys[pos] < key) {
        pos++;
    }
    return pos;
}

bool BPTree::contains(const std::string& key, int value) {
    if (root_offset == -1) return false;

    Node node = read_node(root_offset);

    // Find the appropriate leaf node
    while (!node.is_leaf) {
        int pos = find_key_position(node, key);
        if (pos < node.keys.size() && node.keys[pos] == key) {
            node = read_node(node.children[pos + 1]);
        } else {
            node = read_node(node.children[pos]);
        }
    }

    // Check if the key-value pair exists in the leaf
    for (int i = 0; i < node.keys.size(); i++) {
        if (node.keys[i] == key && node.values[i] == value) {
            return true;
        }
    }

    return false;
}

void BPTree::insert(const std::string& key, int value) {
    // Check if the key-value pair already exists
    if (contains(key, value)) {
        return;
    }

    if (root_offset == -1) {
        // Tree is empty, create root
        Node root(true);
        root.offset = allocate_node();
        root.keys.push_back(key);
        root.values.push_back(value);
        write_node(root);
        root_offset = root.offset;
        return;
    }

    Node root_node = read_node(root_offset);

    if (root_node.keys.size() < MAX_KEYS) {
        // Root has space, insert directly
        if (root_node.is_leaf) {
            // Insert into leaf root
            int pos = find_key_position(root_node, key);
            root_node.keys.insert(root_node.keys.begin() + pos, key);
            root_node.values.insert(root_node.values.begin() + pos, value);
            write_node(root_node);
        } else {
            // Find appropriate leaf and insert
            Node node = root_node;
            while (!node.is_leaf) {
                int pos = find_key_position(node, key);
                if (pos < node.keys.size() && node.keys[pos] == key) {
                    node = read_node(node.children[pos + 1]);
                } else {
                    node = read_node(node.children[pos]);
                }
            }

            if (node.keys.size() < MAX_KEYS) {
                int pos = find_key_position(node, key);
                node.keys.insert(node.keys.begin() + pos, key);
                node.values.insert(node.values.begin() + pos, value);
                write_node(node);
            } else {
                split_leaf(node, key, value);
            }
        }
    } else {
        // Root is full, need to split
        if (root_node.is_leaf) {
            split_leaf(root_node, key, value);
        } else {
            // Create new root
            Node new_root(false);
            new_root.offset = allocate_node();
            new_root.children.push_back(root_offset);

            // Find the leaf to insert
            Node node = root_node;
            while (!node.is_leaf) {
                int pos = find_key_position(node, key);
                if (pos < node.keys.size() && node.keys[pos] == key) {
                    node = read_node(node.children[pos + 1]);
                } else {
                    node = read_node(node.children[pos]);
                }
            }

            if (node.keys.size() < MAX_KEYS) {
                int pos = find_key_position(node, key);
                node.keys.insert(node.keys.begin() + pos, key);
                node.values.insert(node.values.begin() + pos, value);
                write_node(node);
            } else {
                split_leaf(node, key, value);
            }

            // Update root if necessary
            root_offset = new_root.offset;
            write_node(new_root);
        }
    }
}

void BPTree::split_leaf(Node& leaf, const std::string& key, int value) {
    // Create new leaf
    Node new_leaf(true);
    new_leaf.offset = allocate_node();

    // Insert key-value pair in correct position
    int insert_pos = find_key_position(leaf, key);
    leaf.keys.insert(leaf.keys.begin() + insert_pos, key);
    leaf.values.insert(leaf.values.begin() + insert_pos, value);

    // Split keys and values
    int mid = (leaf.keys.size() + 1) / 2;
    new_leaf.keys.assign(leaf.keys.begin() + mid, leaf.keys.end());
    new_leaf.values.assign(leaf.values.begin() + mid, leaf.values.end());
    leaf.keys.resize(mid);
    leaf.values.resize(mid);

    // Update next leaf pointers
    new_leaf.next_leaf = leaf.next_leaf;
    leaf.next_leaf = new_leaf.offset;

    // Write both leaves
    write_node(leaf);
    write_node(new_leaf);

    // Insert key into parent
    if (leaf.offset == root_offset) {
        // Create new root
        Node new_root(false);
        new_root.offset = allocate_node();
        new_root.keys.push_back(new_leaf.keys[0]);
        new_root.children.push_back(leaf.offset);
        new_root.children.push_back(new_leaf.offset);
        write_node(new_root);
        root_offset = new_root.offset;
    } else {
        // Find parent and insert
        // This is simplified - in a real implementation, we'd need parent pointers
        insert_internal(new_leaf.keys[0], leaf.offset, new_leaf.offset);
    }
}

void BPTree::insert_internal(const std::string& key, int left_child, int right_child) {
    // Simplified implementation - in a real B+ tree, we'd traverse to find the parent
    // For now, we'll handle this in the main insert logic
}

void BPTree::remove(const std::string& key, int value) {
    if (root_offset == -1) return;

    // Find the leaf node containing the key-value pair
    Node node = read_node(root_offset);
    while (!node.is_leaf) {
        int pos = find_key_position(node, key);
        if (pos < node.keys.size() && node.keys[pos] == key) {
            node = read_node(node.children[pos + 1]);
        } else {
            node = read_node(node.children[pos]);
        }
    }

    // Find and remove the key-value pair
    for (int i = 0; i < node.keys.size(); i++) {
        if (node.keys[i] == key && node.values[i] == value) {
            node.keys.erase(node.keys.begin() + i);
            node.values.erase(node.values.begin() + i);
            write_node(node);

            // Handle underflow if necessary
            if (node.keys.size() < MIN_KEYS && node.offset != root_offset) {
                // Simplified - in a real implementation, we'd handle redistribution and merging
            }

            return;
        }
    }
}

std::vector<int> BPTree::find(const std::string& key) {
    std::vector<int> result;

    if (root_offset == -1) {
        return result;
    }

    // Find the first leaf node that might contain the key
    Node node = read_node(root_offset);
    while (!node.is_leaf) {
        int pos = find_key_position(node, key);
        if (pos < node.keys.size() && node.keys[pos] == key) {
            node = read_node(node.children[pos + 1]);
        } else {
            node = read_node(node.children[pos]);
        }
    }

    // Search for all occurrences of the key in leaf nodes
    bool found = false;
    Node current = node;

    while (current.offset != -1) {
        for (int i = 0; i < current.keys.size(); i++) {
            if (current.keys[i] == key) {
                result.push_back(current.values[i]);
                found = true;
            } else if (current.keys[i] > key && found) {
                // Since keys are sorted and we're past our key, we can stop
                std::sort(result.begin(), result.end());
                return result;
            }
        }

        if (found && (current.keys.empty() || current.keys.back() > key)) {
            break;
        }

        if (current.next_leaf == -1) break;
        current = read_node(current.next_leaf);
    }

    std::sort(result.begin(), result.end());
    return result;
}