#include "my/forward_list.h"
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

// ====================== Helper classes ===========================
namespace {
    // Allocator that tracks copies, moves, and propagation traits
    template <typename T>
    struct TrackingAllocator {
        using value_type = T;
        TrackingAllocator() = default;
        TrackingAllocator(int id) : id(id) {}
        int id = 0;

        template <typename U>
        TrackingAllocator(const TrackingAllocator<U>& other) noexcept : id(other.id) {}

        T* allocate(std::size_t n) { return static_cast<T*>(::operator new(n * sizeof(T))); }
        void deallocate(T* p, std::size_t) { ::operator delete(p); }

        using propagate_on_container_copy_assignment = std::true_type;
        using propagate_on_container_move_assignment = std::true_type;
        using propagate_on_container_swap = std::true_type;
        using is_always_equal = std::false_type;

        template <typename U> bool operator==(const TrackingAllocator<U>& other) const { return id == other.id; }
        template <typename U> bool operator!=(const TrackingAllocator<U>& other) const { return id != other.id; }
    };

    template <typename T>
    struct NoPropMoveAlloc {
        using value_type = T;
        NoPropMoveAlloc() = default;
        NoPropMoveAlloc(int id) : id(id) {}
        int id = 0;

        template <typename U>
        NoPropMoveAlloc(const NoPropMoveAlloc<U>& other) noexcept : id(other.id) {}

        T* allocate(std::size_t n) { return static_cast<T*>(::operator new(n * sizeof(T))); }
        void deallocate(T* p, std::size_t) { ::operator delete(p); }

        using propagate_on_container_copy_assignment = std::true_type;
        using propagate_on_container_move_assignment = std::false_type;
        using propagate_on_container_swap = std::true_type;
        using is_always_equal = std::false_type;

        template <typename U> bool operator==(const NoPropMoveAlloc<U>& other) const { return id == other.id; }
        template <typename U> bool operator!=(const NoPropMoveAlloc<U>& other) const { return id != other.id; }
    };

    // Type that throws on copy/move after a certain count
    static int throw_counter = 0;
    static int throw_limit = -1;
    struct ThrowOnCopy {
        int value;
        ThrowOnCopy(int v = 0) : value(v) {}
        ThrowOnCopy(const ThrowOnCopy& other) {
            if (throw_limit >= 0 && throw_counter++ >= throw_limit)
                throw std::runtime_error("ThrowOnCopy copy exception");
            value = other.value;
        }
        ThrowOnCopy(ThrowOnCopy&& other) noexcept(false) {
            if (throw_limit >= 0 && throw_counter++ >= throw_limit)
                throw std::runtime_error("ThrowOnCopy move exception");
            value = other.value;
            other.value = -1;
        }
        ThrowOnCopy& operator=(const ThrowOnCopy& other) {
            if (throw_limit >= 0 && throw_counter++ >= throw_limit)
                throw std::runtime_error("ThrowOnCopy copy assignment exception");
            value = other.value;
            return *this;
        }
        ThrowOnCopy& operator=(ThrowOnCopy&& other) noexcept(false) {
            if (throw_limit >= 0 && throw_counter++ >= throw_limit)
                throw std::runtime_error("ThrowOnCopy move assignment exception");
            value = other.value;
            other.value = -1;
            return *this;
        }
        ~ThrowOnCopy() = default;
    };
    bool operator==(const ThrowOnCopy& a, const ThrowOnCopy& b) { return a.value == b.value; }
    bool operator!=(const ThrowOnCopy& a, const ThrowOnCopy& b) { return !(a == b); }

    class InputIt {
        int val_;
        int max_;
        int step_ = 0;
    public:
        using iterator_category = std::input_iterator_tag;
        using value_type = int;
        using difference_type = std::ptrdiff_t;
        using pointer = const int*;
        using reference = const int&;

        InputIt() : val_(0), max_(0) {}
        InputIt(int start, int count) : val_(start), max_(start + count) {}
        reference operator*() const { return val_; }
        InputIt& operator++() { ++val_; ++step_; return *this; }
        InputIt operator++(int) { InputIt tmp = *this; ++(*this); return tmp; }
        bool operator==(const InputIt& other) const { return val_ == other.val_; }
        bool operator!=(const InputIt& other) const { return !(*this == other); }
    };

    // Helper: convert any container to std::vector for easy comparisons
    template <typename Container>
    std::vector<typename Container::value_type> ToVector(const Container& c) {
        return std::vector<typename Container::value_type>(c.begin(), c.end());
    }
} //namespace

// ====================== Tests ================================

TEST(ForwardListTests, DefaultConstructor) {
    my::forward_list<int> fl;
    EXPECT_TRUE(fl.empty());
    EXPECT_TRUE(fl.begin() == fl.end());
    EXPECT_TRUE(fl.before_begin() != fl.end());
}

TEST(ForwardListTests, ConstructorWithAllocator) {
    TrackingAllocator<int> alloc(42);
    my::forward_list<int, TrackingAllocator<int>> fl(alloc);
    EXPECT_TRUE(fl.empty());
    EXPECT_EQ(fl.get_allocator().id, 42);
}

TEST(ForwardListTests, ConstructorSize) {
    my::forward_list<int> fl(5);
    EXPECT_EQ(fl.size(), 5u);
    EXPECT_EQ(ToVector(fl), (std::vector<int>{0, 0, 0, 0, 0}));
}

TEST(ForwardListTests, ConstructorSizeAndValue) {
    my::forward_list<std::string> fl(3, "hello");
    EXPECT_EQ(fl.size(), 3u);
    EXPECT_EQ(ToVector(fl), (std::vector<std::string>{"hello", "hello", "hello"}));
}

TEST(ForwardListTests, ConstructorSizeAlloc) {
    TrackingAllocator<int> alloc(100);
    my::forward_list<int, TrackingAllocator<int>> fl(5, alloc);
    EXPECT_EQ(fl.size(), 5u);
    EXPECT_EQ(fl.get_allocator().id, 100);
}

TEST(ForwardListTests, ConstructorSizeValueAlloc) {
    TrackingAllocator<int> alloc(55);
    my::forward_list<int, TrackingAllocator<int>> fl(3, 7, alloc);
    EXPECT_EQ(fl.size(), 3u);
    EXPECT_EQ(fl.get_allocator().id, 55);
    EXPECT_EQ(ToVector(fl), (std::vector<int>{7, 7, 7}));
}

TEST(ForwardListTests, ConstructorForwardIterators) {
    std::vector<int> src = { 1, 2, 3, 4, 5 };
    my::forward_list<int> fl(src.begin(), src.end());
    EXPECT_EQ(fl.size(), 5u);
    EXPECT_EQ(ToVector(fl), src);
}

TEST(ForwardListTests, ConstructorInputIterators) {
    InputIt begin(10, 4);
    InputIt end(14, 0);
    my::forward_list<int> fl(begin, end);
    EXPECT_EQ(fl.size(), 4u);
    EXPECT_EQ(ToVector(fl), (std::vector<int>{10, 11, 12, 13}));
}

TEST(ForwardListTests, ConstructorInitializerList) {
    my::forward_list<double> fl = { 1.1, 2.2, 3.3 };
    EXPECT_EQ(fl.size(), 3u);
    auto vec = ToVector(fl);
    EXPECT_DOUBLE_EQ(vec[0], 1.1);
    EXPECT_DOUBLE_EQ(vec[2], 3.3);
}

TEST(ForwardListTests, CopyConstructor) {
    my::forward_list<int> original = { 7, 8, 9 };
    my::forward_list<int> copy(original);
    EXPECT_EQ(ToVector(copy), (std::vector<int>{7, 8, 9}));
    *copy.begin() = 100;
    EXPECT_EQ(*original.begin(), 7);
}

TEST(ForwardListTests, MoveConstructor) {
    my::forward_list<int> original = { 1, 2, 3 };
    int* old_data = &*original.begin();
    my::forward_list<int> moved(std::move(original));
    EXPECT_EQ(&*moved.begin(), old_data);
    EXPECT_EQ(ToVector(moved), (std::vector<int>{1, 2, 3}));
    EXPECT_TRUE(original.empty());
}

TEST(ForwardListTests, CopyWithAllocator) {
    TrackingAllocator<int> alloc(77);
    using FL = my::forward_list<int, TrackingAllocator<int>>;
    FL original = { 10, 20 };
    FL copy(original, alloc);
    EXPECT_EQ(ToVector(copy), (std::vector<int>{10, 20}));
    EXPECT_EQ(copy.get_allocator().id, 77);
    EXPECT_NE(original.get_allocator().id, 77);
}

TEST(ForwardListTests, MoveWithAllocator) {
    TrackingAllocator<int> alloc1(1), alloc2(2);
    using FL = my::forward_list<int, TrackingAllocator<int>>;
    FL original({ 1, 2, 3 }, alloc1);
    int* old_data = &*original.begin();
    FL moved(std::move(original), alloc2);
    EXPECT_EQ(ToVector(moved), (std::vector<int>{1, 2, 3}));
    EXPECT_EQ(moved.get_allocator().id, 2);
    EXPECT_NE(&*moved.begin(), old_data);
    EXPECT_TRUE(original.empty());
}

TEST(ForwardListTests, MoveWithSameAllocator) {
    TrackingAllocator<int> alloc1(1);
    using FL = my::forward_list<int, TrackingAllocator<int>>;
    FL original({ 1, 2, 3 }, alloc1);
    int* old_data = &*original.begin();
    FL moved(std::move(original), alloc1);
    EXPECT_EQ(moved.get_allocator().id, 1);
    EXPECT_EQ(&*moved.begin(), old_data);
    EXPECT_TRUE(original.empty());
}

// ======================= assign ===============================

TEST(ForwardListTests, AssignCount) {
    my::forward_list<int> fl;
    fl.assign(4, 42);
    EXPECT_EQ(fl.size(), 4u);
    EXPECT_EQ(ToVector(fl), (std::vector<int>{42, 42, 42, 42}));
    fl.assign(0, 99);
    EXPECT_TRUE(fl.empty());
}

TEST(ForwardListTests, AssignLongerRange) {
    my::forward_list<int> fl;
    std::vector<int> src = { 10, 20, 30 };
    fl.assign(src.begin(), src.end());
    EXPECT_EQ(ToVector(fl), src);
}

TEST(ForwardListTests, AssignInitializerList) {
    my::forward_list<int> fl;
    fl.assign({ 100, 200, 300 });
    EXPECT_EQ(ToVector(fl), (std::vector<int>{100, 200, 300}));
}

TEST(ForwardListTests, AssignShorterRange) {
    my::forward_list<int> fl = { 1, 2, 3, 4, 5 };
    std::vector<int> src = { 10, 20 };
    fl.assign(src.begin(), src.end());
    EXPECT_EQ(ToVector(fl), src);
}

TEST(ForwardListTests, CopyAssignment) {
    my::forward_list<int> fl1 = { 1, 2, 3 };
    my::forward_list<int> fl2 = { 4, 5 };
    fl2 = fl1;
    EXPECT_EQ(ToVector(fl2), (std::vector<int>{1, 2, 3}));
    EXPECT_EQ(ToVector(fl1), (std::vector<int>{1, 2, 3}));
    fl1 = fl1;  // self-assignment
    EXPECT_EQ(ToVector(fl1), (std::vector<int>{1, 2, 3}));
}

TEST(ForwardListTests, MoveAssignment) {
    my::forward_list<int> fl1 = { 10, 20, 30 };
    my::forward_list<int> fl2;
    fl2 = std::move(fl1);
    EXPECT_EQ(ToVector(fl2), (std::vector<int>{10, 20, 30}));
    EXPECT_TRUE(fl1.empty());
    fl2 = std::move(fl2);  // self-move
    EXPECT_FALSE(fl2.empty());
}

TEST(ForwardListTests, MoveAssignmentNoPropagateSameAlloc) {
    using FL = my::forward_list<int, NoPropMoveAlloc<int>>;
    NoPropMoveAlloc<int> alloc(10);
    FL fl1({ 1, 2, 3 }, alloc);
    FL fl2({ 4, 5 }, alloc);

    int* old_data = &*fl1.begin();
    fl2 = std::move(fl1);

    EXPECT_EQ(fl2.get_allocator().id, 10);
    EXPECT_EQ(ToVector(fl2), (std::vector<int>{1, 2, 3}));
    EXPECT_EQ(&*fl2.begin(), old_data);
    EXPECT_TRUE(fl1.empty());
}

TEST(ForwardListTests, MoveAssignmentNoPropagateDifferentAlloc) {
    using FL = my::forward_list<int, NoPropMoveAlloc<int>>;
    FL fl1({ 1, 2, 3 }, NoPropMoveAlloc<int>(10));
    FL fl2({ 4, 5 }, NoPropMoveAlloc<int>(20));

    int* old_data = &*fl1.begin();
    fl2 = std::move(fl1);

    EXPECT_EQ(fl2.get_allocator().id, 20);
    EXPECT_EQ(ToVector(fl2), (std::vector<int>{1, 2, 3}));
    EXPECT_NE(&*fl2.begin(), old_data);
    EXPECT_TRUE(fl1.empty());
}

TEST(ForwardListTests, AssignmentInitializerList) {
    my::forward_list<int> fl;
    fl = { 7, 8, 9 };
    EXPECT_EQ(ToVector(fl), (std::vector<int>{7, 8, 9}));
    fl = {};
    EXPECT_TRUE(fl.empty());
}

// ======================= Element access =======================

TEST(ForwardListTests, Front) {
    my::forward_list<int> fl = { 10, 20, 30 };
    EXPECT_EQ(fl.front(), 10);
    fl.front() = 100;
    EXPECT_EQ(fl.front(), 100);
    const auto& cfl = fl;
    EXPECT_EQ(cfl.front(), 100);
}

// ======================= Modifiers ============================

TEST(ForwardListTests, Clear) {
    my::forward_list<int> fl = { 1, 2, 3 };
    fl.clear();
    EXPECT_TRUE(fl.empty());
    fl.clear();
}

TEST(ForwardListTests, PushFrontPopFront) {
    my::forward_list<int> fl;
    fl.push_front(10);
    EXPECT_EQ(fl.front(), 10);
    const int x = 20;
    fl.push_front(x);
    EXPECT_EQ(fl.front(), 20);
    fl.push_front(30);
    EXPECT_EQ(fl.front(), 30);
    EXPECT_EQ(ToVector(fl), (std::vector<int>{30, 20, 10}));

    fl.pop_front();
    EXPECT_EQ(fl.front(), 20);
    fl.pop_front();
    fl.pop_front();
    EXPECT_TRUE(fl.empty());
}

TEST(ForwardListTests, EmplaceFront) {
    my::forward_list<std::pair<int, int>> fl;
    auto& ref = fl.emplace_front(1, 2);
    EXPECT_EQ(ref.first, 1);
    EXPECT_EQ(ref.second, 2);
    fl.emplace_front(3, 4);
    EXPECT_EQ(fl.front().first, 3);
}

TEST(ForwardListTests, InsertAfterSingle) {
    my::forward_list<int> fl = { 10, 20, 30 };
    auto it = fl.insert_after(fl.begin(), 15);
    EXPECT_EQ(*it, 15);
    EXPECT_EQ(ToVector(fl), (std::vector<int>{10, 15, 20, 30}));

    it = fl.insert_after(fl.before_begin(), 5);
    EXPECT_EQ(*it, 5);
    EXPECT_EQ(ToVector(fl), (std::vector<int>{5, 10, 15, 20, 30}));
}

TEST(ForwardListTests, InsertAfterMoveElement) {
    my::forward_list<std::string> fl = { "a", "b" };
    std::string s = "c";
    fl.insert_after(fl.begin(), std::move(s));
    EXPECT_EQ(ToVector(fl), (std::vector<std::string>{"a", "c", "b"}));
    EXPECT_TRUE(s.empty());
}

TEST(ForwardListTests, InsertAfterCount) {
    my::forward_list<int> fl = { 1, 2, 3 };
    auto it = fl.insert_after(fl.begin(), 3, 99);
    EXPECT_EQ(*it, 99);
    EXPECT_EQ(ToVector(fl), (std::vector<int>{1, 99, 99, 99, 2, 3}));
}

TEST(ForwardListTests, InsertAfterRange) {
    my::forward_list<int> fl = { 1, 5 };
    std::vector<int> src = { 2, 3, 4 };
    auto it = fl.insert_after(fl.begin(), src.begin(), src.end());
    EXPECT_EQ(*it, 4);
    EXPECT_EQ(ToVector(fl), (std::vector<int>{1, 2, 3, 4, 5}));
}

TEST(ForwardListTests, InsertAfterEmptyRange) {
    my::forward_list<int> fl = { 1, 2 };
    std::vector<int> empty;
    auto it = fl.insert_after(fl.begin(), empty.begin(), empty.end());
    EXPECT_EQ(ToVector(fl), (std::vector<int>{1, 2}));
}

TEST(ForwardListTests, InsertAfterInitializerList) {
    my::forward_list<int> fl = { 100, 200 };
    fl.insert_after(fl.begin(), { 150, 175 });
    EXPECT_EQ(ToVector(fl), (std::vector<int>{100, 150, 175, 200}));
}

TEST(ForwardListTests, EmplaceAfter) {
    my::forward_list<std::string> fl = { "world" };
    auto it = fl.emplace_after(fl.before_begin(), "hello");
    EXPECT_EQ(*it, "hello");
    EXPECT_EQ(ToVector(fl), (std::vector<std::string>{"hello", "world"}));

    it = fl.emplace_after(fl.begin(), "beautiful");
    EXPECT_EQ(*it, "beautiful");
    EXPECT_EQ(ToVector(fl), (std::vector<std::string>{"hello", "beautiful", "world"}));
}

TEST(ForwardListTests, EraseAfterSingle) {
    my::forward_list<int> fl = { 1, 2, 3, 4 };
    auto it = fl.erase_after(fl.begin());
    EXPECT_EQ(*it, 3);
    EXPECT_EQ(ToVector(fl), (std::vector<int>{1, 3, 4}));

    it = fl.erase_after(fl.begin());
    EXPECT_EQ(ToVector(fl), (std::vector<int>{1, 4}));
}

TEST(ForwardListTests, EraseAfterRange) {
    my::forward_list<int> fl = { 1, 2, 3, 4, 5 };
    auto last = std::next(fl.begin(), 4);  // points to 5
    auto it = fl.erase_after(fl.begin(), last);
    EXPECT_EQ(it, last);
    EXPECT_EQ(*it, 5);
    EXPECT_EQ(ToVector(fl), (std::vector<int>{1, 5}));
}

TEST(ForwardListTests, ResizeDefault) {
    my::forward_list<int> fl = { 1, 2, 3 };
    fl.resize(5);
    EXPECT_EQ(ToVector(fl), (std::vector<int>{1, 2, 3, 0, 0}));
    fl.resize(2);
    EXPECT_EQ(ToVector(fl), (std::vector<int>{1, 2}));
    fl.resize(0);
    EXPECT_TRUE(fl.empty());
}

TEST(ForwardListTests, ResizeWithValue) {
    my::forward_list<std::string> fl;
    fl.resize(3, "yes");
    EXPECT_EQ(ToVector(fl), (std::vector<std::string>{"yes", "yes", "yes"}));
    fl.resize(1, "no");
    EXPECT_EQ(ToVector(fl), (std::vector<std::string>{"yes"}));
}

TEST(ForwardListTests, Swap) {
    my::forward_list<int> a = { 1, 2, 3 };
    my::forward_list<int> b = { 4, 5 };
    int* a_data = &*a.begin();
    int* b_data = &*b.begin();
    a.swap(b);
    EXPECT_EQ(ToVector(a), (std::vector<int>{4, 5}));
    EXPECT_EQ(ToVector(b), (std::vector<int>{1, 2, 3}));
    EXPECT_EQ(&*a.begin(), b_data);
    EXPECT_EQ(&*b.begin(), a_data);
}

// ======================= Comparisons ==========================

TEST(ForwardListTests, ComparisonOperators) {
    my::forward_list<int> a = { 1, 2, 3 };
    my::forward_list<int> b = { 1, 2, 3 };
    my::forward_list<int> c = { 1, 2, 4 };
    my::forward_list<int> d = { 1, 2 };
    EXPECT_TRUE(a == b);
    EXPECT_TRUE(a != c);
    EXPECT_TRUE(a < c);
    EXPECT_TRUE(c > a);
    EXPECT_TRUE(a > d);
    EXPECT_TRUE(d < a);
    EXPECT_TRUE(a >= b);
    EXPECT_TRUE(a <= b);
    EXPECT_TRUE(c >= a);
    EXPECT_TRUE(d <= a);
}

TEST(ForwardListTests, EmptyComparison) {
    my::forward_list<int> e1, e2;
    my::forward_list<int> ne = { 1 };
    EXPECT_TRUE(e1 == e2);
    EXPECT_TRUE(e1 != ne);
    EXPECT_TRUE(e1 < ne);
    EXPECT_TRUE(ne > e1);
}

// ======================= Allocator propagation ================

TEST(ForwardListTests, AllocatorPropagateOnCopy) {
    using FL = my::forward_list<int, TrackingAllocator<int>>;
    FL fl1(5, 1, TrackingAllocator<int>(1));
    FL fl2(TrackingAllocator<int>(2));
    fl2 = fl1;
    EXPECT_EQ(fl2.get_allocator().id, 1);
    EXPECT_EQ(fl2.size(), 5u);
}

TEST(ForwardListTests, AllocatorMoveAssignPropagate) {
    using FL = my::forward_list<int, TrackingAllocator<int>>;
    FL fl1(5, 1, TrackingAllocator<int>(1));
    FL fl2(TrackingAllocator<int>(2));
    fl2 = std::move(fl1);
    EXPECT_EQ(fl2.get_allocator().id, 1);
}

TEST(ForwardListTests, AllocatorSwap) {
    using FL = my::forward_list<int, TrackingAllocator<int>>;
    FL fl1(5, 1, TrackingAllocator<int>(10));
    FL fl2(3, 2, TrackingAllocator<int>(20));
    fl1.swap(fl2);
    EXPECT_EQ(fl1.get_allocator().id, 20);
    EXPECT_EQ(fl2.get_allocator().id, 10);
}

TEST(ForwardListTests, AllocatorSelectOnCopyConstruct) {
    using FL = my::forward_list<int, TrackingAllocator<int>>;
    FL fl1(3, 7, TrackingAllocator<int>(99));
    FL fl2(fl1);
    EXPECT_EQ(fl2.get_allocator().id, 99);
}

// ======================= Exception safety =====================

TEST(ForwardListTests, ExceptionSafetyCopyConstructor) {
    my::forward_list<ThrowOnCopy> fl1;
    fl1.emplace_front(1);
    fl1.emplace_front(2);
    fl1.emplace_front(3);

    throw_counter = 0;
    throw_limit = 2;

    EXPECT_THROW(my::forward_list<ThrowOnCopy> fl2(fl1), std::runtime_error);

    // fl1 must remain unchanged
    EXPECT_EQ(fl1.size(), 3u);
    EXPECT_EQ(fl1.front().value, 3);
}

TEST(ForwardListTests, ExceptionSafetyInsertAfterCount) {
    my::forward_list<ThrowOnCopy> fl;
    fl.emplace_front(20);
    fl.emplace_front(10);

    ThrowOnCopy val(42);
    throw_counter = 0;
    throw_limit = 3;

    EXPECT_THROW(fl.insert_after(fl.begin(), 10, val), std::runtime_error);

    // Original front element must still be 10 (insert is after begin)
    EXPECT_FALSE(fl.empty());
    EXPECT_EQ(fl.front().value, 10);
}

// ======================= Iterators ======================

TEST(ForwardListTests, IteratorBasic) {
    my::forward_list<int> fl = { 1, 2, 3 };
    auto it = fl.begin();
    EXPECT_EQ(*it, 1);
    ++it;
    EXPECT_EQ(*it, 2);
}

TEST(ForwardListTests, IteratorCopyMove) {
    my::forward_list<int> fl = { 10, 20 };
    auto it1 = fl.begin();
    auto it2(it1);
    EXPECT_EQ(*it2, 10);
    auto it3(std::move(it1));
    EXPECT_EQ(*it3, 10);
}

TEST(ForwardListTests, MixedIteratorComparison) {
    my::forward_list<int> fl = { 1, 2, 3 };
    my::forward_list<int>::iterator it = fl.begin();
    my::forward_list<int>::const_iterator cit = it;
    EXPECT_TRUE(it == cit);
    EXPECT_TRUE(cit == it);
    EXPECT_FALSE(it != cit);
}

TEST(ForwardListTests, IteratorArrow) {
    my::forward_list<std::pair<int, int>> fl = { {1, 2}, {3, 4} };
    auto it = fl.begin();
    EXPECT_EQ(it->first, 1);
    EXPECT_EQ(it->second, 2);
}

TEST(ForwardListTests, BeginEndBeforeBegin) {
    my::forward_list<int> fl = { 1, 2, 3 };
    auto it = fl.begin();
    EXPECT_EQ(*it, 1);
    auto bb = fl.before_begin();
    auto it2 = bb;
    ++it2;
    EXPECT_EQ(it2, fl.begin());

    const auto& cfl = fl;
    EXPECT_EQ(*cfl.begin(), 1);
    EXPECT_EQ(*cfl.cbegin(), 1);
    EXPECT_EQ(cfl.cbefore_begin(), cfl.before_begin());
}

TEST(ForwardListTests, IteratorTraversal) {
    my::forward_list<int> fl = { 1, 2, 3, 4, 5 };
    std::vector<int> result;
    for (auto it = fl.begin(); it != fl.end(); ++it) {
        result.push_back(*it);
    }
    EXPECT_EQ(result, (std::vector<int>{1, 2, 3, 4, 5}));
}

TEST(ForwardListTests, RangeForLoop) {
    my::forward_list<int> fl = { 4, 5, 6 };
    int sum = 0;
    for (int x : fl) sum += x;
    EXPECT_EQ(sum, 15);
}

TEST(ForwardListTests, Reverse) {
    my::forward_list<int> fl = { 1, 2, 3 };
    my::forward_list<int> expected = {3, 2, 1};
    fl.reverse();
    EXPECT_EQ(fl, expected);
}
