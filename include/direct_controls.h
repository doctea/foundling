#pragma once

#include <cmath>
#include <cstddef>
#include <stdio.h>
#include <cstring>
#include <type_traits>

class DirectControlHost;

// One directly editable value, shared by every host instance; double holds any 32-bit integer or float exactly.
class DirectControl {
public:
	const char* key;
	const char* label;
	// Optional; a host lists each group's controls contiguously so consumers can keep them together on a bank.
	const char* group;

	DirectControl(const char* key, const char* label, const char* group = nullptr)
		: key(key), label(label), group(group) {}
	virtual ~DirectControl() = default;

	virtual double get(const DirectControlHost& host) const = 0;
	virtual bool set(DirectControlHost& host, double value) const = 0;
	virtual double minimum(const DirectControlHost& host) const = 0;
	virtual double maximum(const DirectControlHost& host) const = 0;
	virtual double step(const DirectControlHost& host) const = 0;

	// Override to add units or names, e.g. "12 ticks" or "None".
	virtual void format_value(
		const DirectControlHost& host,
		double value,
		char* buffer,
		size_t capacity
	) const {
		(void)host;
		if (buffer == nullptr || capacity == 0)
			return;
		if (value == std::floor(value) && std::fabs(value) < 1e15)
			snprintf(buffer, capacity, "%.0f", value);
		else
			snprintf(buffer, capacity, "%g", value);
	}
};

class DirectControlHost {
public:
	virtual ~DirectControlHost() = default;

	virtual size_t get_direct_control_count() const = 0;
	virtual const DirectControl* get_direct_control(size_t index) const = 0;

	// Names this instance for display, e.g. "Kick"; control labels are shared by all instances.
	virtual const char* get_direct_control_host_label() { return ""; }

	const DirectControl* find_direct_control(const char* key) const {
		if (key == nullptr)
			return nullptr;
		for (size_t index = 0; index < get_direct_control_count(); ++index) {
			const DirectControl* control = get_direct_control(index);
			if (control != nullptr && std::strcmp(control->key, key) == 0)
				return control;
		}
		return nullptr;
	}
};

// Host must inherit DirectControlHost non-virtually so the reference can be downcast.
template<class Host, class Value>
class TypedDirectControl : public DirectControl {
public:
	using DirectControl::DirectControl;

	virtual Value get_value(const Host& host) const = 0;
	virtual void set_value(Host& host, Value value) const = 0;
	virtual Value minimum_value(const Host& host) const = 0;
	virtual Value maximum_value(const Host& host) const = 0;
	virtual Value step_value(const Host&) const { return static_cast<Value>(1); }

	double get(const DirectControlHost& host) const override {
		return static_cast<double>(get_value(as_host(host)));
	}

	bool set(DirectControlHost& host, double value) const override {
		if (!(value >= minimum(host) && value <= maximum(host)))
			return false;
		if (std::is_integral<Value>::value && value != std::floor(value))
			return false;
		set_value(as_host(host), static_cast<Value>(value));
		return true;
	}

	double minimum(const DirectControlHost& host) const override {
		return static_cast<double>(minimum_value(as_host(host)));
	}

	double maximum(const DirectControlHost& host) const override {
		return static_cast<double>(maximum_value(as_host(host)));
	}

	double step(const DirectControlHost& host) const override {
		return static_cast<double>(step_value(as_host(host)));
	}

private:
	static const Host& as_host(const DirectControlHost& host) {
		return static_cast<const Host&>(host);
	}

	static Host& as_host(DirectControlHost& host) {
		return static_cast<Host&>(host);
	}
};
