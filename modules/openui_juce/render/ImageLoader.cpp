#include "ImageLoader.h"

#include <cstring>

// The Panel's image loader (Milestone 4, task 10; design 6.4). JUCE APIs used, as read in .cache/deps/juce-src (9.0.7):
//   ThreadPool (ThreadPoolOptions), addJob (lambda), removeAllJobs (true, -1 waits for every running job):
//     juce_core/threads/juce_ThreadPool.h L106, L187, L224; juce_ThreadPool.cpp L207-262.
//   ThreadPoolJob::getCurrentThreadPoolJob, shouldExit, addListener (exitSignalSent on signalJobShouldExit):
//     juce_core/threads/juce_ThreadPoolJob.h L119, L133, L142.
//   WebInputStream withConnectionTimeout, withNumRedirectsToFollow (0: a 3xx comes back as the response), withExtraHeaders,
//     connect, getStatusCode, getResponseHeaders, cancel (thread-safe: juce_Network_mac.mm L881):
//     juce_core/network/juce_WebInputStream.h L69, L90, L100, L143, L149, L163, L174.
//   Watchdog: std::thread waiting on a juce::WaitableEvent (juce_core/threads/juce_WaitableEvent.h L102, wait (double ms)).
//   ImageFileFormat::loadFrom (const void*, size_t): juce_graphics/images/juce_ImageFileFormat.h L147.
//   Image::rescaled (w, h, Graphics::highResamplingQuality: area-averaging when shrinking): juce_graphics/images/juce_Image.h
//     L208, juce_Image.cpp L746-759; juce_graphics/contexts/juce_GraphicsContext.h L483.
//   declaredSize reads headers by their published layouts (PNG IHDR, GIF screen and first frame descriptor, JPEG
//     SOFn, WebP VP8/VP8L/VP8X) because JUCE's decoders allocate from the header before reading pixels:
//     juce_PNGLoader.cpp L188-193, whose libpng limit is 1,000,000 px a side (pnglibconf.h L223-224);
//     juce_GIFLoader.cpp L84-101; and the CoreImage loader on macOS.
//   MessageManager::callAsync: juce_events/messages/juce_MessageManager.h L191.
//
// OPENUI_IMAGE_LOADER_OFFLINE (set on the test apps): the real connection is never opened, so no test can reach the
// network even if it forgot to install a fetcher.

namespace openui::render
{
    ImageLoader::ImageLoader()  : fetch (&ImageLoader::fetchOverNetwork) {}

    ImageLoader::~ImageLoader()
    {
        JUCE_ASSERT_MESSAGE_THREAD
        alive.reset();                    // results already posted are dropped
        pool.removeAllJobs (true, -1);    // cancels a running fetch (its connection), then waits for every worker
    }

    void ImageLoader::setFetcher (Fetch f)
    {
        JUCE_ASSERT_MESSAGE_THREAD
        fetch = std::move (f);
    }

    void ImageLoader::setEnabled (bool shouldBeEnabled)
    {
        JUCE_ASSERT_MESSAGE_THREAD
        enabled = shouldBeEnabled;
    }

    bool ImageLoader::isEnabled() const
    {
        JUCE_ASSERT_MESSAGE_THREAD
        return enabled;
    }

    bool ImageLoader::isAllowedUrl (const juce::String& url)
    {
        return url.startsWithIgnoreCase ("https://") && juce::URL (url).getDomain().isNotEmpty();
    }

    void ImageLoader::request (const juce::String& url, juce::Component& owner, std::function<void (const juce::Image&)> onDone)
    {
        JUCE_ASSERT_MESSAGE_THREAD

        if (! enabled || fetch == nullptr || ! isAllowedUrl (url))
        {
            onDone ({});
            return;
        }

        const auto hit = std::find_if (cache.begin(), cache.end(), [&] (const auto& e) { return e.first == url; });

        if (hit != cache.end())
        {
            std::rotate (hit, hit + 1, cache.end());   // now the most recently used
            const auto image = cache.back().second;
            onDone (image);
            return;
        }

        auto& waiters = inFlight[url];
        waiters.push_back ({ &owner, std::move (onDone) });

        if (waiters.size() > 1)
            return;   // that URL is being fetched: this request waits for it

        pool.addJob ([this, url, fetchUrl = fetch, token = std::weak_ptr<int> (alive)]
        {
            juce::Image image;
            const auto bytes = fetchUrl (juce::URL (url));

            if (bytes.has_value() && bytes->getSize() <= maxBytes)
                image = decodeForDisplay (*bytes);

            if (auto* job = juce::ThreadPoolJob::getCurrentThreadPoolJob(); job != nullptr && job->shouldExit())
                return;   // the loader is being destroyed

            juce::MessageManager::callAsync ([this, url, image, token]
            {
                if (token.lock() != nullptr)   // the message thread: the loader cannot go while this runs
                    finish (url, image);
            });
        });
    }

    void ImageLoader::finish (const juce::String& url, const juce::Image& image)
    {
        auto node = inFlight.extract (url);

        if (node.empty())
            return;

        if (image.isValid())
            remember (url, image);

        const std::weak_ptr<int> token (alive);

        for (auto& waiter : node.mapped())
        {
            if (token.expired())
                return;   // a callback deleted the Panel, and this loader with it: `node` is ours, nothing else is touched

            if (waiter.owner != nullptr && waiter.onDone)
                waiter.onDone (image);
        }
    }

    void ImageLoader::remember (const juce::String& url, const juce::Image& image)
    {
        const auto bytesOf = [] (const juce::Image& i) { return (size_t) i.getWidth() * (size_t) i.getHeight() * 4; };
        cache.emplace_back (url, image);
        cachedBytes += bytesOf (image);

        while ((int) cache.size() > cacheSize || cachedBytes > cacheBytes)
        {
            cachedBytes -= bytesOf (cache.front().second);
            cache.erase (cache.begin());   // the least recently used
        }
    }

    //==============================================================================
    namespace
    {
        // Header fields, read only inside the bytes there are: `at` past the end reads as "cannot tell".
        struct IszBytes
        {
            const juce::uint8* data;
            size_t size;

            bool has (size_t at, size_t count) const  { return at <= size && count <= size - at; }
            bool is (size_t at, const char* text) const
            {
                const auto n = std::strlen (text);
                return has (at, n) && std::memcmp (data + at, text, n) == 0;
            }
            int be16 (size_t at) const  { return (data[at] << 8) | data[at + 1]; }
            int le16 (size_t at) const  { return data[at] | (data[at + 1] << 8); }
            juce::int64 be32 (size_t at) const  { return ((juce::int64) be16 (at) << 16) | be16 (at + 2); }
            int le24 (size_t at) const  { return le16 (at) | (data[at + 2] << 16); }
        };

        using IszSize = std::optional<juce::Point<int>>;

        IszSize iszOf (juce::int64 w, juce::int64 h)
        {
            const auto limit = (juce::int64) std::numeric_limits<int>::max();
            return w > 0 && h > 0 && w <= limit && h <= limit ? IszSize (juce::Point<int> ((int) w, (int) h)) : std::nullopt;
        }

        /** Walks the segments to the first SOFn (C0-CF but DHT C4, JPG C8, DAC CC): its height then width. */
        IszSize iszJpeg (const IszBytes& b)
        {
            for (size_t at = 2; b.has (at, 2);)
            {
                if (b.data[at] != 0xff)
                    return std::nullopt;

                const auto marker = b.data[at + 1];

                if (marker == 0xff)   // a fill byte before the marker
                {
                    ++at;
                    continue;
                }

                if ((marker >= 0xd0 && marker <= 0xd8) || marker == 0x01)   // RSTn, SOI, TEM: no length
                {
                    at += 2;
                    continue;
                }

                if (marker == 0xd9 || marker == 0xda || ! b.has (at + 2, 2))   // EOI or SOS before any SOF
                    return std::nullopt;

                const auto length = (size_t) b.be16 (at + 2);
                const bool sof = marker >= 0xc0 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8 && marker != 0xcc;

                if (sof)
                    return length >= 7 && b.has (at + 5, 4) ? iszOf (b.be16 (at + 7), b.be16 (at + 5)) : std::nullopt;

                if (length < 2)
                    return std::nullopt;

                at += 2 + length;
            }

            return std::nullopt;
        }

        /** Steps `at` past one GIF data block (a length byte and that many bytes); false if the bytes end first. */
        bool iszGifSkipBlock (const IszBytes& b, size_t& at)
        {
            if (! b.has (at, 1) || ! b.has (at + 1, b.data[at]))
                return false;

            at += 1 + (size_t) b.data[at];
            return true;
        }

        /** JUCE's own GIF decoder (used without the CoreImage loader: juce_GIFLoader.cpp L459-465, juce_graphics.cpp
            L139-143) sizes its image from the first frame's descriptor, not the logical screen (juce_GIFLoader.cpp
            L84-101). So walk to that descriptor, past the global colour table (3 x 2^(n+1) bytes when its flag is set)
            and any '!' extensions (a label, then sub-blocks up to a 0-length one), and give the larger of the screen
            and the frame's extent (offset + size). Bytes that end first, or anything else before the frame: unknown. */
        IszSize iszGif (const IszBytes& b)
        {
            if (! b.has (6, 7))
                return std::nullopt;

            size_t at = 13;

            if ((b.data[10] & 0x80) != 0)
                at += 3u * (2u << (b.data[10] & 7));

            for (;;)
            {
                if (! b.has (at, 1))
                    return std::nullopt;

                if (b.data[at] == ',')
                {
                    if (! b.has (at + 1, 8))
                        return std::nullopt;

                    const auto right  = (juce::int64) b.le16 (at + 1) + b.le16 (at + 5);
                    const auto bottom = (juce::int64) b.le16 (at + 3) + b.le16 (at + 7);
                    return iszOf (std::max ((juce::int64) b.le16 (6), right), std::max ((juce::int64) b.le16 (8), bottom));
                }

                if (b.data[at] != '!' || ! b.has (at + 1, 1))
                    return std::nullopt;   // the trailer, a stray byte, or no label, before any frame

                // In step with JUCE's readExtension and readDataBlock (juce_GIFLoader.cpp L163-200): label F9 takes one
                // data block first, of any length, 0 too; then every label takes sub-blocks up to a 0-length one. A
                // block is a length byte and that many bytes; one the bytes end inside of is refused here.
                const bool graphicControl = b.data[at + 1] == 0xf9;
                at += 2;

                if (graphicControl && ! iszGifSkipBlock (b, at))
                    return std::nullopt;

                for (;;)
                {
                    const auto start = at;

                    if (! iszGifSkipBlock (b, at))
                        return std::nullopt;

                    if (at == start + 1)
                        break;   // a 0-length block ends the chain
                }
            }
        }

        /** The first chunk after RIFF....WEBP: VP8 (lossy), VP8L (lossless) or VP8X (extended, its canvas). */
        IszSize iszWebP (const IszBytes& b)
        {
            if (b.is (12, "VP8 ") && b.has (23, 7) && b.data[23] == 0x9d && b.data[24] == 0x01 && b.data[25] == 0x2a)
                return iszOf (b.le16 (26) & 0x3fff, b.le16 (28) & 0x3fff);

            if (b.is (12, "VP8L") && b.has (20, 5) && b.data[20] == 0x2f)
            {
                const auto bits = (juce::uint32) b.data[21] | ((juce::uint32) b.data[22] << 8)
                                | ((juce::uint32) b.data[23] << 16) | ((juce::uint32) b.data[24] << 24);
                return iszOf ((bits & 0x3fff) + 1, ((bits >> 14) & 0x3fff) + 1);
            }

            if (b.is (12, "VP8X") && b.has (24, 6))
                return iszOf ((juce::int64) b.le24 (24) + 1, (juce::int64) b.le24 (27) + 1);

            return std::nullopt;
        }
    }

    std::optional<juce::Point<int>> ImageLoader::declaredSize (const void* data, size_t size)
    {
        const IszBytes b { static_cast<const juce::uint8*> (data), data != nullptr ? size : 0 };

        if (b.is (0, "\x89PNG\r\n\x1a\n") && b.is (12, "IHDR") && b.has (16, 8))
            return iszOf (b.be32 (16), b.be32 (20));

        if (b.is (0, "GIF87a") || b.is (0, "GIF89a"))
            return iszGif (b);

        if (b.has (0, 2) && b.data[0] == 0xff && b.data[1] == 0xd8)
            return iszJpeg (b);

        if (b.is (0, "RIFF") && b.is (8, "WEBP"))
            return iszWebP (b);

        return std::nullopt;
    }

    juce::Image ImageLoader::decodeForDisplay (const juce::MemoryBlock& bytes, const Decoder& decode)
    {
        const auto size = declaredSize (bytes.getData(), bytes.getSize());

        if (! size.has_value() || size->x > maxSide || size->y > maxSide || (juce::int64) size->x * size->y > maxPixels)
            return {};   // refused before decoding: an unknown header, or one past the caps

        auto image = decode ? decode (bytes.getData(), bytes.getSize()) : juce::ImageFileFormat::loadFrom (bytes.getData(), bytes.getSize());
        const auto longSide = std::max (image.getWidth(), image.getHeight());

        if (! image.isValid() || longSide <= shownSide)
            return image;

        const auto scale = (double) shownSide / longSide;
        return image.rescaled (std::max (1, juce::roundToInt (image.getWidth() * scale)),
                               std::max (1, juce::roundToInt (image.getHeight() * scale)),
                               juce::Graphics::highResamplingQuality);
    }

    //==============================================================================
    std::optional<juce::String> ImageLoader::nextHop (const juce::String& currentUrl, int statusCode, const juce::StringPairArray& headers)
    {
        if (statusCode != 301 && statusCode != 302 && statusCode != 303 && statusCode != 307 && statusCode != 308)
            return std::nullopt;

        const auto location = headers["Location"].trim();   // StringPairArray compares keys ignoring case

        if (location.isEmpty())
            return std::nullopt;

        const auto colon = location.indexOfChar (':');
        const auto separator = location.indexOfAnyOf ("/?#");
        juce::String resolved;

        if (colon > 0 && (separator < 0 || colon < separator))   // has a scheme of its own
        {
            resolved = location;
        }
        else if (location.startsWith ("//"))
        {
            resolved = "https:" + location;
        }
        else
        {
            const juce::URL base (currentUrl);

            // ponytail: "." and ".." segments are left for the server to resolve
            resolved = location.startsWithChar ('/')
                           ? base.getOrigin() + location
                           : base.getOrigin() + "/" + base.getSubPath (false).upToLastOccurrenceOf ("/", true, false) + location;
        }

        return isAllowedUrl (resolved) ? std::optional<juce::String> (resolved) : std::nullopt;
    }

    std::optional<juce::MemoryBlock> ImageLoader::followRedirects (const juce::String& url, const Connector& connect, int timeout)
    {
        const auto deadline = juce::Time::getMillisecondCounter() + (juce::uint32) std::max (0, timeout);
        auto current = url;

        for (int hops = 0;; ++hops)
        {
            if (! isAllowedUrl (current) || juce::Time::getMillisecondCounter() >= deadline)
                return std::nullopt;

            auto response = connect (current, deadline);

            if (response.status >= 200 && response.status < 300)
                return std::move (response.body);

            const auto next = nextHop (current, response.status, response.headers);

            if (! next.has_value() || hops >= maxHops)
                return std::nullopt;   // not a redirect, not https, or a sixth hop

            current = *next;
        }
    }

    std::optional<juce::MemoryBlock> ImageLoader::fetchOverNetwork (const juce::URL& url)
    {
        return followRedirects (url.toString (true), &ImageLoader::connectOnce);
    }

    bool ImageLoader::lengthIsBodySize (const juce::StringPairArray& headers)
    {
        const auto encoding = headers["Content-Encoding"].trim();   // StringPairArray compares keys ignoring case
        return encoding.isEmpty() || encoding.equalsIgnoreCase ("identity");
    }

    std::optional<juce::MemoryBlock> ImageLoader::readBody (juce::InputStream& in, juce::uint32 deadline, const std::function<bool()>& failed,
                                                            bool lengthIsBodySize)
    {
        const auto declared = in.getTotalLength();   // -1 when the server did not say
        const auto stop = [&] { return (failed && failed()) || juce::Time::getMillisecondCounter() >= deadline; };

        if (declared > (juce::int64) maxBytes)
            return std::nullopt;   // refused before reading

        constexpr int chunkSize = 65536;
        juce::MemoryBlock body;
        juce::HeapBlock<char> chunk (chunkSize);

        while (! in.isExhausted() && ! stop())
        {
            const auto got = in.read (chunk.get(), chunkSize);

            if (got < 0)
                return std::nullopt;   // the stream reported an error

            if (got == 0)
                break;

            body.append (chunk.get(), (size_t) got);

            if (body.getSize() > maxBytes)
                return std::nullopt;   // past 10 MB: abandoned while reading
        }

        if (stop() || (lengthIsBodySize && declared > 0 && (juce::int64) body.getSize() != declared))
            return std::nullopt;   // stopped, out of time, or cut short

        return body;
    }

    ImageLoader::Watchdog::Watchdog (juce::uint32 deadline, std::function<void()> cancel)
        : thread ([this, until = deadline, onTimeUp = std::move (cancel)]
          {
              const auto now = juce::Time::getMillisecondCounter();

              if (! done.wait (until > now ? (double) (until - now) : 0.0))
              {
                  firedFlag = true;
                  onTimeUp();
              }
          })
    {
    }

    ImageLoader::Watchdog::~Watchdog()
    {
        done.signal();
        thread.join();
    }

    ImageLoader::Response ImageLoader::connectOnce (const juce::String& url, juce::uint32 deadline)
    {
        Response response;

       #if OPENUI_IMAGE_LOADER_OFFLINE
        juce::ignoreUnused (url, deadline);
       #else
        const auto now = juce::Time::getMillisecondCounter();
        juce::WebInputStream stream (juce::URL (url), false);
        // The connection timeout is the time left plus 2 s, so the Watchdog below (on the deadline itself) is what ends a
        // fetch that runs out of time, the one path that is reported the same way every time (ledger 205).
        stream.withConnectionTimeout ((deadline > now ? (int) (deadline - now) : 0) + 2000)
              .withNumRedirectsToFollow (0)
              .withExtraHeaders ("User-Agent: openui-juce image loader");

        // The fetch's one deadline: the connection timeout alone is an idle timer that a slow drip keeps resetting, and a
        // read blocks until its chunk arrives, so a watchdog cancels the stream when time is up.
        const Watchdog watchdog (deadline, [&stream] { stream.cancel(); });

        // Destroying the loader signals its jobs: that cancels this connection instead of waiting out the deadline.
        struct Canceller final : juce::Thread::Listener
        {
            explicit Canceller (juce::WebInputStream& s)  : stream (s) {}
            void exitSignalSent() override  { stream.cancel(); }
            juce::WebInputStream& stream;
        } canceller { stream };

        auto* job = juce::ThreadPoolJob::getCurrentThreadPoolJob();

        if (job != nullptr)
            job->addListener (&canceller);

        const juce::ScopeGuard unlisten { [&] { if (job != nullptr) job->removeListener (&canceller); } };
        const auto stopping = [job, &watchdog] { return watchdog.fired() || (job != nullptr && job->shouldExit()); };

        if (stopping() || ! stream.connect (nullptr) || stopping())
            return response;

        response.status = stream.getStatusCode();
        response.headers = stream.getResponseHeaders();

        if (response.status >= 200 && response.status < 300)   // a redirect or an error: no body wanted
            response.body = readBody (stream, deadline, [&] { return stopping() || stream.isError(); },
                                      lengthIsBodySize (response.headers));
       #endif

        return response;
    }
}
