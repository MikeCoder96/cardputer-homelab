#pragma once

#include <stddef.h>

// Matches a fixed run of keys typed one right after the other. Any other key interrupts it, and so
// does typing too slowly. A key that is part of the run is swallowed; every other key is passed on
// to the caller. No Arduino types, so it is checked on a computer.
class KeySequence {
public:
    enum class Result {
        Pass,      // not part of the run: handle the key as usual
        Consumed,  // part of the run so far: swallow the key
        Done,      // this key completed the run: swallow it and act
    };

    static constexpr unsigned long kGapMs = 2000;

    explicit KeySequence(const char* keys) : keys_(keys) {
        while (keys_[length_] != '\0') {
            ++length_;
        }
    }

    Result feed(char key, unsigned long now) {
        if (progress_ > 0 && now - last_ms_ >= kGapMs) {
            progress_ = 0;  // too slow: start over
        }
        if (progress_ > 0 && key == keys_[progress_]) {
            ++progress_;
            last_ms_ = now;
            if (progress_ == length_) {
                progress_ = 0;
                return Result::Done;
            }
            return Result::Consumed;
        }
        if (key == keys_[0]) {  // interrupted, but this key can start the run again
            progress_ = 1;
            last_ms_ = now;
            return Result::Consumed;
        }
        progress_ = 0;
        return Result::Pass;
    }

private:
    const char* keys_;
    size_t length_ = 0;
    size_t progress_ = 0;
    unsigned long last_ms_ = 0;
};
