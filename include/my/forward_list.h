#include <cassert>
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace my {

    template<typename T, typename Alloc>
    class forward_list; //forward declaration

    struct NodeBase {
        NodeBase* next = nullptr; //for before_begin and head_, so as not to allocate memory for one extra element
    };

    template <typename T>
    struct Node : NodeBase {
        alignas(T) std::byte storage[sizeof(T)]; //allocate raw memory so that the default constructor is not called

        T* raw_ptr() noexcept {
            return reinterpret_cast<T*>(&storage);
        }

        T* val_ptr() noexcept {
            return std::launder(reinterpret_cast<T*>(&storage));
        }

        const T* val_ptr() const noexcept {
            return std::launder(reinterpret_cast<const T*>(&storage));
        }
    };

    template <typename T, bool IsConst>
    class ForwardListIterator {
    public:
        using iterator_category = std::forward_iterator_tag;
        using difference_type = std::ptrdiff_t;
        using value_type = T;
        using pointer = std::conditional_t<IsConst, const T*, T*>;
        using reference = std::conditional_t<IsConst, const T&, T&>;

    private:
        using BasePtr = std::conditional_t<IsConst, const NodeBase*, NodeBase*>;
        using NodePtr = std::conditional_t<IsConst, const Node<T>*, Node<T>*>;

        BasePtr node_ = nullptr;

#ifndef NDEBUG
        BasePtr head_addr_ = nullptr;
#endif

        template <typename, typename>
        friend class forward_list;

        friend class ForwardListIterator<T, true>; //for type casting

#ifndef NDEBUG
        ForwardListIterator(BasePtr node, BasePtr head_addr) noexcept
            : node_(node), head_addr_(head_addr) {
        }
#else
        explicit ForwardListIterator(BasePtr node) noexcept
            : node_(node) {
        }
#endif

    public:
        ForwardListIterator() noexcept = default;
        ForwardListIterator(const ForwardListIterator&) noexcept = default;
        ForwardListIterator& operator=(const ForwardListIterator&) noexcept = default;
        
        //iterator -> const_iterator, method exists only within the body of a const iterator.
        ForwardListIterator(const ForwardListIterator<T, false>& other) noexcept requires IsConst
        : node_(other.node_) 
#ifndef NDEBUG
            , head_addr_(other.head_addr_) 
#endif
        {}

        reference operator*() const noexcept {
            assert(node_ != nullptr && "cannot dereference end() iterator");
            assert(node_ != head_addr_ && "cannot dereference before_begin() iterator");
            return *static_cast<NodePtr>(node_)->val_ptr();
        }

        pointer operator->() const noexcept {
            assert(node_ != nullptr && "cannot dereference end() iterator");
            assert(node_ != head_addr_ && "cannot dereference before_begin() iterator");
            return static_cast<NodePtr>(node_)->val_ptr();
        }

        ForwardListIterator& operator++() noexcept {
            assert(node_ != nullptr && "cannot increment end() iterator");
            node_ = node_->next;
            return *this;
        }

        ForwardListIterator operator++(int) noexcept {
            ForwardListIterator tmp = *this;
            ++(*this);
            return tmp;
        }

        template <typename U, bool Const1, bool Const2>
        friend bool operator==(const ForwardListIterator<U, Const1>& lhs, const ForwardListIterator<U, Const2>& rhs) noexcept;
    };
    template <typename T, bool Const1, bool Const2>
    bool operator==(const ForwardListIterator<T, Const1>& lhs, const ForwardListIterator<T, Const2>& rhs) noexcept {
        return lhs.node_ == rhs.node_;
    }


    template<typename T, typename Alloc = ::std::allocator<T>>
    class forward_list {
    public:
        static_assert(std::is_same_v<T, typename Alloc::value_type>,
            "forward_list<T, Alloc> requires that Alloc's value_type match T");

        using value_type = T;
        using allocator_type = Alloc;
        using size_type = size_t;
        using difference_type = ptrdiff_t;
        using pointer = typename std::allocator_traits<Alloc>::pointer;
        using const_pointer = typename std::allocator_traits<Alloc>::const_pointer;
        using reference = T&;
        using const_reference = const T&;
        using iterator = ForwardListIterator<T, false>;
        using const_iterator = ForwardListIterator<T, true>;

    private:
        using NodeType = Node<T>;
        using NodeAlloc = typename std::allocator_traits<Alloc>::template rebind_alloc<NodeType>;
        using NodeTraits = std::allocator_traits<NodeAlloc>;

        [[no_unique_address]] NodeBase head_;
        [[no_unique_address]] NodeAlloc alloc_;

        iterator make_iter(NodeBase* ptr) noexcept;
        const_iterator make_const_iter(const NodeBase* ptr) const noexcept;

        template <typename... Args>
        NodeType* create_node(Args&&... args);
        
        void destroy_node(NodeType* node) noexcept;

        void erase_range_after(NodeBase* prev, NodeBase* last) noexcept;

        template <std::input_iterator InputIt>
        requires std::constructible_from<T, std::iter_reference_t<InputIt>>
        NodeBase* insert_range_after(NodeBase* pos, InputIt first, InputIt last);

        NodeBase* insert_count_after(NodeBase* pos, size_type count, const T& value);

        void move_assign_from_different_alloc(forward_list&& other);

    public:
        forward_list() noexcept(noexcept(NodeAlloc())) = default;
        explicit forward_list(const Alloc& alloc) noexcept(std::is_nothrow_copy_constructible_v<Alloc>)
            : alloc_(alloc) {
        }
        explicit forward_list(size_type count, const Alloc& alloc = Alloc());
        forward_list(size_type count, const T& value, const Alloc& alloc = Alloc());
        template <std::input_iterator InputIt>
        requires std::constructible_from<T, std::iter_reference_t<InputIt>>
        forward_list(InputIt first, InputIt last, const Alloc& alloc = Alloc());
        forward_list(std::initializer_list<T> ilist, const Alloc& alloc = Alloc())
            : forward_list(ilist.begin(), ilist.end(), alloc) {
        }
        forward_list(const forward_list& other)
            : forward_list(other.begin(), other.end(), 
                NodeTraits::select_on_container_copy_construction(other.alloc_)) {
        }
        forward_list(const forward_list& other, const Alloc& alloc)
            : forward_list(other.begin(), other.end(), alloc) {
        }
        forward_list(forward_list&& other) noexcept : alloc_(std::move(other.alloc_)) {
            head_.next = other.head_.next;
            other.head_.next = nullptr;
        }
        forward_list(forward_list&& other, const Alloc& alloc);
        ~forward_list() {
            clear();
        }

        forward_list& operator=(const forward_list& other);
        forward_list& operator=(forward_list&& other) noexcept(
            NodeTraits::propagate_on_container_move_assignment::value || 
            NodeTraits::is_always_equal::value);
        forward_list& operator=(std::initializer_list<T> ilist) {
            assign(ilist.begin(), ilist.end());
            return *this;
        }

        template <std::input_iterator InputIt>
        void assign(InputIt first, InputIt last);
        void assign(size_type count, const T& value);
        void assign(std::initializer_list<T> ilist) {
            assign(ilist.begin(), ilist.end());
        }

        allocator_type get_allocator() const noexcept {
            return allocator_type(alloc_);
        }
        reference front() noexcept {
            assert(!empty() && "front() called on empty forward_list");
            return *static_cast<NodeType*>(head_.next)->val_ptr();
        }
        const_reference front() const noexcept {
            assert(!empty() && "front() called on empty forward_list");
            return *static_cast<const NodeType*>(head_.next)->val_ptr();
        }

        iterator before_begin() noexcept { return make_iter(&head_); }
        const_iterator before_begin() const noexcept { return make_const_iter(&head_); }
        const_iterator cbefore_begin() const noexcept { return make_const_iter(&head_); }

        iterator begin() noexcept { return make_iter(head_.next); }
        const_iterator begin() const noexcept { return make_const_iter(head_.next); }
        const_iterator cbegin() const noexcept { return make_const_iter(head_.next); }

        iterator end() noexcept { return make_iter(nullptr); }
        const_iterator end() const noexcept { return make_const_iter(nullptr); }
        const_iterator cend() const noexcept { return make_const_iter(nullptr); }

        bool empty() const noexcept { return head_.next == nullptr; }
        size_type max_size() const noexcept { return NodeTraits::max_size(alloc_); }
        size_type size() const noexcept {
            return static_cast<size_type>(std::distance(begin(), end()));
        }

        void clear() noexcept { erase_range_after(&head_, nullptr); }
        
        void resize(size_type count);
        void resize(size_type count, const T& value);

        template <typename... Args>
        reference emplace_front(Args&&... args);
        void push_front(const T& value) { emplace_front(value); }
        void push_front(T&& value) { emplace_front(std::move(value)); }
        void pop_front() noexcept;
        
        template <typename... Args>
        iterator emplace_after(const_iterator pos, Args&&... args);
        iterator insert_after(const_iterator pos, const T& value) {
            return emplace_after(pos, value);
        }
        iterator insert_after(const_iterator pos, T&& value) {
            return emplace_after(pos, std::move(value));
        }
        iterator insert_after(const_iterator pos, size_type count, const T& value) {
            assert(pos.node_ != nullptr && "cannot insert_after end() iterator");
            return make_iter(insert_count_after(const_cast<NodeBase*>(pos.node_), count, value));
        }
        template <std::input_iterator InputIt>
        iterator insert_after(const_iterator pos, InputIt first, InputIt last) {
            assert(pos.node_ != nullptr && "cannot insert_after end() iterator");
            return make_iter(insert_range_after(const_cast<NodeBase*>(pos.node_), first, last));
        }
        iterator insert_after(const_iterator pos, std::initializer_list<T> ilist) {
            return insert_after(pos, ilist.begin(), ilist.end());
        }

        iterator erase_after(const_iterator pos) noexcept;
        iterator erase_after(const_iterator first, const_iterator last) noexcept;

        void swap(forward_list& other) noexcept(
            NodeTraits::propagate_on_container_swap::value || 
            NodeTraits::is_always_equal::value);

        void reverse() noexcept;
    };
   
    /// ---- IMPLEMENTATION ---- ///
#pragma region compare
    template <typename T, typename Alloc>
    bool operator==(const my::forward_list<T, Alloc>& lhs, const my::forward_list<T, Alloc>& rhs) {
        if (&lhs == &rhs) return true;
        
        typename my::forward_list<T, Alloc>::const_iterator it1 = lhs.begin();
        typename my::forward_list<T, Alloc>::const_iterator it2 = rhs.begin();
        while (it1 != lhs.end() && it2 != rhs.end()) {
            if (!(*it1 == *it2)) {
                return false;
            }
            ++it1;
            ++it2;
        }
        return it1 == lhs.end() && it2 == rhs.end();
    }

    template <typename T, typename Alloc>
    bool operator!=(const my::forward_list<T, Alloc>& lhs, const my::forward_list<T, Alloc>& rhs) {
        return !(lhs == rhs);
    }

    template <typename T, typename Alloc>
    bool operator<(const my::forward_list<T, Alloc>& lhs, const my::forward_list<T, Alloc>& rhs) {
        if (&lhs == &rhs) return false;
        
        typename my::forward_list<T, Alloc>::const_iterator it1 = lhs.begin();
        typename my::forward_list<T, Alloc>::const_iterator it2 = rhs.begin();
        while (it1 != lhs.end() && it2 != rhs.end()) {
            if (*it1 < *it2) {
                return true;
            }
            if (*it2 < *it1) {
                return false;
            }
            ++it1;
            ++it2;
        }
        return it1 == lhs.end() && it2 != rhs.end();
    }

    template <typename T, typename Alloc>
    bool operator>(const my::forward_list<T, Alloc>& lhs, const my::forward_list<T, Alloc>& rhs) {
        return rhs < lhs;
    }

    template <typename T, typename Alloc>
    bool operator<=(const my::forward_list<T, Alloc>& lhs, const my::forward_list<T, Alloc>& rhs) {
        return !(rhs < lhs);
    }

    template <typename T, typename Alloc>
    bool operator>=(const my::forward_list<T, Alloc>& lhs, const my::forward_list<T, Alloc>& rhs) {
        return !(lhs < rhs);
    }
#pragma endregion

#pragma region private
    template<typename T, typename Alloc>
    inline my::forward_list<T, Alloc>::iterator my::forward_list<T, Alloc>::make_iter(NodeBase* ptr) noexcept {
#ifndef NDEBUG
        return iterator(ptr, &head_);
#else
        return iterator(ptr);
#endif
    }

    template<typename T, typename Alloc>
    inline my::forward_list<T, Alloc>::const_iterator my::forward_list<T, Alloc>::make_const_iter(const NodeBase* ptr) const noexcept {
#ifndef NDEBUG
        return const_iterator(ptr, &head_);
#else
        return const_iterator(ptr);
#endif
    }

    template<typename T, typename Alloc>
    template <typename... Args>
    inline my::forward_list<T, Alloc>::NodeType* my::forward_list<T, Alloc>::create_node(Args&&... args) {
        NodeType* node = NodeTraits::allocate(alloc_, 1);
        try {
            NodeTraits::construct(alloc_, static_cast<NodeBase*>(node));
            NodeTraits::construct(alloc_, node->raw_ptr(), std::forward<Args>(args)...);
        }
        catch (...) {
            NodeTraits::deallocate(alloc_, node, 1);
            throw;
        }
        return node;
    }

    template<typename T, typename Alloc>
    inline void my::forward_list<T, Alloc>::destroy_node(NodeType* node) noexcept {
        NodeTraits::destroy(alloc_, node->val_ptr());
        NodeTraits::destroy(alloc_, static_cast<NodeBase*>(node));
        NodeTraits::deallocate(alloc_, node, 1);
    }

    template<typename T, typename Alloc>
    inline void my::forward_list<T, Alloc>::erase_range_after(NodeBase* prev, NodeBase* last) noexcept {
        NodeBase* curr = prev->next;
        while (curr != last) {
            NodeBase* next = curr->next;
            destroy_node(static_cast<NodeType*>(curr));
            curr = next;
        }
        prev->next = last;
    }

    template<typename T, typename Alloc>
    template <std::input_iterator InputIt>
    requires std::constructible_from<T, std::iter_reference_t<InputIt>>
    inline NodeBase* my::forward_list<T, Alloc>::insert_range_after(NodeBase* pos, InputIt first, InputIt last) {
        NodeBase* curr = pos;
        try {
            for (; first != last; ++first) {
                NodeType* new_node = create_node(*first);
                new_node->next = curr->next;
                curr->next = new_node;
                curr = new_node;
            }
        }
        catch (...) {
            erase_range_after(pos, curr->next);
            throw;
        }
        return curr;
    }

    template<typename T, typename Alloc>
    inline NodeBase* my::forward_list<T, Alloc>::insert_count_after(NodeBase* pos, size_type count, const T& value) {
        NodeBase* curr = pos;
        try {
            for (size_type i = 0; i < count; i++) {
                NodeType* new_node = create_node(value);
                new_node->next = curr->next;
                curr->next = new_node;
                curr = new_node;
            }
        }
        catch (...) {
            erase_range_after(pos, curr->next);
            throw;

        }
        return curr;
    }

    template<typename T, typename Alloc>
    inline void my::forward_list<T, Alloc>::move_assign_from_different_alloc(forward_list&& other) {
        NodeBase* prev = &head_;
        NodeBase* curr = head_.next;
        NodeBase* other_curr = other.head_.next;

        while (curr != nullptr && other_curr != nullptr) {
            *static_cast<NodeType*>(curr)->val_ptr() =
                std::move(*static_cast<NodeType*>(other_curr)->val_ptr());
            prev = curr;
            curr = curr->next;
            other_curr = other_curr->next;
        }

        if (curr != nullptr) {
            erase_range_after(prev, nullptr);
        }
        else {
            while (other_curr != nullptr) {
                NodeType* new_node = create_node(
                    std::move(*static_cast<NodeType*>(other_curr)->val_ptr())
                );
                prev->next = new_node;
                prev = new_node;
                other_curr = other_curr->next;
            }
        }
        other.erase_range_after(&other.head_, nullptr);
    }
#pragma endregion
    
#pragma region constructors
    template<typename T, typename Alloc>
    inline my::forward_list<T, Alloc>::forward_list(size_type count, const Alloc& alloc)
        : alloc_(alloc) {
        NodeBase* curr = &head_;
        try {
            for (size_type i = 0; i < count; i++) {
                NodeType* new_node = create_node();
                curr->next = new_node;
                curr = new_node;
            }
        }
        catch (...) {
            clear();
            throw;
        }
    }

    template<typename T, typename Alloc>
    inline my::forward_list<T, Alloc>::forward_list(size_type count, const T& value, const Alloc& alloc)
        : alloc_(alloc) {
        NodeBase* curr = &head_;
        try {
            for (size_type i = 0; i < count; i++) {
                NodeType* new_node = create_node(value);
                curr->next = new_node;
                curr = new_node;
            }
        }
        catch (...) {
            clear();
            throw;
        }
    }

    template<typename T, typename Alloc>
    template <std::input_iterator InputIt>
    requires std::constructible_from<T, std::iter_reference_t<InputIt>>
    inline my::forward_list<T, Alloc>::forward_list(InputIt first, InputIt last, const Alloc& alloc)
        : alloc_(alloc) {
        NodeBase* curr = &head_;
        try {
            for (; first != last; ++first) {
                NodeType* new_node = create_node(*first);
                curr->next = new_node;
                curr = new_node;
            }
        }
        catch (...) {
            clear();
            throw;
        }
    }

    template<typename T, typename Alloc>
    inline my::forward_list<T, Alloc>::forward_list(forward_list&& other, const Alloc& alloc)
        : alloc_(alloc) {
        if (alloc_ == other.alloc_) {
            head_.next = other.head_.next;
            other.head_.next = nullptr;
        }
        else {
            try {
                move_assign_from_different_alloc(std::move(other));
            }
            catch (...) {
                clear();
            }
        }
    }
#pragma endregion

#pragma region assign
    template<typename T, typename Alloc>
    inline my::forward_list<T, Alloc>& my::forward_list<T, Alloc>::operator=(const forward_list& other) {
        if (this == &other) return *this;

        if constexpr (NodeTraits::propagate_on_container_copy_assignment::value) {
            if (alloc_ != other.alloc_) {
                clear();
            }
            alloc_ = other.alloc_;
        }
        assign(other.begin(), other.end());
        return *this;
    }

    template<typename T, typename Alloc>
    inline my::forward_list<T, Alloc>& my::forward_list<T, Alloc>::operator=(forward_list&& other) noexcept(
        NodeTraits::propagate_on_container_move_assignment::value ||
        NodeTraits::is_always_equal::value) {
        if (this == &other) return *this;

        if constexpr (NodeTraits::propagate_on_container_move_assignment::value) {
            clear();
            alloc_ = std::move(other.alloc_);
            head_.next = other.head_.next;
            other.head_.next = nullptr;
        }
        else if (alloc_ == other.alloc_) {
            clear();
            head_.next = other.head_.next;
            other.head_.next = nullptr;
        }
        else {
            move_assign_from_different_alloc(std::move(other));
        }
        return *this;
    }

    template<typename T, typename Alloc>
    template <std::input_iterator InputIt>
    inline void my::forward_list<T, Alloc>::assign(InputIt first, InputIt last) {
        NodeBase* prev = &head_;
        NodeBase* curr = head_.next;

        while (curr != nullptr && first != last) {
            *static_cast<NodeType*>(curr)->val_ptr() = *first;
            prev = curr;
            curr = curr->next;
            ++first;
        }
        if (curr != nullptr) {
            erase_range_after(prev, nullptr);
        }
        else {
            insert_range_after(prev, first, last);
        }
    }

    template<typename T, typename Alloc>
    inline void my::forward_list<T, Alloc>::assign(size_type count, const T& value) {
        NodeBase* prev = &head_;
        NodeBase* curr = head_.next;

        while (curr != nullptr && count > 0) {
            *static_cast<NodeType*>(curr)->val_ptr() = value;
            prev = curr;
            curr = curr->next;
            --count;
        }
        if (curr != nullptr) {
            erase_range_after(prev, nullptr);
        }
        else {
            for (; count > 0; count--) {
                NodeType* new_node = create_node(value);
                prev->next = new_node;
                prev = new_node;
            }
        }
    }
#pragma endregion

#pragma region insert/emplace/erase
    template<typename T, typename Alloc>
    template <typename... Args>
    inline my::forward_list<T, Alloc>::reference my::forward_list<T, Alloc>::emplace_front(Args&&... args) {
        NodeType* new_node = create_node(std::forward<Args>(args)...);
        new_node->next = head_.next;
        head_.next = new_node;
        return *new_node->val_ptr();
    }

    template<typename T, typename Alloc>
    inline void my::forward_list<T, Alloc>::pop_front() noexcept {
        assert(!empty() && "pop_front() called on empty forward_list");
        NodeBase* tmp = head_.next;
        head_.next = tmp->next;
        destroy_node(static_cast<NodeType*>(tmp));
    }

    template<typename T, typename Alloc>
    template <typename... Args>
    inline my::forward_list<T, Alloc>::iterator my::forward_list<T, Alloc>::emplace_after(const_iterator pos, Args&&... args) {
        assert(pos.node_ != nullptr && "cannot emplace_after end() iterator");
        NodeType* new_node = create_node(std::forward<Args>(args)...);
        NodeBase* prev = const_cast<NodeBase*>(pos.node_);
        new_node->next = prev->next;
        prev->next = new_node;
        return make_iter(new_node);
    }

    template<typename T, typename Alloc>
    inline my::forward_list<T, Alloc>::iterator my::forward_list<T, Alloc>::erase_after(const_iterator pos) noexcept {
        assert(pos.node_ != nullptr && pos.node_->next != nullptr && "Nothing to erase after pos");
        NodeBase* prev = const_cast<NodeBase*>(pos.node_);
        NodeBase* target = prev->next;
        prev->next = target->next;
        destroy_node(static_cast<NodeType*>(target));
        return make_iter(prev->next);
    }

    template<typename T, typename Alloc>
    inline my::forward_list<T, Alloc>::iterator my::forward_list<T, Alloc>::erase_after(const_iterator first, const_iterator last) noexcept {
        assert(first.node_ != nullptr && "Invalid first iterator in erase_after");
        if (first == last) return make_iter(const_cast<NodeBase*>(last.node_));

        NodeBase* prev = const_cast<NodeBase*>(first.node_);
        NodeBase* end = const_cast<NodeBase*>(last.node_);
        erase_range_after(prev, end);
        return make_iter(end);
    }
#pragma endregion

#pragma region size/swap
    template<typename T, typename Alloc>
    inline void my::forward_list<T, Alloc>::resize(size_type count) {
        NodeBase* prev = &head_;
        size_type current_size = 0;

        while (prev->next != nullptr && current_size < count) {
            prev = prev->next;
            ++current_size;
        }

        if (prev->next != nullptr) {
            erase_range_after(prev, nullptr);
        }
        else {
            NodeBase* tail = prev;
            try {
                for (; current_size < count; ++current_size) {
                    NodeType* new_node = create_node();
                    tail->next = new_node;
                    tail = new_node;
                }
            }
            catch (...) {
                erase_range_after(prev, nullptr);
                throw;
            }
        }
    }

    template<typename T, typename Alloc>
    inline void my::forward_list<T, Alloc>::resize(size_type count, const value_type& value) {
        NodeBase* prev = &head_;
        size_type current_size = 0;

        while (prev->next != nullptr && current_size < count) {
            prev = prev->next;
            ++current_size;
        }

        if (prev->next != nullptr) {
            erase_range_after(prev, nullptr);
        }
        else {
            NodeBase* tail = prev;
            try {
                for (; current_size < count; ++current_size) {
                    NodeType* new_node = create_node(value);
                    tail->next = new_node;
                    tail = new_node;
                }
            }
            catch (...) {
                erase_range_after(prev, nullptr);
                throw;
            }
        }
    }
    
    template<typename T, typename Alloc>
    inline void my::forward_list<T, Alloc>::swap(forward_list& other) noexcept(
        NodeTraits::propagate_on_container_swap::value ||
        NodeTraits::is_always_equal::value) {
        if (this == &other) return;

        if constexpr (NodeTraits::propagate_on_container_swap::value) {
            std::swap(alloc_, other.alloc_);
        }
        else {
            assert(alloc_ == other.alloc_ &&
                "swapping containers with unequal non-propagating allocators");
        }
        std::swap(head_.next, other.head_.next);
    }

    template <typename T, typename Alloc>
    void swap(my::forward_list<T, Alloc>& lhs, my::forward_list<T, Alloc>& rhs) noexcept(noexcept(lhs.swap(rhs))) {
        lhs.swap(rhs);
    }

    template<typename T, typename Alloc>
    inline void my::forward_list<T, Alloc>::reverse() noexcept {
        NodeBase* prev = nullptr;
        NodeBase* curr = head_.next;

        while (curr != nullptr) {
            NodeBase* next = curr->next;
            curr->next = prev;
            prev = curr;
            curr = next;
        }

        head_.next = prev;
    }
#pragma endregion

} //namespace my