#pragma once

#include <complex>
#include <vector>

namespace ih
{

/** Small iterative radix-2 complex FFT. All memory is allocated in prepare(),
    so perform() is safe to call on the audio thread. */
class Fft
{
public:
    /** Prepares a transform of size 2^order. */
    void prepare (int order);

    int getSize() const noexcept { return size; }

    /** In-place transform of getSize() values. The inverse is unscaled:
        divide the result by getSize() yourself. */
    void perform (std::complex<float>* data, bool inverse) const noexcept;

private:
    int size = 0;
    std::vector<std::complex<float>> twiddles;
    std::vector<int> bitReversed;
};

} // namespace ih
