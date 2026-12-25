// Direct controls on the desktop: a pattern-like object exposes two values, and a generic
// "controller" lists and edits them without knowing the object's type.
//
//   g++ -std=c++17 -I../../include main.cpp -o direct_controls && ./direct_controls

#include <cstdint>
#include <cstdio>
#include "direct_controls.h"

struct Pattern : DirectControlHost {
    int8_t steps = 16;
    int8_t pulses = 4;
    size_t get_direct_control_count() const override;
    const DirectControl* get_direct_control(size_t index) const override;
    const char* get_direct_control_host_label() override { return "Kick"; }
};

struct StepsControl : TypedDirectControl<Pattern, int> {
    using TypedDirectControl::TypedDirectControl;
    int get_value(const Pattern& p) const override { return p.steps; }
    void set_value(Pattern& p, int v) const override { p.steps = (int8_t)v; if (p.pulses > p.steps) p.pulses = p.steps; }
    int minimum_value(const Pattern&) const override { return 1; }
    int maximum_value(const Pattern&) const override { return 32; }
};

struct PulsesControl : TypedDirectControl<Pattern, int> {
    using TypedDirectControl::TypedDirectControl;
    int get_value(const Pattern& p) const override { return p.pulses; }
    void set_value(Pattern& p, int v) const override { p.pulses = (int8_t)v; }
    int minimum_value(const Pattern&) const override { return 0; }
    // the range follows another value: pulses can never exceed steps
    int maximum_value(const Pattern& p) const override { return p.steps; }
    void format_value(const DirectControlHost&, double value, char* buffer, size_t capacity) const override {
        snprintf(buffer, capacity, "%d hits", (int)value);
    }
};

// One static instance of each control is shared by every Pattern.
static const StepsControl  steps_control("steps", "Steps", "Rhythm");
static const PulsesControl pulses_control("pulses", "Pulses", "Rhythm");
static const DirectControl* const pattern_controls[] = { &steps_control, &pulses_control };

size_t Pattern::get_direct_control_count() const { return 2; }
const DirectControl* Pattern::get_direct_control(size_t index) const {
    return index < 2 ? pattern_controls[index] : nullptr;
}

// A "controller" that only knows about DirectControlHost.
static void print_controls(DirectControlHost& host) {
    for (size_t i = 0; i < host.get_direct_control_count(); ++i) {
        const DirectControl* c = host.get_direct_control(i);
        char value[24];
        c->format_value(host, c->get(host), value, sizeof value);
        printf("%s / %s: %s (range %g..%g)\n", host.get_direct_control_host_label(), c->label,
               value, c->minimum(host), c->maximum(host));
    }
}

int main() {
    Pattern kick;
    print_controls(kick);

    const DirectControl* pulses = kick.find_direct_control("pulses");
    printf("set pulses to 5: %s\n", pulses->set(kick, 5) ? "ok" : "rejected");
    printf("set pulses to 99: %s\n", pulses->set(kick, 99) ? "ok" : "rejected");   // above maximum
    printf("set pulses to 2.5: %s\n", pulses->set(kick, 2.5) ? "ok" : "rejected");  // not an integer

    kick.find_direct_control("steps")->set(kick, 3);   // shrinks the pulses range too
    print_controls(kick);
    return 0;
}
