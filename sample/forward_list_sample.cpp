#include <my/forward_list.h>
#include <iostream>

void add(my::forward_list<int>& list, unsigned long long num) {
    auto prev = list.before_begin();
    auto curr = list.begin();
    unsigned long long digits = num;

    while (curr != list.end() || digits > 0) {
        if (curr != list.end()) {
            digits += *curr;
            *curr = digits % 10;
            prev = curr;
            ++curr;
        }
        else {
            prev = list.insert_after(prev, digits % 10);
        }
        digits /= 10;
    }
}

int main() {
    my::forward_list<int> list = { 7, 2 };

    list.reverse();
    add(list, 51);
    list.reverse();

    for (int digit : list) {
        std::cout << digit;
    }
    std::cout << "\n";
}
