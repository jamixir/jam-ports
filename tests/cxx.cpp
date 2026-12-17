// The C++ library: the output must be the same on a PC and inside the PVM.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <future>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <numeric>
#include <random>
#include <regex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <variant>
#include <vector>

struct Shape {
	virtual ~Shape() { std::cout << "~" << name() << " "; }
	virtual double area() const = 0;
	virtual std::string name() const { return "shape"; }
};
struct Square : Shape {
	double side;
	explicit Square(double s) : side(s) {}
	double area() const override { return side * side; }
	std::string name() const override { return "square"; }
};

static struct Global {
	Global() { std::cout << "global constructor\n"; }
	~Global() { std::cout << "global destructor\n"; }
} global;

static thread_local std::string mine = "untouched";

int main() {
	std::vector<std::unique_ptr<Shape>> shapes;
	for (double side : {1.5, 2.0, 3.25}) shapes.push_back(std::make_unique<Square>(side));
	std::cout << std::fixed << std::setprecision(3)
			  << std::accumulate(shapes.begin(), shapes.end(), 0.0, [](double sum, auto &s) { return sum + s->area(); }) << "\n";
	std::cout << (dynamic_cast<Square *>(shapes[0].get()) ? "a square\n" : "?\n");
	shapes.clear();
	std::cout << "\n";

	std::map<std::string, int> words;
	std::istringstream text("the cat and the dog and the bird");
	for (std::string word; text >> word;) words[word]++;
	for (auto &[word, count] : words) std::cout << word << "=" << count << " ";
	std::cout << "\n" << std::regex_replace("2026-12-16", std::regex("(\\d+)-(\\d+)-(\\d+)"), "$3/$2/$1") << "\n";

	std::mt19937 random(42);
	std::cout << random() << " " << std::stod("2.5e3") << " " << std::to_string(1 << 20) << "\n";
	std::variant<int, std::string> value = "text";
	std::cout << std::visit([](auto &v) { std::ostringstream s; s << v; return s.str(); }, value) << "\n";

	std::mutex lock;
	std::atomic<long> total{0};
	std::vector<std::thread> threads;
	for (int i = 1; i <= 4; i++)
		threads.emplace_back([&, i] {
			mine = "thread " + std::to_string(i);
			std::this_thread::sleep_for(std::chrono::milliseconds(40 * (5 - i)));
			for (int n = 0; n < 1000; n++) total += i;
			std::lock_guard hold(lock);
			std::cout << mine << "\n";
		});
	for (auto &thread : threads) thread.join();
	std::cout << total << " " << mine << "\n";
	std::cout << std::async(std::launch::async, [] { return 6 * 7; }).get() << "\n";

	std::ofstream("cxx.txt") << "line 1\nline 2\n";
	std::ifstream file("cxx.txt");
	for (std::string line; std::getline(file, line);) std::cout << line << "\n";
	std::cout << std::filesystem::file_size("cxx.txt") << " bytes\n";
	std::filesystem::remove("cxx.txt");
	std::cout << std::filesystem::exists("cxx.txt") << "\n";
}
