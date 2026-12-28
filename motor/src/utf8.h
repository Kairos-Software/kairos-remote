#pragma once
#include <cstddef>
#include <cstdint>

// RFC 3629, con longitud explícita para poder validar también el portapapeles.
inline bool valid_utf8(const uint8_t* data, size_t size) {
    if (!data && size) return false;
    for (size_t i = 0; i < size;) {
        const uint8_t lead = data[i++];
        if (lead < 0x80) continue;
        if (lead < 0xc2 || lead > 0xf4) return false;
        const size_t extra = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
        if (extra > size - i) return false;
        const uint8_t next = data[i];
        if ((lead == 0xe0 && next < 0xa0) || (lead == 0xed && next >= 0xa0) ||
            (lead == 0xf0 && next < 0x90) || (lead == 0xf4 && next >= 0x90)) return false;
        for (size_t j = 0; j < extra; ++j) if ((data[i++] & 0xc0) != 0x80) return false;
    }
    return true;
}
