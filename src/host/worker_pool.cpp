#include "host/worker_pool.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <new>
#include <stdexcept>

#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace pipopipo {
namespace {

constexpr int maxJobs = 64;
constexpr int noTask = -1;

struct WorkerState {
    std::atomic<int> task = noTask;
    std::array<char, 1024> error{};
};

// 子プロセスと共有するメモリに置く
struct Shared {
    std::atomic<std::size_t> next = 0;
    std::array<WorkerState, maxJobs> workers;
};
static_assert(std::atomic<std::size_t>::is_always_lock_free && std::atomic<int>::is_always_lock_free);

class SharedMemory {
public:
    SharedMemory() {
        void* memory =
            mmap(nullptr, sizeof(Shared), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
        if (memory == MAP_FAILED)
            throw std::runtime_error("プロセス間で共有するメモリを確保できません");
        shared = new (memory) Shared;
    }
    ~SharedMemory() { munmap(shared, sizeof(Shared)); }
    SharedMemory(const SharedMemory&) = delete;
    SharedMemory& operator=(const SharedMemory&) = delete;

    Shared& operator*() const { return *shared; }
    Shared* operator->() const { return shared; }

private:
    Shared* shared;
};

[[noreturn]] void runWorker(Shared& shared, WorkerState& state, std::size_t taskCount, pid_t parent,
                            const std::function<void(const NextTask&)>& worker) {
    // 親だけが止められたときに、子が残らないようにする
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    if (getppid() != parent)
        std::_Exit(EXIT_FAILURE);
    int status = EXIT_SUCCESS;
    try {
        worker([&]() -> std::optional<std::size_t> {
            const auto task = shared.next.fetch_add(1);
            if (task >= taskCount) {
                state.task = noTask;
                return std::nullopt;
            }
            state.task = static_cast<int>(task);
            return task;
        });
    } catch (const std::exception& error) {
        std::strncpy(state.error.data(), error.what(), state.error.size() - 1);
        status = EXIT_FAILURE;
    }
    std::fflush(nullptr);
    // 親から写した静的なオブジェクトを、子で片付けない
    std::_Exit(status);
}

std::string describeFailure(const WorkerState& state, int status, const std::vector<std::string>& names) {
    const int task = state.task;
    std::string message = task == noTask ? "" : names[static_cast<std::size_t>(task)] + ": ";
    if (WIFSIGNALED(status))
        return message + "書き出しのプロセスが異常終了しました (シグナル " +
               std::to_string(WTERMSIG(status)) + ")";
    if (state.error[0] == '\0')
        return message + "書き出しのプロセスが途中で終了しました";
    return message + state.error.data();
}

} // namespace

void runInProcesses(const std::vector<std::string>& names, int jobs,
                    const std::function<void(const NextTask&)>& worker) {
    const auto count = std::min(
        {static_cast<std::size_t>(std::max(1, jobs)), names.size(), static_cast<std::size_t>(maxJobs)});
    const SharedMemory shared;
    const auto parent = getpid();
    // 書きかけの出力が、子でも重ねて書かれないようにする
    std::fflush(nullptr);

    std::vector<pid_t> children(count, 0);
    std::string failure;
    const auto stopAll = [&] {
        for (const auto child : children)
            if (child > 0)
                kill(child, SIGTERM);
    };
    std::size_t running = 0;
    for (std::size_t i = 0; i < count && failure.empty(); ++i) {
        const auto child = fork();
        if (child == 0)
            runWorker(*shared, shared->workers[i], names.size(), parent, worker);
        if (child < 0) {
            failure = "プロセスを作れません";
            stopAll();
            break;
        }
        children[i] = child;
        ++running;
    }
    while (running > 0) {
        int status = 0;
        const auto child = waitpid(-1, &status, 0);
        if (child < 0) {
            if (errno == EINTR)
                continue;
            throw std::runtime_error("書き出しのプロセスを待てません");
        }
        const auto found = std::find(children.begin(), children.end(), child);
        if (found == children.end())
            continue;
        const auto index = static_cast<std::size_t>(found - children.begin());
        *found = 0;
        --running;
        // 最初の失敗だけを伝える。残りはこちらが止めたもの
        if (failure.empty() && status != 0) {
            failure = describeFailure(shared->workers[index], status, names);
            stopAll();
        }
    }
    if (!failure.empty())
        throw std::runtime_error(failure);
}

} // namespace pipopipo
