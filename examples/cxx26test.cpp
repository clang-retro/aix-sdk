// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2026 clang-retro contributors
//
// A test of C++26 and of libc++, libc++abi and libunwind in the sysroot.
// Build it with -std=c++26 (or -std=c++2c). It writes one line for each
// check that fails, with "FAIL" in it, then a line with the count of the
// checks and of the failures. The exit status is 0 if all checks pass.
//
// It checks: exceptions (throw and catch through frames, rethrow,
// std::exception_ptr, nested exceptions, destructors during unwinding),
// RTTI, coroutines, ranges, std::format and std::print, iostreams,
// containers, std::expected, std::mdspan, saturating arithmetic,
// std::function_ref, static constructors and destructors, and these C++26
// language features: pack indexing, placeholder variables, delete with a
// reason, and structured binding declarations as a condition.
//
// Where the library has them, it also checks threads (std::jthread,
// mutexes, condition variables, futures, atomic waits, latches, barriers,
// thread_local), <filesystem> (in a directory that it makes in the
// current directory and removes), std::random_device, the clocks, the time
// zone database (build with -fexperimental-library; set TZDIR to the
// directory of tzdata.zi) and the "C.UTF-8" locale. It writes "cxx26test:
// threads off" and similar lines for the parts that the library or the
// system does not have.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <coroutine>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <expected>
#include <fstream>
#include <flat_map>
#include <format>
#include <functional>
#include <iostream>
#include <locale>
#include <map>
#include <mdspan>
#include <memory>
#include <numeric>
#include <optional>
#include <print>
#include <random>
#include <ranges>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <typeinfo>
#include <utility>
#include <variant>
#include <vector>

#if __has_include(<filesystem>)
#  include <filesystem>
#endif
#if defined(__cpp_lib_jthread)
#  include <barrier>
#  include <condition_variable>
#  include <future>
#  include <latch>
#  include <mutex>
#  include <stop_token>
#  include <thread>
#endif

namespace {

int checks = 0;
int failures = 0;

/// Records the result of one check. Writes a line with "FAIL" in it if
/// the check failed.
void check(bool ok, std::string_view what) {
  ++checks;
  if (!ok) {
    ++failures;
    std::printf("FAIL %.*s\n", static_cast<int>(what.size()), what.data());
  }
}

// ---- Static constructors and destructors -------------------------------

int static_value = 0;

/// Sets static_value when the static constructors run, and writes a line
/// when the static destructors run.
struct StaticObject {
  /// Sets static_value, which main reads to check that this ran.
  StaticObject() { static_value = 1234; }
  /// Writes the line that the test scripts look for.
  ~StaticObject() { std::puts("cxx26test: static destructor ran"); }
};
StaticObject static_object;

// ---- Exceptions ----------------------------------------------------------

int destroyed = 0;

/// Counts its destructions, to check that unwinding destroys locals.
struct Guard {
  /// Adds one to the count of destroyed guards.
  ~Guard() { ++destroyed; }
};

/// The exception type of the test, derived from std::runtime_error.
struct TestError : std::runtime_error {
  int code;
  /// Makes an error with a message and a code.
  TestError(const char *msg, int c) : std::runtime_error(msg), code(c) {}
};

/// Throws a TestError from some frames down, with a Guard in each frame.
[[gnu::noinline]] void thrower(int depth) {
  Guard g;
  if (depth == 0)
    throw TestError("deep", 42);
  thrower(depth - 1);
}

/// Checks throw, catch, rethrow, std::exception_ptr and nested exceptions.
void test_exceptions() {
  destroyed = 0;
  try {
    thrower(5);
    check(false, "exception not thrown");
  } catch (const TestError &e) {
    check(e.code == 42, "TestError::code");
    check(std::string_view(e.what()) == "deep", "TestError::what");
  }
  check(destroyed == 6, "destructors during unwinding");

  // Catch by a base class, then rethrow.
  try {
    try {
      throw std::out_of_range("range");
    } catch (const std::logic_error &) {
      throw;
    }
  } catch (const std::exception &e) {
    check(std::string_view(e.what()) == "range", "rethrow");
  }

  // A thrown int and catch (...).
  bool caught = false;
  try {
    throw 7;
  } catch (...) {
    caught = true;
  }
  check(caught, "catch (...)");

  // std::exception_ptr.
  std::exception_ptr p;
  try {
    throw TestError("saved", 9);
  } catch (...) {
    p = std::current_exception();
  }
  check(p != nullptr, "std::current_exception");
  try {
    std::rethrow_exception(p);
  } catch (const TestError &e) {
    check(e.code == 9, "std::rethrow_exception");
  }

  // Nested exceptions.
  try {
    try {
      throw std::runtime_error("inner");
    } catch (...) {
      std::throw_with_nested(std::logic_error("outer"));
    }
  } catch (const std::logic_error &e) {
    check(std::string_view(e.what()) == "outer", "nested: outer");
    try {
      std::rethrow_if_nested(e);
      check(false, "nested: no inner");
    } catch (const std::runtime_error &inner) {
      check(std::string_view(inner.what()) == "inner", "nested: inner");
    }
  }

  // Library exceptions.
  try {
    std::vector<int> v(3);
    (void)v.at(10);
    check(false, "vector::at did not throw");
  } catch (const std::out_of_range &) {
    check(true, "vector::at");
  }
  try {
    (void)std::stoi("not a number");
    check(false, "stoi did not throw");
  } catch (const std::invalid_argument &) {
    check(true, "stoi");
  }
  try {
    std::variant<int, std::string> var = 1;
    (void)std::get<std::string>(var);
    check(false, "bad_variant_access not thrown");
  } catch (const std::bad_variant_access &) {
    check(true, "bad_variant_access");
  }
}

// ---- RTTI ----------------------------------------------------------------

/// A base class with a virtual function, for dynamic_cast and typeid.
struct Shape {
  virtual ~Shape() = default;
  /// Returns the area of the shape.
  virtual int area() const = 0;
};
/// A square, derived from Shape.
struct Square : Shape {
  int side;
  /// Makes a square with the given side.
  explicit Square(int s) : side(s) {}
  /// Returns side * side.
  int area() const override { return side * side; }
};
/// A rectangle, derived from Shape.
struct Rect : Shape {
  int w, h;
  /// Makes a rectangle with the given width and height.
  Rect(int a, int b) : w(a), h(b) {}
  /// Returns w * h.
  int area() const override { return w * h; }
};

/// Checks dynamic_cast, typeid and std::bad_cast.
void test_rtti() {
  std::vector<std::unique_ptr<Shape>> shapes;
  shapes.push_back(std::make_unique<Square>(3));
  shapes.push_back(std::make_unique<Rect>(2, 5));
  int squares = 0, total = 0;
  for (const auto &s : shapes) {
    total += s->area();
    if (dynamic_cast<Square *>(s.get()))
      ++squares;
  }
  check(squares == 1 && total == 19, "dynamic_cast");
  const Shape &second = *shapes[1];
  check(typeid(second) == typeid(Rect), "typeid");
  try {
    Shape &s = *shapes[0];
    (void)dynamic_cast<Rect &>(s);
    check(false, "bad_cast not thrown");
  } catch (const std::bad_cast &) {
    check(true, "bad_cast");
  }
}

// ---- Coroutines ----------------------------------------------------------

/// A small generator of values of type T, made with C++20 coroutines.
template <class T> struct Generator {
  /// The promise type of the coroutine.
  struct promise_type {
    T value{};
    std::exception_ptr error;
    /// Returns the Generator of this coroutine.
    Generator get_return_object() {
      return Generator{std::coroutine_handle<promise_type>::from_promise(*this)};
    }
    /// Stops the coroutine before its first statement.
    std::suspend_always initial_suspend() noexcept { return {}; }
    /// Stops the coroutine at its end, so that the Generator destroys it.
    std::suspend_always final_suspend() noexcept { return {}; }
    /// Keeps the value of a co_yield and stops the coroutine.
    std::suspend_always yield_value(T v) {
      value = v;
      return {};
    }
    /// Does nothing at the end of the coroutine.
    void return_void() {}
    /// Keeps an exception from the coroutine, for next() to rethrow.
    void unhandled_exception() { error = std::current_exception(); }
  };

  std::coroutine_handle<promise_type> handle;

  /// Takes the coroutine handle.
  explicit Generator(std::coroutine_handle<promise_type> h) : handle(h) {}
  Generator(const Generator &) = delete("a coroutine has one owner");
  /// Moves the coroutine from another Generator.
  Generator(Generator &&o) noexcept : handle(std::exchange(o.handle, {})) {}
  /// Destroys the coroutine.
  ~Generator() {
    if (handle)
      handle.destroy();
  }

  /// Runs the coroutine to its next co_yield. Returns the value, or
  /// nothing at the end. Rethrows an exception from the coroutine.
  std::optional<T> next() {
    handle.resume();
    if (handle.promise().error)
      std::rethrow_exception(handle.promise().error);
    if (handle.done())
      return std::nullopt;
    return handle.promise().value;
  }
};

/// Yields the Fibonacci numbers below limit.
Generator<long> fibonacci(long limit) {
  long a = 0, b = 1;
  while (a < limit) {
    co_yield a;
    a = std::exchange(b, a + b);
  }
}

/// Yields two values, then throws.
Generator<int> failing() {
  co_yield 1;
  co_yield 2;
  throw TestError("in coroutine", 3);
}

/// Checks coroutines, and exceptions thrown out of them.
void test_coroutines() {
  auto gen = fibonacci(100);
  std::vector<long> fib;
  while (auto v = gen.next())
    fib.push_back(*v);
  check(fib.size() == 12 && fib.back() == 89, "coroutine generator");

  auto bad = failing();
  int got = 0;
  try {
    while (auto v = bad.next())
      got += *v;
    check(false, "coroutine exception not thrown");
  } catch (const TestError &e) {
    check(got == 3 && e.code == 3, "coroutine exception");
  }
}

// ---- Ranges, format and print --------------------------------------------

/// Checks the ranges library, with views from C++20, C++23 and C++26.
void test_ranges() {
  std::vector<int> v{5, 3, 8, 1, 9, 2};
  auto evens = v | std::views::filter([](int x) { return x % 2 == 0; }) |
               std::views::transform([](int x) { return x * 10; }) |
               std::ranges::to<std::vector>();
  check(evens == std::vector<int>{80, 20}, "filter, transform, to");

  std::ranges::sort(v);
  check(std::ranges::is_sorted(v) && v.front() == 1, "ranges::sort");

  std::vector<std::string> names{"a", "b", "c"};
  std::string joined;
  for (auto [i, n] : std::views::enumerate(names))
    joined += std::format("{}{}", i, n);
  check(joined == "0a1b2c", "views::enumerate");

  int sum = 0;
  for (auto [x, s] : std::views::zip(std::views::iota(1, 4), names))
    sum += x * static_cast<int>(s.size());
  check(sum == 6, "views::zip");

  std::vector<int> a{1, 2}, b{3, 4, 5};
  auto cat = std::views::concat(a, b) | std::ranges::to<std::vector>();
  check(cat == std::vector<int>{1, 2, 3, 4, 5}, "views::concat (C++26)");

  auto strided = std::views::iota(0, 10) | std::views::stride(3) |
                 std::ranges::to<std::vector>();
  check(strided == std::vector<int>{0, 3, 6, 9}, "views::stride");

  auto idx = std::views::indices(4) | std::ranges::to<std::vector>();
  check(idx == std::vector<int>{0, 1, 2, 3}, "views::indices (C++26)");

  check(std::ranges::fold_left(std::views::iota(1, 11), 0, std::plus{}) == 55,
        "ranges::fold_left");
}

/// Checks std::format, std::print and iostreams.
void test_format() {
  check(std::format("{:>6}|{:<4}|{:^5}", 42, "ab", 'x') == "    42|ab  |  x  ",
        "format: alignment");
  check(std::format("{:#x} {:08.3f} {:+}", 255, 3.14159, 7) == "0xff 0003.142 +7",
        "format: numbers");
  check(std::format("{}", std::vector<int>{1, 2, 3}) == "[1, 2, 3]",
        "format: ranges");
  check(std::format("{}", std::pair{1, "x"}) == "(1, \"x\")",
        "format: tuples");
  std::map<std::string, int> m{{"one", 1}, {"two", 2}};
  check(std::format("{}", m) == "{\"one\": 1, \"two\": 2}", "format: maps");

  std::ostringstream os;
  os << "iostream " << 12 << ' ' << 2.5 << std::hex << ' ' << 255;
  check(os.str() == "iostream 12 2.5 ff", "ostringstream");
  std::istringstream is("17 2.25 word");
  int i = 0;
  double d = 0;
  std::string w;
  is >> i >> d >> w;
  check(i == 17 && d == 2.25 && w == "word", "istringstream");

  std::println("cxx26test: std::println works, {} = {:.2f}", "pi", 3.14159);
  std::cout << "cxx26test: std::cout works" << std::endl;
}

// ---- Other library parts -------------------------------------------------

/// Divides a by b, or returns an error.
std::expected<int, std::string> divide(int a, int b) {
  if (b == 0)
    return std::unexpected("divide by zero");
  return a / b;
}

/// Returns the sum of the values of a function_ref for 1 to 4.
int sum_of(std::function_ref<int(int)> f) {
  int s = 0;
  for (int i = 1; i <= 4; ++i)
    s += f(i);
  return s;
}

/// Checks std::expected, std::mdspan, std::flat_map, saturating
/// arithmetic, std::function_ref and constexpr containers.
void test_library() {
  auto ok = divide(10, 2);
  auto bad = divide(1, 0);
  check(ok && *ok == 5 && !bad && bad.error() == "divide by zero",
        "std::expected");
  check(divide(9, 3).transform([](int x) { return x * 2; }).value_or(0) == 6,
        "expected::transform");

  std::vector<int> data(12);
  std::iota(data.begin(), data.end(), 0);
  std::mdspan grid(data.data(), 3, 4);
  check(grid[2, 1] == 9 && grid.extent(1) == 4, "std::mdspan");

  std::flat_map<std::string, int> fm;
  fm["b"] = 2;
  fm["a"] = 1;
  check(fm.begin()->first == "a" && fm.size() == 2, "std::flat_map");

  check(std::saturating_add<signed char>(100, 100) == 127 &&
            std::saturating_sub<unsigned>(1, 2) == 0,
        "saturating arithmetic (C++26)");

  int factor = 3;
  check(sum_of([&](int x) { return x * factor; }) == 30,
        "std::function_ref (C++26)");

  constexpr int cv = [] {
    std::vector<int> v{3, 1, 2};
    std::ranges::sort(v);
    return v[0] * 100 + v[2];
  }();
  static_assert(cv == 103);
  check(cv == 103, "constexpr std::vector");

  std::string s = "Hello";
  s += ", clang-retro";
  check(s.starts_with("Hello") && s.contains("retro"), "std::string");
}

// ---- C++26 language features ---------------------------------------------

/// Returns the last argument of a pack, with pack indexing.
template <class... Ts> constexpr auto last(Ts... xs) { return xs...[sizeof...(Ts) - 1]; }

/// Returns a pair of a quotient and a remainder.
std::pair<int, int> divmod(int a, int b) { return {a / b, a % b}; }

/// A thread_local object with a constructor and a destructor. All
/// targets have it, also the ones without threads.
thread_local std::string tl_text = "main";

/// Checks pack indexing, placeholder variables, structured bindings as a
/// condition and a thread_local object.
void test_language() {
  static_assert(last(1, 'x', 3.5) == 3.5);
  check(last(1, 2, 3) == 3, "pack indexing");

  auto [q, _] = divmod(17, 5);
  auto [_, r] = divmod(17, 5);
  check(q == 3 && r == 2, "placeholder variables");

  if (auto [quot, rem] = divmod(20, 4); quot == 5 && rem == 0)
    check(true, "structured binding with init");
  else
    check(false, "structured binding with init");

  tl_text += "+1";
  check(tl_text == "main+1", "thread_local in the main thread");
}

// ---- Threads ---------------------------------------------------------------

#if defined(__cpp_lib_jthread)
int tls_destroyed = 0;

/// A thread_local object that counts its destructions.
struct PerThread {
  int value = 0;
  /// Adds one to the count of destroyed objects.
  ~PerThread() { ++tls_destroyed; }
};
thread_local PerThread per_thread;

/// Checks std::jthread, std::mutex, std::condition_variable, futures,
/// atomic waits, std::latch, std::barrier, std::stop_token and
/// thread_local.
void test_threads() {
  std::mutex m;
  int counter = 0;
  {
    std::vector<std::jthread> workers;
    for (int i = 0; i < 4; ++i)
      workers.emplace_back([&] {
        for (int j = 0; j < 100; ++j) {
          std::lock_guard lock(m);
          ++counter;
          std::this_thread::yield();
        }
      });
  }
  check(counter == 400, "std::jthread and std::mutex");

  std::condition_variable cv;
  bool ready = false;
  int got = 0;
  std::jthread consumer([&] {
    std::unique_lock lock(m);
    cv.wait(lock, [&] { return ready; });
    got = 42;
  });
  {
    std::lock_guard lock(m);
    ready = true;
  }
  cv.notify_one();
  consumer.join();
  check(got == 42, "std::condition_variable");

  auto fut = std::async(std::launch::async, [] { return 6 * 7; });
  check(fut.get() == 42, "std::async and std::future");
  std::promise<int> prom;
  auto pf = prom.get_future();
  std::jthread setter([&] { prom.set_value(7); });
  check(pf.get() == 7, "std::promise");
  auto bad = std::async(std::launch::async, []() -> int { throw TestError("in thread", 5); });
  try {
    (void)bad.get();
    check(false, "exception from a thread not thrown");
  } catch (const TestError &e) {
    check(e.code == 5, "exception from a thread");
  }

  std::atomic<int> flag{0};
  std::jthread waker([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    flag.store(1);
    flag.notify_all();
  });
  flag.wait(0);
  check(flag.load() == 1, "atomic wait and notify");

  std::latch done(3);
  std::barrier sync(3);
  std::atomic<int> phases{0};
  {
    std::vector<std::jthread> group;
    for (int i = 0; i < 3; ++i)
      group.emplace_back([&] {
        sync.arrive_and_wait();
        ++phases;
        done.count_down();
      });
    done.wait();
  }
  check(phases.load() == 3, "std::latch and std::barrier");

  std::jthread stoppable([](std::stop_token st) {
    while (!st.stop_requested())
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
  });
  stoppable.request_stop();
  stoppable.join();
  check(true, "std::stop_token");

  tls_destroyed = 0;
  per_thread.value = 1;
  std::jthread t([] { per_thread.value = 2; });
  t.join();
  check(per_thread.value == 1 && tls_destroyed == 1, "thread_local");
}
#else
/// Writes that the library has no threads.
void test_threads() { std::puts("cxx26test: threads off"); }
#endif

// ---- Files, random numbers and clocks -----------------------------------

/// Checks <filesystem>, std::random_device and the clocks.
void test_system() {
#if defined(__cpp_lib_filesystem)
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path dir = "cxx26test.dir";
  fs::remove_all(dir, ec);
  check(fs::create_directory(dir), "filesystem: create_directory");
  {
    std::ofstream out(dir / "a.txt");
    out << "twelve bytes";
  }
  check(fs::file_size(dir / "a.txt") == 12, "filesystem: file_size");
  fs::rename(dir / "a.txt", dir / "b.txt");
  fs::create_directory(dir / "sub");
  std::ifstream in(dir / "b.txt");
  std::string word;
  in >> word;
  check(word == "twelve", "ifstream");
  in.close();
  // Calls that a system layer may not have fail with ENOSYS, and calls that
  // an emulator does not have can fail with EOPNOTSUPP (qemu-solaris has no
  // F_FREESP): the check then accepts these errors and says so.
  auto maybe = [](const char *what, auto &&op) {
    try {
      check(op(), what);
    } catch (const fs::filesystem_error &e) {
      check(e.code() == std::errc::function_not_supported ||
                e.code() == std::errc::operation_not_supported,
            what);
      std::printf("cxx26test: %s off\n", what);
    }
  };
  maybe("filesystem: symlink", [&] {
    fs::create_symlink("b.txt", dir / "l.txt");
    bool ok = fs::is_symlink(fs::symlink_status(dir / "l.txt")) &&
              fs::read_symlink(dir / "l.txt") == "b.txt" && fs::file_size(dir / "l.txt") == 12;
    fs::remove(dir / "l.txt");
    return ok;
  });
  maybe("filesystem: resize_file", [&] {
    fs::resize_file(dir / "b.txt", 6);
    return fs::file_size(dir / "b.txt") == 6;
  });
  maybe("filesystem: current_path", [&] {
    return fs::current_path().is_absolute() &&
           fs::canonical(dir / "b.txt") == fs::canonical(fs::current_path()) / dir / "b.txt";
  });
  maybe("filesystem: space", [&] { return fs::space(dir).capacity > 0; });
  maybe("filesystem: permissions", [&] {
    fs::permissions(dir / "b.txt", fs::perms::owner_read | fs::perms::owner_write);
    return (fs::status(dir / "b.txt").permissions() & fs::perms::owner_exec) == fs::perms::none;
  });
  // Some system layers (SCO and AIX) cannot read directories: their
  // opendir fails with ENOSYS.
  bool listing = true;
  try {
    int entries = 0;
    for (const auto &e : fs::directory_iterator(dir))
      entries += e.path().filename() == "b.txt" || e.is_directory();
    check(entries == 2, "filesystem: directory_iterator");
  } catch (const fs::filesystem_error &e) {
    listing = false;
    check(e.code() == std::errc::function_not_supported, "filesystem: directory_iterator");
    std::puts("cxx26test: directory listing off");
  }
  if (listing) {
    check(fs::remove_all(dir) == 3 && !fs::exists(dir), "filesystem: remove_all");
  } else {
    check(fs::remove(dir / "b.txt") && fs::remove(dir / "sub") && fs::remove(dir) &&
              !fs::exists(dir),
          "filesystem: remove");
  }
  try {
    (void)fs::file_size(dir / "missing");
    check(false, "filesystem_error not thrown");
  } catch (const fs::filesystem_error &) {
    check(true, "filesystem_error");
  }
#else
  std::puts("cxx26test: filesystem off");
#endif

#if defined(_LIBCPP_HAS_RANDOM_DEVICE) && _LIBCPP_HAS_RANDOM_DEVICE
  std::random_device rd;
  unsigned a = rd(), b = rd(), c = rd();
  check(a != b || b != c, "std::random_device");
#else
  std::puts("cxx26test: random_device off");
#endif
  std::mt19937 gen(42);
  std::uniform_int_distribution<int> dist(1, 6);
  int roll = dist(gen);
  check(roll >= 1 && roll <= 6, "std::mt19937");

  auto t0 = std::chrono::steady_clock::now();
  auto t1 = std::chrono::steady_clock::now();
  check(t1 >= t0, "steady_clock");
  auto year = std::chrono::year_month_day(
      std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now())).year();
  check(year >= std::chrono::year(2020), "system_clock");
  check(std::format("{:%F}", std::chrono::sys_days(std::chrono::year(2026) / 12 / 20)) ==
            "2026-12-20",
        "chrono format");
}

/// Checks the time zone database (tzdata.zi in $TZDIR, with
/// -fexperimental-library) and the UTF-8 locale.
void test_zones_and_locales() {
#if defined(_LIBCPP_HAS_EXPERIMENTAL_TZDB) && _LIBCPP_HAS_EXPERIMENTAL_TZDB && \
    _LIBCPP_HAS_TIME_ZONE_DATABASE
  using namespace std::chrono;
  try {
    const tzdb &db = get_tzdb();
    check(!db.version.empty(), "time zone database");
    auto noon_utc = sys_days(year(2026) / 7 / 1) + hours(16);
    check(std::format("{:%F %H:%M}", locate_zone("America/New_York")->to_local(noon_utc)) ==
              "2026-07-01 12:00",
          "time zone: New York in summer");
    zoned_time paris("Europe/Paris", sys_days(year(2026) / 1 / 1));
    check(std::format("{:%H %Z}", paris) == "01 CET", "zoned_time");
  } catch (const std::runtime_error &e) {
    check(false, "time zone database");
    std::printf("cxx26test: %s\n", e.what());
  }
#else
  std::puts("cxx26test: time zones off");
#endif
  try {
    std::locale utf8("C.UTF-8");
    using cvt_t = std::codecvt<wchar_t, char, std::mbstate_t>;
    const cvt_t &cvt = std::use_facet<cvt_t>(utf8);
    std::mbstate_t state{};
    const char in[] = "\xc3\xa9t\xc3\xa9"; // "ete" with two accents
    const char *in_next = nullptr;
    wchar_t out[8];
    wchar_t *out_next = nullptr;
    auto r = cvt.in(state, in, in + 5, in_next, out, out + 8, out_next);
    check(r == std::codecvt_base::ok && out_next - out == 3 && out[0] == wchar_t(0xe9),
          "locale C.UTF-8");
  } catch (const std::runtime_error &) {
    check(false, "locale C.UTF-8");
  }
}

} // namespace

/// Runs all of the checks and writes the result.
int main() {
  check(static_value == 1234, "static constructor");
  test_exceptions();
  test_rtti();
  test_coroutines();
  test_ranges();
  test_format();
  test_library();
  test_language();
  test_threads();
  test_system();
  test_zones_and_locales();
  std::printf("cxx26test: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
