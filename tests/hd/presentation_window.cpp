#include "presentation_window.hpp"
#include <cassert>
#include <cstdio>

int main() {
    render::PresentationWindow w;
    for (unsigned i=0;i<7;++i) assert(!w.accept(11,9));
    assert(w.accept(11,9));
    // Unequal halves with the same total cost should still fit.
    for (unsigned i=0;i<256;++i) assert(w.accept(12,i%2 ? 11:15));
    assert(!w.accept(12,18));
    for (unsigned i=0;i<7;++i) assert(!w.accept(9,9));
    assert(w.accept(9,9));
    assert(!w.accept(20,9));
    for (unsigned i=0;i<7;++i) assert(!w.accept(9,9));
    assert(w.accept(9,9));
    for (unsigned i=0;i<8;++i) w.accept(14,10);
    assert(!w.accept(14,10));
    for (unsigned i=0;i<8;++i) w.accept(10,14);
    assert(!w.accept(10,14));
    assert(!w.accept(0,0));
    for (unsigned i=0;i<7;++i) assert(!w.accept(8,8));
    assert(w.accept(8,8));
    // On average: a dear picture between cheap ones is allowed, a dear average is not.
    render::PresentationWindow a;
    for (unsigned i=0;i<7;++i) { a.accept(12,10); assert(!a.sustains()); }
    a.accept(12,10);
    assert(a.sustains());
    a.accept(22,20);
    assert(a.sustains());
    for (unsigned i=0;i<8;++i) a.accept(16,10);
    assert(!a.sustains());
    for (unsigned i=0;i<8;++i) a.accept(10,16);
    assert(!a.sustains());
    for (unsigned i=0;i<8;++i) a.accept(14,15);
    assert(a.sustains());
    a.accept(0,0);
    assert(!a.sustains());
    std::puts("Display timing window checks passed.");
}
