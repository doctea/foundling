#pragma once

// A random number source owned by one module (pattern, sequencer, output, modulator...).
//
// Arduino's random() is one global generator: every caller moves it on for all the others, and
// anyone calling randomSeed() resets it for all of them. A ModuleRng shares nothing. Each value is
// a hash of (seed, id, position, lane), so it doesn't depend on what else has asked for one.
//
//   id        which module this is. Two modules with the same seed and different ids are unrelated.
//   position  where the module is in its own sequence: call advance() once per step or event.
//   lane      which decision this is at that position (0 = flip?, 1 = which note?, ...), so adding a
//             decision, or skipping one, doesn't change the others.
//
// Same seed + id + position + lane = same value, on every board. Uses SplitMix64's constants and
// output function. Not for cryptography.

#include <stdint.h>

// Ids for modules that haven't been given one: numbered in order of construction. Use set_id() with
// a fixed number if adding or reordering modules mustn't change what the existing ones play.
inline uint32_t module_rng_next_id() {
    static uint32_t next_id = 0x10000;  // leaves 0-65535 for ids you choose
    return next_id++;
}

class ModuleRng {
    uint32_t seed = 0, id = 0, position = 0;
    uint64_t key = 0;

    static constexpr uint64_t GAMMA = 0x9E3779B97F4A7C15ull;

    static uint64_t mix(uint64_t z) {
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    void update_key() {
        this->key = mix((((uint64_t)this->id << 32) | this->seed) + GAMMA);
    }

    public:
    ModuleRng() : ModuleRng(0, module_rng_next_id()) {}
    ModuleRng(uint32_t seed, uint32_t id) : seed(seed), id(id) { update_key(); }

    // start this seed's sequence from the beginning
    void reseed(uint32_t new_seed) {
        this->seed = new_seed;
        this->position = 0;
        update_key();
    }
    // For loading a saved seed: a seed that hasn't changed carries on from where it is.
    void load_seed(uint32_t saved_seed) {
        if (saved_seed != this->seed)
            reseed(saved_seed);
    }
    void set_id(uint32_t new_id) {
        this->id = new_id;
        update_key();
    }
    void set_position(uint32_t new_position) { this->position = new_position; }
    void advance() { this->position++; }

    uint32_t get_seed() const { return this->seed; }
    uint32_t get_id() const { return this->id; }
    uint32_t get_position() const { return this->position; }

    // the raw 32-bit value for any position
    uint32_t at(uint32_t at_position, uint8_t lane = 0) const {
        const uint64_t n = ((uint64_t)at_position << 8) | lane;
        return (uint32_t)(mix(this->key + (n + 1) * GAMMA) >> 32);
    }
    // low to high-1, like Arduino's random(low, high)
    int32_t range_at(uint32_t at_position, int32_t low, int32_t high, uint8_t lane = 0) const {
        if (low >= high) return low;
        return low + (int32_t)(((uint64_t)at(at_position, lane) * (uint32_t)(high - low)) >> 32);
    }
    // the same, at the current position
    int32_t range(int32_t low, int32_t high, uint8_t lane = 0) const {
        return range_at(this->position, low, high, lane);
    }
    // 0.0 up to (not including) 1.0
    float unit(uint8_t lane = 0) const {
        return (float)(at(this->position, lane) >> 8) / 16777216.0f;
    }
};
