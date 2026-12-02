#include <iostream>
#include <iomanip>
#include <vector>
#include <memory>
#include <string>
#include <algorithm>
#include <cstdint>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/user.h>
#include <sys/wait.h>
using namespace std;
using Page = uint64_t;

// access() returns true on a page fault.
class Policy {
protected:
    size_t capacity;
public:
    explicit Policy(size_t n): capacity(n) {}
    virtual bool access(Page p) = 0;
    virtual ~Policy() = default;
};
class FIFO : public Policy {
    vector<Page> pages;
public:
    using Policy::Policy;
    bool access(Page p) override {
        if (find(pages.begin(), pages.end(), p) != pages.end()) return false;
        if (pages.size() == capacity) pages.erase(pages.begin());
        pages.push_back(p);
        return true;
    }
};
class LRU : public Policy {
    vector<Page> pages;
public:
    using Policy::Policy;
    bool access(Page p) override {
        auto it = find(pages.begin(), pages.end(), p);
        bool fault = it == pages.end();
        if (!fault) pages.erase(it);
        else if (pages.size() == capacity) pages.erase(pages.begin());
        pages.push_back(p);
        return fault;
    }
};
class Clock : public Policy {
    struct Frame { Page page; bool referenced; };
    vector<Frame> frames;
    size_t hand = 0;
public:
    using Policy::Policy;
    bool access(Page p) override {
        for (auto &f : frames) {
            if (f.page == p) { f.referenced = true; return false; }
        }
        if (frames.size() < capacity) {
            frames.push_back({p, true});
            return true;
        }
        while (frames[hand].referenced) {
            frames[hand].referenced = false;
            hand = (hand + 1) % capacity;
        }
        frames[hand] = {p, true};
        hand = (hand + 1) % capacity;
        return true;
    }
};
class LFU : public Policy {
    struct Frame { Page page; uint64_t count; };
    vector<Frame> frames;
public:
    using Policy::Policy;
    bool access(Page p) override {
        for (auto &f : frames) {
            if (f.page == p) { ++f.count; return false; }
        }
        // Ties are resolved in FIFO order; counts reset on reload.
        if (frames.size() == capacity) {
            auto victim = min_element(frames.begin(), frames.end(),
                [](const Frame &a, const Frame &b) { return a.count < b.count; });
            frames.erase(victim);
        }
        frames.push_back({p, 1});
        return true;
    }
};

int usage(const char *name) {
    cerr << "Usage: " << name << " [-p fifo|lru|clock|lfu] [-n N] [-v|-q] command [args...]\n";
    return 1;
}
pid_t waitChild(pid_t pid, int &status) {
    pid_t result;
    do { result = waitpid(pid, &status, 0); } while (result == -1 && errno == EINTR);
    return result;
}
int main(int argc, char *argv[]) {
    string policy = "fifo";
    size_t capacity = 10;
    bool verbose = false, quiet = false;
    int i = 1;
    for (; i < argc; ++i) {
        string arg = argv[i];
        if (arg == "--") { ++i; break; }
        if (arg == "-p") {
            if (++i == argc) return usage(argv[0]);
            policy = argv[i];
        } else if (arg == "-n") {
            if (++i == argc) return usage(argv[0]);
            string value = argv[i];
            if (value.empty() || value.find_first_not_of("0123456789") != string::npos) return usage(argv[0]);
            char *end;
            errno = 0;
            unsigned long n = strtoul(argv[i], &end, 10);
            if (errno || *end || n == 0 || n > INT_MAX) return usage(argv[0]);
            capacity = n;
        } else if (arg == "-v") verbose = true;
        else if (arg == "-q") quiet = true;
        else if (!arg.empty() && arg[0] == '-') return usage(argv[0]);
        else break;
    }
    if (i == argc) return usage(argv[0]);
    unique_ptr<Policy> sim;
    if (policy == "fifo") sim.reset(new FIFO(capacity));
    else if (policy == "lru") sim.reset(new LRU(capacity));
    else if (policy == "clock") sim.reset(new Clock(capacity));
    else if (policy == "lfu") sim.reset(new LFU(capacity));
    else return usage(argv[0]);
    long pageSize = sysconf(_SC_PAGESIZE);
    if (pageSize <= 0) { perror("sysconf"); return 1; }
    pid_t child = fork();
    if (child < 0) { perror("fork"); return 1; }
    if (child == 0) {
        if (ptrace(PTRACE_TRACEME, 0, nullptr, nullptr) == -1) {
            perror("PTRACE_TRACEME"); _exit(1);
        }
        // Successful exec stops the child before its first instruction.
        execvp(argv[i], &argv[i]);
        perror("execvp"); _exit(127);
    }
    int status;
    if (waitChild(child, status) == -1) { perror("waitpid"); return 1; }
    if (!WIFSTOPPED(status)) return 1;
    auto fail = [&](const char *message) {
        perror(message); kill(child, SIGKILL); waitChild(child, status); return 1;
    };
    if (ptrace(PTRACE_SETOPTIONS, child, nullptr, PTRACE_O_EXITKILL) == -1)
        return fail("PTRACE_SETOPTIONS");
    uint64_t refs = 0, faults = 0;
    Page previous = 0;
    int signal = 0;
    while (WIFSTOPPED(status)) {
        user_regs_struct regs{};
        if (ptrace(PTRACE_GETREGS, child, nullptr, &regs) == -1) return fail("PTRACE_GETREGS");
        Page address = regs.rip;
        Page page = address / static_cast<Page>(pageSize);
        bool changed = refs == 0 || page != previous;
        ++refs;
        bool fault = sim->access(page);
        if (fault) ++faults;
        if (quiet) {
            // The sample output explicitly shows faults in quiet mode.
            if (fault) cout << "Page Fault #" << faults << " at " << hex << page << dec << '\n';
        } else if (verbose || changed) {
            cout << '[' << refs << '/' << faults << "] At: " << hex << address;
            if (changed) cout << " Page: " << page;
            cout << dec << '\n';
        }
        previous = page;
        if (ptrace(PTRACE_SINGLESTEP, child, nullptr, signal) == -1) return fail("PTRACE_SINGLESTEP");
        if (waitChild(child, status) == -1) return fail("waitpid");
        signal = WIFSTOPPED(status) && WSTOPSIG(status) != SIGTRAP ? WSTOPSIG(status) : 0;
    }
    cout << "Page Allocation: " << capacity << ", RefCount: " << refs
         << ", Page Faults: " << faults << " (" << fixed << setprecision(4)
         << (refs ? 100.0 * faults / refs : 0.0) << "%)\n";
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
