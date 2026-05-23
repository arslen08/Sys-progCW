#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

template <typename Key>
class BStarTree {
public:
    static constexpr int ORDER    = 4;
    static constexpr int MIN_KEYS = (2 * (ORDER + 1) + 2) / 3 - 1;

    using RowId = std::size_t;

    struct Node {
        bool is_leaf = true;

        std::vector<Key>    keys;
        std::vector<RowId>  values;

        std::vector<std::unique_ptr<Node>> children;

        Node* next_leaf = nullptr;

        Node() = default;
        Node(const Node&) = delete;
        Node& operator=(const Node&) = delete;

        bool is_full() const { return static_cast<int>(keys.size()) == ORDER; }
        bool is_min()  const { return static_cast<int>(keys.size()) <= MIN_KEYS; }
        int  size()    const { return static_cast<int>(keys.size()); }
    };

    BStarTree() : root_(std::make_unique<Node>()), size_(0) {}

    void insert(const Key& key, RowId row_id);
    std::optional<RowId> find(const Key& key) const;
    std::vector<RowId> range(const Key& from, const Key& to) const;
    bool remove(const Key& key);

    std::vector<std::pair<Key, RowId>> entries() const;

    std::size_t size() const { return size_; }
    bool        empty() const { return size_ == 0; }

private:
    std::unique_ptr<Node> root_;
    std::size_t size_;

    struct SplitResult {
        Key                   median;
        std::unique_ptr<Node> right;
    };

    std::optional<SplitResult> insert_into(Node* node, const Key& key, RowId row_id);
    std::optional<SplitResult> insert_leaf(Node* node, const Key& key, RowId row_id);
    std::optional<SplitResult> insert_internal(Node* node, int ci, const Key& key, RowId row_id);
    bool try_redistribute(Node* parent, int ci);
    void split_2_to_3(Node* parent, int left_ci);
    SplitResult split_node(Node* node);
    const Node* find_leaf(const Key& key) const;
    bool remove_from(Node* node, const Key& key, Node* parent, int parent_ci);
    void rebalance(Node* parent, int ci);
    void merge_children(Node* parent, int left_ci);
};

template <typename Key>
const typename BStarTree<Key>::Node*
BStarTree<Key>::find_leaf(const Key& key) const {
    const Node* cur = root_.get();
    while (!cur->is_leaf) {
        int lo = 0, hi = cur->size() - 1, ci = cur->size();
        while (lo <= hi) {
            int mid = (lo + hi) / 2;
            if (key < cur->keys[mid])      { ci = mid; hi = mid - 1; }
            else if (cur->keys[mid] < key) { lo = mid + 1; }
            else                           { ci = mid + 1; break; }
        }
        cur = cur->children[ci].get();
    }
    return cur;
}

template <typename Key>
std::optional<typename BStarTree<Key>::RowId>
BStarTree<Key>::find(const Key& key) const {
    const Node* leaf = find_leaf(key);
    auto it = std::lower_bound(leaf->keys.begin(), leaf->keys.end(), key);
    if (it == leaf->keys.end() || *it != key) return std::nullopt;
    return leaf->values[std::distance(leaf->keys.begin(), it)];
}

template <typename Key>
std::vector<typename BStarTree<Key>::RowId>
BStarTree<Key>::range(const Key& from, const Key& to) const {
    std::vector<RowId> result;
    const Node* leaf = find_leaf(from);
    while (leaf) {
        for (int i = 0; i < leaf->size(); ++i) {
            if (leaf->keys[i] < from) continue;
            if (!(leaf->keys[i] < to)) return result;
            result.push_back(leaf->values[i]);
        }
        leaf = leaf->next_leaf;
    }
    return result;
}

template <typename Key>
std::vector<std::pair<Key, typename BStarTree<Key>::RowId>>
BStarTree<Key>::entries() const {
    std::vector<std::pair<Key, RowId>> result;
    const Node* leaf = root_.get();
    while (!leaf->is_leaf) {
        leaf = leaf->children[0].get();
    }
    while (leaf) {
        for (int i = 0; i < leaf->size(); ++i) {
            result.emplace_back(leaf->keys[i], leaf->values[i]);
        }
        leaf = leaf->next_leaf;
    }
    return result;
}

template <typename Key>
void BStarTree<Key>::insert(const Key& key, RowId row_id) {
    auto split = insert_into(root_.get(), key, row_id);
    if (split) {
        auto new_root = std::make_unique<Node>();
        new_root->is_leaf = false;
        new_root->keys.push_back(std::move(split->median));
        new_root->children.push_back(std::move(root_));
        new_root->children.push_back(std::move(split->right));
        root_ = std::move(new_root);
    }
    ++size_;
}

template <typename Key>
std::optional<typename BStarTree<Key>::SplitResult>
BStarTree<Key>::insert_into(Node* node, const Key& key, RowId row_id) {
    if (node->is_leaf) {
        return insert_leaf(node, key, row_id);
    }
    int ci = static_cast<int>(
        std::upper_bound(node->keys.begin(), node->keys.end(), key) -
        node->keys.begin());

    if (ci > 0 && !(node->keys[ci - 1] < key) && !(key < node->keys[ci - 1])) {
        throw std::invalid_argument("BStarTree::insert: duplicate key");
    }

    return insert_internal(node, ci, key, row_id);
}

template <typename Key>
std::optional<typename BStarTree<Key>::SplitResult>
BStarTree<Key>::insert_leaf(Node* node, const Key& key, RowId row_id) {
    auto it = std::lower_bound(node->keys.begin(), node->keys.end(), key);
    if (it != node->keys.end() && !(*it < key) && !(key < *it)) {
        throw std::invalid_argument("BStarTree::insert: duplicate key");
    }
    int pos = static_cast<int>(it - node->keys.begin());
    node->keys.insert(it, key);
    node->values.insert(node->values.begin() + pos, row_id);
    return std::nullopt;
}

template <typename Key>
std::optional<typename BStarTree<Key>::SplitResult>
BStarTree<Key>::insert_internal(Node* parent, int ci, const Key& key, RowId row_id) {
    Node* child = parent->children[ci].get();

    auto split = insert_into(child, key, row_id);

    if (!split && !child->is_full()) return std::nullopt;

    if (child->is_full()) {
        if (try_redistribute(parent, ci)) return std::nullopt;

        int left_ci = (ci > 0) ? ci - 1 : ci;
        if (left_ci + 1 < static_cast<int>(parent->children.size()) &&
            parent->children[left_ci]->is_full() &&
            parent->children[left_ci + 1]->is_full()) {
            split_2_to_3(parent, left_ci);
            return std::nullopt;
        }

        auto sr = split_node(parent->children[ci].get());
        parent->keys.insert(parent->keys.begin() + ci, sr.median);
        parent->children.insert(parent->children.begin() + ci + 1, std::move(sr.right));
        if (parent->is_full()) {
            return SplitResult{};
        }
    }

    if (split) {
        parent->keys.insert(parent->keys.begin() + ci, split->median);
        parent->children.insert(parent->children.begin() + ci + 1, std::move(split->right));
        if (parent->is_full()) {
            if (try_redistribute(parent, ci)) return std::nullopt;
            return split_node(parent);
        }
    }

    return std::nullopt;
}

template <typename Key>
bool BStarTree<Key>::try_redistribute(Node* parent, int ci) {
    int num_children = static_cast<int>(parent->children.size());

    if (ci > 0) {
        Node* left  = parent->children[ci - 1].get();
        Node* right = parent->children[ci].get();
        if (!left->is_full()) {
            if (right->is_leaf) {
                left->keys.push_back(right->keys.front());
                left->values.push_back(right->values.front());
                right->keys.erase(right->keys.begin());
                right->values.erase(right->values.begin());
                parent->keys[ci - 1] = right->keys.front();
            } else {
                left->keys.push_back(parent->keys[ci - 1]);
                left->children.push_back(std::move(right->children.front()));
                right->children.erase(right->children.begin());
                parent->keys[ci - 1] = right->keys.front();
                right->keys.erase(right->keys.begin());
            }
            return true;
        }
    }

    if (ci + 1 < num_children) {
        Node* left  = parent->children[ci].get();
        Node* right = parent->children[ci + 1].get();
        if (!right->is_full()) {
            if (left->is_leaf) {
                right->keys.insert(right->keys.begin(), left->keys.back());
                right->values.insert(right->values.begin(), left->values.back());
                left->keys.pop_back();
                left->values.pop_back();
                parent->keys[ci] = right->keys.front();
            } else {
                right->keys.insert(right->keys.begin(), parent->keys[ci]);
                right->children.insert(right->children.begin(),
                                       std::move(left->children.back()));
                left->children.pop_back();
                parent->keys[ci] = left->keys.back();
                left->keys.pop_back();
            }
            return true;
        }
    }

    return false;
}

template <typename Key>
void BStarTree<Key>::split_2_to_3(Node* parent, int left_ci) {
    Node* A = parent->children[left_ci].get();
    Node* B = parent->children[left_ci + 1].get();
    bool leaf = A->is_leaf;

    std::vector<Key>    all_keys;
    std::vector<RowId>  all_vals;
    std::vector<std::unique_ptr<Node>> all_children;

    if (leaf) {
        for (int i = 0; i < A->size(); ++i) { all_keys.push_back(A->keys[i]); all_vals.push_back(A->values[i]); }
        for (int i = 0; i < B->size(); ++i) { all_keys.push_back(B->keys[i]); all_vals.push_back(B->values[i]); }
    } else {
        for (int i = 0; i < A->size(); ++i) all_keys.push_back(A->keys[i]);
        all_keys.push_back(parent->keys[left_ci]);
        for (int i = 0; i < B->size(); ++i) all_keys.push_back(B->keys[i]);
        for (auto& c : A->children) all_children.push_back(std::move(c));
        for (auto& c : B->children) all_children.push_back(std::move(c));
    }

    int total = static_cast<int>(all_keys.size());
    int size0 = total / 3;
    int size1 = total / 3;
    int size2 = total - size0 - size1;
    Key sep0 = all_keys[size0];
    Key sep1 = all_keys[size0 + 1 + size1];

    auto C = std::make_unique<Node>();
    C->is_leaf = leaf;

    if (leaf) {
        A->keys.assign(all_keys.begin(), all_keys.begin() + size0);
        A->values.assign(all_vals.begin(), all_vals.begin() + size0);

        B->keys.assign(all_keys.begin() + size0, all_keys.begin() + size0 + size1);
        B->values.assign(all_vals.begin() + size0, all_vals.begin() + size0 + size1);

        C->keys.assign(all_keys.begin() + size0 + size1, all_keys.end());
        C->values.assign(all_vals.begin() + size0 + size1, all_vals.end());

        C->next_leaf = B->next_leaf;
        B->next_leaf = C.get();
        A->next_leaf = B;

        parent->keys[left_ci] = B->keys.front();
        parent->keys.insert(parent->keys.begin() + left_ci + 1, C->keys.front());
    } else {
        A->keys.assign(all_keys.begin(), all_keys.begin() + size0);
        int b_start = size0 + 1;
        B->keys.assign(all_keys.begin() + b_start, all_keys.begin() + b_start + size1);
        int c_start = b_start + size1 + 1;
        C->keys.assign(all_keys.begin() + c_start, all_keys.end());

        int ac = size0 + 1, bc = size1 + 1, cc = size2 + 1;
        A->children.clear();
        for (int i = 0; i < ac; ++i) A->children.push_back(std::move(all_children[i]));
        B->children.clear();
        for (int i = 0; i < bc; ++i) B->children.push_back(std::move(all_children[ac + i]));
        C->children.clear();
        for (int i = 0; i < cc; ++i) C->children.push_back(std::move(all_children[ac + bc + i]));

        parent->keys[left_ci] = sep0;
        parent->keys.insert(parent->keys.begin() + left_ci + 1, sep1);
    }

    parent->children.insert(parent->children.begin() + left_ci + 2, std::move(C));
}

template <typename Key>
typename BStarTree<Key>::SplitResult
BStarTree<Key>::split_node(Node* node) {
    int mid = node->size() / 2;
    auto right = std::make_unique<Node>();
    right->is_leaf = node->is_leaf;

    SplitResult sr;

    if (node->is_leaf) {
        sr.median = node->keys[mid];
        right->keys.assign(node->keys.begin() + mid, node->keys.end());
        right->values.assign(node->values.begin() + mid, node->values.end());
        right->next_leaf = node->next_leaf;
        node->next_leaf = right.get();
        node->keys.resize(mid);
        node->values.resize(mid);
    } else {
        sr.median = node->keys[mid];
        right->keys.assign(node->keys.begin() + mid + 1, node->keys.end());
        for (int i = mid + 1; i <= node->size(); ++i)
            right->children.push_back(std::move(node->children[i]));
        node->keys.resize(mid);
        node->children.resize(mid + 1);
    }

    sr.right = std::move(right);
    return sr;
}

template <typename Key>
bool BStarTree<Key>::remove(const Key& key) {
    if (empty()) return false;
    bool found = remove_from(root_.get(), key, nullptr, -1);
    if (found) {
        --size_;
        if (!root_->is_leaf && root_->keys.empty()) {
            root_ = std::move(root_->children[0]);
        }
    }
    return found;
}

template <typename Key>
bool BStarTree<Key>::remove_from(Node* node, const Key& key,
                                 Node* parent, int parent_ci) {
    if (node->is_leaf) {
        auto it = std::lower_bound(node->keys.begin(), node->keys.end(), key);
        if (it == node->keys.end() || *it != key) return false;
        int pos = static_cast<int>(it - node->keys.begin());
        node->keys.erase(it);
        node->values.erase(node->values.begin() + pos);
        if (parent && parent_ci > 0 && pos == 0 && !node->keys.empty()) {
            parent->keys[parent_ci - 1] = node->keys.front();
        }
        return true;
    }

    int ci = static_cast<int>(
        std::upper_bound(node->keys.begin(), node->keys.end(), key) -
        node->keys.begin());

    bool found = remove_from(node->children[ci].get(), key, node, ci);
    if (!found) return false;

    if (node->children[ci]->is_min() && node->children[ci]->size() < MIN_KEYS) {
        rebalance(node, ci);
    }
    return true;
}

template <typename Key>
void BStarTree<Key>::rebalance(Node* parent, int ci) {
    int n = static_cast<int>(parent->children.size());

    if (ci > 0 && parent->children[ci - 1]->size() > MIN_KEYS) {
        Node* left  = parent->children[ci - 1].get();
        Node* right = parent->children[ci].get();
        if (right->is_leaf) {
            right->keys.insert(right->keys.begin(), left->keys.back());
            right->values.insert(right->values.begin(), left->values.back());
            left->keys.pop_back();
            left->values.pop_back();
            parent->keys[ci - 1] = right->keys.front();
        } else {
            right->keys.insert(right->keys.begin(), parent->keys[ci - 1]);
            right->children.insert(right->children.begin(),
                                   std::move(left->children.back()));
            left->children.pop_back();
            parent->keys[ci - 1] = left->keys.back();
            left->keys.pop_back();
        }
        return;
    }

    if (ci + 1 < n && parent->children[ci + 1]->size() > MIN_KEYS) {
        Node* left  = parent->children[ci].get();
        Node* right = parent->children[ci + 1].get();
        if (left->is_leaf) {
            left->keys.push_back(right->keys.front());
            left->values.push_back(right->values.front());
            right->keys.erase(right->keys.begin());
            right->values.erase(right->values.begin());
            parent->keys[ci] = right->keys.front();
        } else {
            left->keys.push_back(parent->keys[ci]);
            left->children.push_back(std::move(right->children.front()));
            right->children.erase(right->children.begin());
            parent->keys[ci] = right->keys.front();
            right->keys.erase(right->keys.begin());
        }
        return;
    }

    int left_ci = (ci > 0) ? ci - 1 : ci;
    merge_children(parent, left_ci);
}

template <typename Key>
void BStarTree<Key>::merge_children(Node* parent, int left_ci) {
    Node* left  = parent->children[left_ci].get();
    Node* right = parent->children[left_ci + 1].get();

    if (left->is_leaf) {
        for (int i = 0; i < right->size(); ++i) {
            left->keys.push_back(right->keys[i]);
            left->values.push_back(right->values[i]);
        }
        left->next_leaf = right->next_leaf;
    } else {
        left->keys.push_back(parent->keys[left_ci]);
        for (int i = 0; i < right->size(); ++i)
            left->keys.push_back(right->keys[i]);
        for (auto& c : right->children)
            left->children.push_back(std::move(c));
    }

    parent->keys.erase(parent->keys.begin() + left_ci);
    parent->children.erase(parent->children.begin() + left_ci + 1);
}