#include "Fft.h"

#include <cmath>
#include <utility>

namespace ih
{

void Fft::prepare (int order)
{
    size = 1 << order;

    twiddles.resize (static_cast<size_t> (size / 2));
    for (int k = 0; k < size / 2; ++k)
    {
        const double angle = -2.0 * 3.14159265358979323846 * k / size;
        twiddles[static_cast<size_t> (k)] = { static_cast<float> (std::cos (angle)),
                                              static_cast<float> (std::sin (angle)) };
    }

    bitReversed.resize (static_cast<size_t> (size));
    for (int i = 0; i < size; ++i)
    {
        int r = 0;
        for (int bit = 0; bit < order; ++bit)
            if (i & (1 << bit))
                r |= 1 << (order - 1 - bit);
        bitReversed[static_cast<size_t> (i)] = r;
    }
}

void Fft::perform (std::complex<float>* data, bool inverse) const noexcept
{
    for (int i = 0; i < size; ++i)
    {
        const int j = bitReversed[static_cast<size_t> (i)];
        if (j > i)
            std::swap (data[i], data[j]);
    }

    for (int len = 2; len <= size; len <<= 1)
    {
        const int half = len / 2;
        const int step = size / len;

        for (int start = 0; start < size; start += len)
        {
            for (int k = 0; k < half; ++k)
            {
                auto w = twiddles[static_cast<size_t> (k * step)];
                if (inverse)
                    w = std::conj (w);

                const auto a = data[start + k];
                const auto b = data[start + k + half] * w;
                data[start + k]        = a + b;
                data[start + k + half] = a - b;
            }
        }
    }
}

} // namespace ih
