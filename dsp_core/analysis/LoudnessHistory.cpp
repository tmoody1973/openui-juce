namespace dspcore
{
    void LoudnessHistory::add (double seconds, float shortTermLufs)
    {
        if (! std::isfinite (shortTermLufs))
            return;

        if (! kept.empty() && seconds < kept.back().seconds + interval - 1.0e-6)   // the tolerance absorbs a 0.1 s step summed ten times
            return;

        kept.push_back ({ seconds, shortTermLufs });

        if ((int) kept.size() > capacity)
            kept.pop_front();
    }

    std::vector<LoudnessHistory::Point> LoudnessHistory::loudest (int n) const
    {
        std::vector<Point> byLevel (kept.begin(), kept.end()), picked;
        std::stable_sort (byLevel.begin(), byLevel.end(), [] (const Point& a, const Point& b) { return a.lufs > b.lufs; });

        // ponytail: O(points x n) scan; n is five on the tool's path and points at most 3600.
        for (const auto& p : byLevel)
        {
            if ((int) picked.size() >= n)
                break;

            if (std::none_of (picked.begin(), picked.end(), [&p] (const Point& q) { return std::abs (p.seconds - q.seconds) < peakSpacing; }))
                picked.push_back (p);
        }

        std::sort (picked.begin(), picked.end(), [] (const Point& a, const Point& b) { return a.seconds < b.seconds; });
        return picked;
    }
}
