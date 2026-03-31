#ifndef SRC_HPP
#define SRC_HPP
#include <cstddef>

/**
 * 枚举类，用于枚举可能的置换策略
 */
enum class ReplacementPolicy { kDEFAULT = 0, kFIFO, kLRU, kMRU, kLRU_K };

/**
 * @brief 简单的动态数组实现（不使用STL）
 */
template<typename T>
class SimpleVector {
public:
  SimpleVector() : data_(nullptr), size_(0), capacity_(0) {}

  // Copy constructor
  SimpleVector(const SimpleVector& other) : data_(nullptr), size_(0), capacity_(0) {
    if (other.size_ > 0) {
      reserve(other.capacity_);
      for (std::size_t i = 0; i < other.size_; ++i) {
        push_back(other.data_[i]);
      }
    }
  }

  // Copy assignment
  SimpleVector& operator=(const SimpleVector& other) {
    if (this != &other) {
      clear();
      if (data_) {
        delete[] data_;
        data_ = nullptr;
        capacity_ = 0;
      }
      if (other.size_ > 0) {
        reserve(other.capacity_);
        for (std::size_t i = 0; i < other.size_; ++i) {
          push_back(other.data_[i]);
        }
      }
    }
    return *this;
  }

  ~SimpleVector() {
    if (data_) {
      delete[] data_;
    }
  }

  void reserve(std::size_t new_capacity) {
    if (new_capacity > capacity_) {
      T* new_data = new T[new_capacity];
      for (std::size_t i = 0; i < size_; ++i) {
        new_data[i] = data_[i];
      }
      if (data_) {
        delete[] data_;
      }
      data_ = new_data;
      capacity_ = new_capacity;
    }
  }

  void push_back(const T& value) {
    if (size_ >= capacity_) {
      std::size_t new_capacity = capacity_ == 0 ? 4 : capacity_ * 2;
      reserve(new_capacity);
    }
    data_[size_++] = value;
  }

  std::size_t size() const { return size_; }
  bool empty() const { return size_ == 0; }

  T& operator[](std::size_t idx) { return data_[idx]; }
  const T& operator[](std::size_t idx) const { return data_[idx]; }

  T& back() { return data_[size_ - 1]; }
  const T& back() const { return data_[size_ - 1]; }

  void clear() {
    size_ = 0;
  }

private:
  T* data_;
  std::size_t size_;
  std::size_t capacity_;
};

/**
 * @brief 该类用于维护每一个页对应的信息以及其访问历史，用于在尝试置换时查询需要的信息。
 */
class PageNode {
public:
  PageNode() : page_id_(0), access_count_(0) {}

  explicit PageNode(std::size_t page_id) : page_id_(page_id), access_count_(0) {}

  // Copy constructor
  PageNode(const PageNode& other)
    : page_id_(other.page_id_),
      access_count_(other.access_count_),
      access_history_(other.access_history_) {}

  // Copy assignment
  PageNode& operator=(const PageNode& other) {
    if (this != &other) {
      page_id_ = other.page_id_;
      access_count_ = other.access_count_;
      access_history_ = other.access_history_;
    }
    return *this;
  }

  std::size_t GetPageId() const { return page_id_; }

  void RecordAccess(std::size_t timestamp) {
    access_history_.push_back(timestamp);
    access_count_++;
  }

  std::size_t GetAccessCount() const { return access_count_; }

  std::size_t GetLastAccess() const {
    if (access_history_.empty()) return 0;
    return access_history_.back();
  }

  std::size_t GetKthLastAccess(std::size_t k) const {
    if (access_history_.size() < k) return 0;
    return access_history_[access_history_.size() - k];
  }

  std::size_t GetFirstAccess() const {
    if (access_history_.empty()) return 0;
    return access_history_[0];
  }

private:
  std::size_t page_id_;
  std::size_t access_count_;
  SimpleVector<std::size_t> access_history_;
};

class ReplacementManager {
public:
  constexpr static std::size_t npos = -1;

  ReplacementManager() = delete;

  /**
   * @brief 初始化整个类
   * @param max_size 缓存池可以容纳的页数量的上限
   * @param k LRU-K所基于的常数k，在类销毁前不会变更
   * @param default_policy 在置换时，如果没有显式指示，则默认使用default_policy作为策略
   * @note 我们将保证default_policy的值不是ReplacementPolicy::kDEFAULT。
   */
  ReplacementManager(std::size_t max_size, std::size_t k, ReplacementPolicy default_policy)
    : max_size_(max_size), k_(k), default_policy_(default_policy),
      current_size_(0), timestamp_(0), pages_(nullptr), capacity_(0) {}

  /**
   * @brief 析构函数
   * @note 我们将对代码进行Valgrind Memcheck，请保证你的代码不发生内存泄漏
   */
  ~ReplacementManager() {
    if (pages_) {
      delete[] pages_;
    }
  }

  /**
   * @brief 重设当前默认的缓存置换政策
   * @param default_policy 新的默认政策，保证default_policy不是ReplacementPolicy::kDEFAULT
   */
  void SwitchDefaultPolicy(ReplacementPolicy default_policy) {
    default_policy_ = default_policy;
  }

  /**
   * @brief 访问某个页面。
   * @param page_id 访问页的编号
   * @param evict_id 需要被置换的页编号，如果不需要置换请将其设置为npos
   * @param policy 如果需要置换，那么置换所基于的策略
   * (a) 若访问的页已经在缓存池中，那么直接记录其访问信息。
   * (b) 若访问的页不在缓存池中，那么：
   *    1. 若缓存池已满，就从中依照policy置换一个页（彻底删除其对应节点），并将新访问的页加入缓存池，记录其访问
   *    2. 若缓存池未满，则直接将其加入缓存池并记录其访问
   * @note 我们不保证page_id在调用间连续，也不保证page_id的范围，只保证page_id在std::size_t内
   */
  void Visit(std::size_t page_id, std::size_t &evict_id, ReplacementPolicy policy = ReplacementPolicy::kDEFAULT) {
    evict_id = npos;
    if (policy == ReplacementPolicy::kDEFAULT) {
      policy = default_policy_;
    }

    // Check if page is already in cache
    int idx = FindPage(page_id);
    if (idx != -1) {
      // Page exists, just record access
      pages_[idx].RecordAccess(timestamp_++);
      return;
    }

    // Page not in cache
    if (current_size_ < max_size_) {
      // Cache not full, add new page
      AddPage(page_id);
      return;
    }

    // Cache full, need to evict
    evict_id = TryEvict(policy);
    if (evict_id != npos) {
      RemovePage(evict_id);
      AddPage(page_id);
    }
  }

  /**
   * @brief 强制地删除特定的页（无论缓存池是否已满）
   * @param page_id 被删除页的编号
   * @return 如果成功删除，则返回true; 如果该页不存在于缓存池中，则返回false
   * 如果page_id存在于缓存池中，则删除它；否则，直接返回false
   */
  bool RemovePage(std::size_t page_id) {
    int idx = FindPage(page_id);
    if (idx == -1) {
      return false;
    }

    // Shift all pages after idx
    for (std::size_t i = idx; i < current_size_ - 1; ++i) {
      pages_[i] = pages_[i + 1];
    }
    current_size_--;
    return true;
  }

  /**
   * @brief 查询特定策略下首先被置换的页
   * @param policy 置换策略
   * @return 当前策略下会被置换的页的编号。若缓存池没满，则返回npos
   * 不对缓存池做任何修改，只查询在需要置换的情况下，基于给定的政策，应该置换哪个页。
   * @note 如果缓存池没有满，请直接返回npos
   */
  [[nodiscard]] std::size_t TryEvict(ReplacementPolicy policy = ReplacementPolicy::kDEFAULT) const {
    if (current_size_ < max_size_) {
      return npos;
    }

    if (policy == ReplacementPolicy::kDEFAULT) {
      policy = default_policy_;
    }

    if (current_size_ == 0) {
      return npos;
    }

    std::size_t evict_idx = 0;

    switch (policy) {
      case ReplacementPolicy::kFIFO: {
        // Evict the earliest added page (smallest first access time)
        std::size_t earliest_time = pages_[0].GetFirstAccess();
        for (std::size_t i = 1; i < current_size_; ++i) {
          if (pages_[i].GetFirstAccess() < earliest_time) {
            earliest_time = pages_[i].GetFirstAccess();
            evict_idx = i;
          }
        }
        break;
      }

      case ReplacementPolicy::kLRU: {
        // Evict the least recently used page (smallest last access time)
        std::size_t earliest_last = pages_[0].GetLastAccess();
        for (std::size_t i = 1; i < current_size_; ++i) {
          if (pages_[i].GetLastAccess() < earliest_last) {
            earliest_last = pages_[i].GetLastAccess();
            evict_idx = i;
          }
        }
        break;
      }

      case ReplacementPolicy::kMRU: {
        // Evict the most recently used page (largest last access time)
        std::size_t latest_last = pages_[0].GetLastAccess();
        for (std::size_t i = 1; i < current_size_; ++i) {
          if (pages_[i].GetLastAccess() > latest_last) {
            latest_last = pages_[i].GetLastAccess();
            evict_idx = i;
          }
        }
        break;
      }

      case ReplacementPolicy::kLRU_K: {
        // Evict based on k-th last access
        // Priority: pages with < k accesses (by earliest first access)
        // Then: pages with >= k accesses (by earliest k-th last access)
        evict_idx = 0;
        std::size_t min_kth_access = pages_[0].GetKthLastAccess(k_);
        std::size_t min_first_access = pages_[0].GetFirstAccess();
        bool evict_has_k = pages_[0].GetAccessCount() >= k_;

        for (std::size_t i = 1; i < current_size_; ++i) {
          bool curr_has_k = pages_[i].GetAccessCount() >= k_;
          std::size_t curr_kth = pages_[i].GetKthLastAccess(k_);
          std::size_t curr_first = pages_[i].GetFirstAccess();

          // Prioritize pages with < k accesses
          if (!curr_has_k && evict_has_k) {
            evict_idx = i;
            evict_has_k = false;
            min_first_access = curr_first;
          } else if (!curr_has_k && !evict_has_k) {
            // Both have < k accesses, compare first access time
            if (curr_first < min_first_access) {
              evict_idx = i;
              min_first_access = curr_first;
            }
          } else if (curr_has_k && evict_has_k) {
            // Both have >= k accesses, compare k-th last access time
            if (curr_kth < min_kth_access) {
              evict_idx = i;
              min_kth_access = curr_kth;
            }
          }
          // If curr_has_k && !evict_has_k, don't change evict_idx
        }
        break;
      }

      default:
        break;
    }

    return pages_[evict_idx].GetPageId();
  }

  /**
   * @brief 返回当前缓存管理器是否为空。
   */
  [[nodiscard]] bool Empty() const {
    return current_size_ == 0;
  }

  /**
   * @brief 返回当前缓存管理器是否已满（即是否页数量已经达到上限）
   */
  [[nodiscard]] bool Full() const {
    return current_size_ >= max_size_;
  }

  /**
   * @brief 返回当前缓存管理器中页的数量
   */
  [[nodiscard]] std::size_t Size() const {
    return current_size_;
  }

private:
  std::size_t max_size_;
  std::size_t k_;
  ReplacementPolicy default_policy_;
  std::size_t current_size_;
  std::size_t timestamp_;
  PageNode* pages_;
  std::size_t capacity_;

  int FindPage(std::size_t page_id) const {
    for (std::size_t i = 0; i < current_size_; ++i) {
      if (pages_[i].GetPageId() == page_id) {
        return static_cast<int>(i);
      }
    }
    return -1;
  }

  void AddPage(std::size_t page_id) {
    if (current_size_ >= capacity_) {
      // Expand array
      std::size_t new_capacity = capacity_ == 0 ? max_size_ : capacity_ * 2;
      PageNode* new_pages = new PageNode[new_capacity];
      for (std::size_t i = 0; i < current_size_; ++i) {
        new_pages[i] = pages_[i];
      }
      if (pages_) {
        delete[] pages_;
      }
      pages_ = new_pages;
      capacity_ = new_capacity;
    }

    pages_[current_size_] = PageNode(page_id);
    pages_[current_size_].RecordAccess(timestamp_++);
    current_size_++;
  }
};
#endif
