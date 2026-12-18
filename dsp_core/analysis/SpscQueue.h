#pragma once

namespace dspcore
{
    /** One writer thread, one reader thread: `juce::AbstractFifo` over storage sized in resize() (message thread,
        before audio runs). Writes what fits and drops the rest; never blocks or allocates after resize().
        AbstractFifo: prepareToWrite/finishedWrite, prepareToRead/finishedRead (juce_AbstractFifo.h:154, :159, :199,
        :204); setTotalSize (:112); it holds at most totalSize - 1 items. */
    template <typename T>
    class SpscQueue
    {
    public:
        void resize (int capacity)
        {
            storage.assign ((size_t) capacity + 1, T {});
            fifo.setTotalSize (capacity + 1);
            fifo.reset();
        }

        void clear() noexcept { fifo.reset(); }

        /** Writer: offers n items, produced by make(i) for i in [0, n); returns how many were written. */
        template <typename Make>
        int write (int n, Make&& make) noexcept DSPCORE_NONBLOCKING
        {
            int s1 = 0, b1 = 0, s2 = 0, b2 = 0;
            fifo.prepareToWrite (n, s1, b1, s2, b2);

            for (int i = 0; i < b1; ++i)
                storage[(size_t) (s1 + i)] = make (i);

            for (int i = 0; i < b2; ++i)
                storage[(size_t) (s2 + i)] = make (b1 + i);

            fifo.finishedWrite (b1 + b2);
            return b1 + b2;
        }

        /** Reader: passes every ready item, oldest first, to use(item). */
        template <typename Use>
        void drain (Use&& use)
        {
            int s1 = 0, b1 = 0, s2 = 0, b2 = 0;
            fifo.prepareToRead (fifo.getNumReady(), s1, b1, s2, b2);

            for (int i = 0; i < b1; ++i)
                use (storage[(size_t) (s1 + i)]);

            for (int i = 0; i < b2; ++i)
                use (storage[(size_t) (s2 + i)]);

            fifo.finishedRead (b1 + b2);
        }

    private:
        std::vector<T> storage { T {} };
        juce::AbstractFifo fifo { 1 };
    };
}
