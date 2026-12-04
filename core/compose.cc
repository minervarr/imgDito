#include "compose.hh"

namespace compose {
void over(io::Image& dst, const io::Image& layer) {
    if (dst.w != layer.w || dst.h != layer.h || dst.rgba.size() != layer.rgba.size()) return;
    uint8_t* d = dst.rgba.data();
    const uint8_t* l = layer.rgba.data();
    const size_t n = dst.rgba.size();
    for (size_t i = 0; i < n; i += 4) {
        const unsigned la = l[i + 3];
        if (la == 0) continue;
        const unsigned da = d[i + 3];
        if (la == 255) { d[i] = l[i]; d[i + 1] = l[i + 1]; d[i + 2] = l[i + 2]; d[i + 3] = 255; continue; }
        // straight-alpha Porter-Duff over, in 0..255*255 fixed point
        const unsigned dw = da * (255 - la);                 // dst contribution weight
        const unsigned oa = la * 255 + dw;                   // out alpha * 255
        for (int c = 0; c < 3; ++c)
            d[i + c] = uint8_t((l[i + c] * la * 255u + d[i + c] * dw + oa / 2) / oa);
        d[i + 3] = uint8_t((oa + 127) / 255);
    }
}
}  // namespace compose
