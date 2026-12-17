// No exception anywhere: one thread gives a number to another
#include <future>
#include <iostream>
#include <thread>
int main() {
	std::promise<int> p;
	std::future<int> f = p.get_future();
	std::thread t([&p] { p.set_value(42); });
	std::cout << f.get() << "\n";
	t.join();
	std::packaged_task<int()> task([] { return 73; });
	auto result = task.get_future();
	task();
	std::cout << result.get() << "\n";
}
