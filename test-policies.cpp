#define main vmtrace_main
#include "main.cpp"
#undef main
#include <cassert>
int main() {
    FIFO fifo(3); LRU lru(3); Clock clock(3); LFU lfu(3);
    int expected[] = {9, 10, 9, 10};
    Policy* policies[] = {&fifo, &lru, &clock, &lfu};
    Page seq[] = {1,2,3,4,1,2,5,1,2,3,4,5};
    for (int i=0;i<4;++i) {
        int faults=0;
        for (Page p:seq) faults += policies[i]->access(p);
        cout << faults << '\n';
        assert(faults == expected[i]);
    }
}
