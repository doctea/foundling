import os
from pathlib import Path
import subprocess
import tempfile


SOURCE = r'''
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include "direct_controls.h"

struct Device : DirectControlHost {
	int8_t level = 3;
	int8_t level_limit = 10;
	bool enabled = false;
	float amount = 0.5f;
	uint32_t seed = 0;
	unsigned writes = 0;
	size_t get_direct_control_count() const override;
	const DirectControl* get_direct_control(size_t index) const override;
	const char* get_direct_control_host_label() override { return "Device"; }
};

struct LevelControl : TypedDirectControl<Device, int> {
	using TypedDirectControl::TypedDirectControl;
	int get_value(const Device& device) const override { return device.level; }
	void set_value(Device& device, int value) const override { device.level = static_cast<int8_t>(value); ++device.writes; }
	int minimum_value(const Device&) const override { return -5; }
	int maximum_value(const Device& device) const override { return device.level_limit; }
};

struct EnabledControl : TypedDirectControl<Device, bool> {
	using TypedDirectControl::TypedDirectControl;
	bool get_value(const Device& device) const override { return device.enabled; }
	void set_value(Device& device, bool value) const override { device.enabled = value; }
	bool minimum_value(const Device&) const override { return false; }
	bool maximum_value(const Device&) const override { return true; }
};

struct AmountControl : TypedDirectControl<Device, float> {
	using TypedDirectControl::TypedDirectControl;
	float get_value(const Device& device) const override { return device.amount; }
	void set_value(Device& device, float value) const override { device.amount = value; }
	float minimum_value(const Device&) const override { return 0.0f; }
	float maximum_value(const Device&) const override { return 1.5f; }
	float step_value(const Device&) const override { return 0.01f; }
};

struct SeedControl : TypedDirectControl<Device, uint32_t> {
	using TypedDirectControl::TypedDirectControl;
	uint32_t get_value(const Device& device) const override { return device.seed; }
	void set_value(Device& device, uint32_t value) const override { device.seed = value; }
	uint32_t minimum_value(const Device&) const override { return 0; }
	uint32_t maximum_value(const Device&) const override { return UINT32_MAX; }
};

size_t Device::get_direct_control_count() const { return 4; }

const DirectControl* Device::get_direct_control(size_t index) const {
	static const LevelControl level("level", "Level", "Main");
	static const EnabledControl enabled("enabled", "Enabled", "Main");
	static const AmountControl amount("amount", "Amount");
	static const SeedControl seed("seed", "Seed");
	static const DirectControl* const controls[] = {&level, &enabled, &amount, &seed};
	if (index >= get_direct_control_count())
		return nullptr;
	return controls[index];
}

int main() {
	Device device;
	DirectControlHost& host = device;
	const DirectControl* level = host.find_direct_control("level");
	assert(level && host.get_direct_control(0) == level);
	assert(!host.find_direct_control("missing") && !host.find_direct_control(nullptr));
	assert(!host.get_direct_control(4));

	assert(level->get(host) == 3 && level->minimum(host) == -5 && level->step(host) == 1);
	assert(level->set(host, 10) && device.level == 10 && device.writes == 1);
	assert(!level->set(host, 11) && !level->set(host, -6) && !level->set(host, 2.5));
	assert(!level->set(host, std::nan("")) && !level->set(host, std::numeric_limits<double>::infinity()));
	assert(device.level == 10 && device.writes == 1);
	device.level_limit = 4;
	assert(level->maximum(host) == 4 && !level->set(host, 5) && level->set(host, 4));

	const DirectControl* enabled = host.find_direct_control("enabled");
	assert(enabled->set(host, 1) && device.enabled && enabled->get(host) == 1);
	assert(!enabled->set(host, 0.5) && !enabled->set(host, 2));

	const DirectControl* amount = host.find_direct_control("amount");
	assert(amount->set(host, 0.25) && device.amount == 0.25f && amount->get(host) == 0.25);
	assert(!amount->set(host, 1.6) && std::fabs(amount->step(host) - 0.01) < 1e-6);

	const DirectControl* seed = host.find_direct_control("seed");
	assert(seed->set(host, UINT32_MAX) && device.seed == UINT32_MAX && seed->get(host) == UINT32_MAX);
	assert(!seed->set(host, -1) && !seed->set(host, 4294967296.0));

	assert(std::strcmp(host.get_direct_control_host_label(), "Device") == 0);
	assert(std::strcmp(level->group, "Main") == 0 && amount->group == nullptr);
	char text[16];
	seed->format_value(host, seed->get(host), text, sizeof(text));
	assert(std::strcmp(text, "4294967295") == 0);
	level->format_value(host, -3, text, sizeof(text));
	assert(std::strcmp(text, "-3") == 0);
	amount->format_value(host, 0.25, text, sizeof(text));
	assert(std::strcmp(text, "0.25") == 0);
	amount->format_value(host, 0.25, text, 3);
	assert(std::strcmp(text, "0.") == 0);
	amount->format_value(host, 0.25, nullptr, 0);
	std::puts("direct control host tests passed");
}
'''


def main():
    include = Path(__file__).resolve().parents[1] / "include"
    with tempfile.TemporaryDirectory(prefix="direct-controls-") as temporary:
        source = Path(temporary) / "test.cpp"
        binary = Path(temporary) / "test"
        source.write_text(SOURCE, encoding="ascii")
        subprocess.run([
            os.environ.get("CXX", "g++"), "-std=c++11", "-Wall", "-Wextra", "-Werror",
            "-fno-exceptions", "-fno-rtti",
            "-fsanitize=undefined,float-cast-overflow", "-fno-sanitize-recover=all",
            "-I", str(include), str(source), "-o", str(binary),
        ], check=True)
        subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
