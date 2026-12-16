#include "ImageSet.hpp"
#include "Digest.hpp"
#include <assert.h>
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
using namespace x5client;
static uint8_t raw[image_bytes];
int main(){
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
#endif
    assert(fread(raw, 1, image_bytes, stdin) == image_bytes && getchar() == EOF);
    for (int test = 0; test <= 36; ++test) {
        ImageSet set;
        unsigned cursor = 0;
        auto reader = [&](const Pin &pin, uint8_t *out) {
            const int i = int(&pin - pins);
            memcpy(out, raw + cursor, pin.bytes);
            cursor += pin.bytes;
            if (test == i) return false;
            if (test == i + 9) out[pin.bytes - 1] ^= 0x20;
            if (test == i + 18) out[0] ^= 1;
            if (test == i + 27) out[256] ^= 2;
            return true;
        };
        const bool success = test == 36;
        assert(!set.data(0));
        auto hash = [&](const Pin &pin, const uint8_t *p) {
            return test >= 18 && test < 36 ? true : sha256(pin, p);
        };
        assert(set.load(reader, hash) == success);
        for (unsigned i = 0; i < 18; ++i) assert(bool(set.data(i)) == success);
        assert(!set.data(18) && !set.load(reader, hash));
        if (success) {
            assert(cursor == image_bytes);
            const uint8_t before = set.data(0)[0];
            memset(raw, 0, sizeof(raw));
            assert(before == set.data(0)[0]);
        }
    }
    puts("9 pinned files, 18 immutable spans, 36 negative reads/digest/header/payload cases");
}
