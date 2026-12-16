#include <my/stack.h>
#include <my/vector.h>
#include <iostream>

template<typename Container>
void sort_2stack(Container& cont) {
	if (cont.empty()) return;

	my::stack<typename Container::value_type> stack1(cont.begin(), cont.end()), stack2{};
	typename Container::value_type val;

	stack2.push(stack1.top());
	stack1.pop();
	while (!stack1.empty()) {
		val = stack1.top();
		stack1.pop();
		if (val > stack2.top()) {
			while (!stack2.empty()) {
				stack1.push(stack2.top());
				stack2.pop();
			}
		}
		stack2.push(val);
	}

	for (auto it = cont.begin(); it != cont.end(); ++it) {
		*it = stack2.top();
		stack2.pop();
	}
}

int main() {
	my::vector<std::string> vec = { "aa", "aA", "b", "caa", "cba", "cab"};

	for (int i = 0; i < vec.size(); ++i) {
		std::cout << vec[i] << ' ';
	}
	std::cout << '\n';
 
	sort_2stack(vec);

	for (int i = 0; i < vec.size(); ++i) {
		std::cout << vec[i] << ' ';
	}
	std::cout << '\n';
}
