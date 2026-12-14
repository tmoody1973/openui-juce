#pragma once

namespace dspcore
{
    /** What the message thread reads (spec 3.6). Levels in dB; silence is -200 for meters, -inf for loudness. */
    struct AnalysisReadout
    {
        std::array<double, 2> peakDb {}, rmsDb {};       // $meter_peak_l/r (with ballistics), $meter_rms_l/r
        double momentary = 0.0, shortTerm = 0.0, integrated = 0.0;
        double truePeakDb = 0.0;                         // $true_peak: the latest 100 ms block's true peak (dBTP);
                                                         // capture() reports the max since the reset
        std::array<float, Spectrum::numBands> spectrum {};
    };

    /** The analysis tap on the final output (spec 2.1, 3.6; design 6.6).

        Audio side, push(): per sample only. Block peak and the 300 ms RMS window go out as atomics; every 10 ms
        the K-weighted mean square per channel and the oversampled true peak go into a record FIFO; the mono
        (L+R)/2 signal goes into a sample FIFO that feeds the spectrum and the scope. Everything is sized in prepare().
        Message side, read(): drains the FIFOs, runs ballistics, loudness and the FFT. */
    class AnalysisTap
    {
    public:
        static constexpr int recordCapacity = 6000;   // 60 s of 10 ms sub-blocks between reads before any is dropped

        /** Message thread, audio stopped: allocates everything (history of 36,000 values included). */
        void prepare (double sampleRate, int maxBlock);

        void push (const juce::AudioBuffer<float>& audio) noexcept DSPCORE_NONBLOCKING;

        AnalysisReadout read();
        LoudnessReport capture (Standard standard) const { return loudness.capture (standard); }
        /** Message thread: restarts the capture. Nothing pushed before the call reaches it: records already queued
            carry the old epoch and read() drops them, and the next push() clears the audio side's partly filled
            10 ms sub-block and its K-weighting and true-peak filter states. */
        void resetCapture();

        /** The scope: the last n (<= 2048) mono output samples, oldest first, as of the last read(). */
        void copyScope (float* dest, int n) const noexcept { spectrum.copyRecent (dest, n); }

    private:
        struct BlockRecord { double power = 0.0; float truePeak = 0.0f; uint32_t epoch = 0; };

        void pushSegment (const juce::AudioBuffer<float>& audio, int offset, int count, int channels) noexcept DSPCORE_NONBLOCKING;
        void pushMono (const juce::AudioBuffer<float>& audio, int channels) noexcept DSPCORE_NONBLOCKING;
        void finishBlock() noexcept DSPCORE_NONBLOCKING;
        void followReset() noexcept DSPCORE_NONBLOCKING;
        static void raiseTo (std::atomic<float>& target, float value) noexcept DSPCORE_NONBLOCKING;

        // audio side
        double fs = 48000.0;
        RmsWindow rms;
        KWeighting kWeighting;
        TruePeak truePeak;
        std::array<double, 2> blockSquares {};
        float blockTruePeak = 0.0f;
        int blockLength = 4800, blockFill = 0;
        SpscQueue<BlockRecord> records;
        SpscQueue<float> mono;
        std::array<std::atomic<float>, 2> pendingPeak {}, rmsMeanSquare {};
        std::atomic<int64_t> samplesPushed { 0 };
        std::atomic<uint32_t> resetEpoch { 0 };   // message side writes, audio side follows
        uint32_t audioEpoch = 0;

        // message side
        std::array<PeakBallistics, 2> ballistics;
        int64_t samplesAtLastRead = 0;
        LoudnessMeter loudness;
        Spectrum spectrum;
    };
}
