#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

namespace openui::render
{
    /** Loads web images for one Panel (design 6.4), off the message thread. Owned by the Panel and reached by components
        through `PanelServices::images`.

        https only. The default fetch follows no redirect by itself: a 3xx response's `Location` is read, resolved against the
        URL that answered, and re-checked for https, at most 5 hops; a sixth, or a hop to anything but https, fails. One
        10 s deadline across all hops; a body past 10 MB fails. On a worker, before decoding, the size the image's header
        declares is read (`declaredSize`): an image wider or taller than 8192 px, or of more than 40,000,000 px, or whose
        header cannot be read, fails without being decoded. Bytes are then decoded (`juce::ImageFileFormat::loadFrom`);
        bytes that do not decode fail. A decoded image whose long side is past 2048 px is scaled down on the worker to a
        2048 px long side. The most recently used decoded images are kept, by URL: at most 32, holding at most 128 MB
        (4 bytes a pixel). One fetch per URL at a time: a request for a URL already being fetched waits for that fetch.

        Failure is silent: the caller gets an invalid `juce::Image` and shows its placeholder; nothing is logged and no
        Diagnostic is added. Message thread only (every public method but the static ones); no worker touches a component. */
    class ImageLoader
    {
    public:
        /** Turns a URL into the bytes it serves, or nothing. Runs on a worker thread. */
        using Fetch = std::function<std::optional<juce::MemoryBlock> (const juce::URL&)>;

        static constexpr int maxHops = 5, timeoutMs = 10000, cacheSize = 32, threads = 2;
        static constexpr size_t maxBytes = 10 * 1024 * 1024, cacheBytes = 128 * 1024 * 1024;
        static constexpr int maxSide = 8192, shownSide = 2048;
        static constexpr juce::int64 maxPixels = 40000000;

        ImageLoader();

        /** Stops every worker (a fetch in progress is cancelled) and waits for them before returning; results still on
            their way to the message thread are dropped. */
        ~ImageLoader();

        /** Replaces the network fetch (tests and hosts). Applies to requests made after the call. */
        void setFetcher (Fetch);

        /** Off: every later request fails at once and nothing is fetched. Images already delivered stay. Default on. */
        void setEnabled (bool);
        bool isEnabled() const;

        /** An https URL with a host. */
        static bool isAllowedUrl (const juce::String&);

        /** The URLs asked for whose answer (an image or a failure) has not been delivered yet. Message thread. */
        int pendingCount() const
        {
            JUCE_ASSERT_MESSAGE_THREAD
            return (int) inFlight.size();
        }

        /** Delivers the image at `url` to `onDone` on the message thread, only while `owner` is alive; an invalid image
            means it failed. A cached image, a disabled loader or a refused URL answers before this returns. */
        void request (const juce::String& url, juce::Component& owner, std::function<void (const juce::Image&)> onDone);

        //==============================================================================
        /** The width and height a PNG (IHDR), GIF (the larger of the screen and the first frame's extent), JPEG (the
            first SOF segment) or WebP (VP8, VP8L or VP8X) header declares, read from the header alone; nothing for other bytes or a header that cannot be read. */
        static std::optional<juce::Point<int>> declaredSize (const void* data, size_t size);

        /** Turns bytes into an image. */
        using Decoder = std::function<juce::Image (const void* data, size_t size)>;

        /** What the worker does with fetched bytes: refused (an invalid image, `decode` never called) when `declaredSize`
            has nothing or is past `maxSide` or `maxPixels`; otherwise `decode`d, then scaled down to a `shownSide` long
            side when it is longer. `decode` is `juce::ImageFileFormat::loadFrom` unless a test passes its own. */
        static juce::Image decodeForDisplay (const juce::MemoryBlock& bytes, const Decoder& decode = {});

        /** One request without following redirects: its status, its headers and, for a 2xx, its body. */
        struct Response
        {
            int status = 0;
            juce::StringPairArray headers;
            std::optional<juce::MemoryBlock> body;
        };

        /** One hop: the URL, and the deadline (juce::Time::getMillisecondCounter) the whole fetch must finish by. */
        using Connector = std::function<Response (const juce::String& url, juce::uint32 deadline)>;

        /** Where a response sends the request next: its `Location` resolved against `currentUrl` when `statusCode` is a
            redirect (301, 302, 303, 307, 308) and the result is https; otherwise nothing. */
        static std::optional<juce::String> nextHop (const juce::String& currentUrl, int statusCode, const juce::StringPairArray& headers);

        /** Asks `connect` for `url`, then for each next hop, at most `maxHops` redirects, all within one deadline `timeout`
            ms from now (design 6.4: the timeout applies across all hops); the final 2xx body, or nothing. */
        static std::optional<juce::MemoryBlock> followRedirects (const juce::String& url, const Connector& connect, int timeout = timeoutMs);

        /** The default fetch: `followRedirects` over one real https connection per hop (`connectOnce`). */
        static std::optional<juce::MemoryBlock> fetchOverNetwork (const juce::URL&);

        /** Reads a response body from `in`: refused before reading when its declared length is past `maxBytes`, abandoned
            as soon as more than `maxBytes` arrive, and failed when a read reports an error (< 0), `failed()` says so, the
            deadline has passed, or a declared length differs from what arrived (a connection dropped mid-body). That last
            check is skipped when `lengthIsBodySize` is false (see lengthIsBodySize). A read that blocks is stopped by a
            Watchdog over the same deadline, which the caller holds. */
        static std::optional<juce::MemoryBlock> readBody (juce::InputStream& in, juce::uint32 deadline,
                                                          const std::function<bool()>& failed = {}, bool lengthIsBodySize = true);

        /** False when the response has a Content-Encoding other than "identity": the declared length is then the encoded
            size, and the platform may hand over the decoded body (NSURLSession decodes gzip itself), so a length that
            differs from what arrived proves nothing (final review ledger 205). */
        static bool lengthIsBodySize (const juce::StringPairArray& headers);

        /** Calls `cancel`, on a thread of its own, if `deadline` (juce::Time::getMillisecondCounter) passes before this is
            destroyed: what stops a connection or a read that blocks (a slow drip resets a connection timeout on every byte).
            The destructor waits for that thread, so `cancel`'s target must outlive this. */
        class Watchdog
        {
        public:
            Watchdog (juce::uint32 deadline, std::function<void()> cancel);
            ~Watchdog();
            bool fired() const  { return firedFlag.load(); }

        private:
            juce::WaitableEvent done;
            std::atomic<bool> firedFlag { false };
            std::thread thread;

            JUCE_DECLARE_NON_COPYABLE (Watchdog)
        };

    private:
        struct Waiter
        {
            juce::Component::SafePointer<juce::Component> owner;
            std::function<void (const juce::Image&)> onDone;
        };

        static Response connectOnce (const juce::String& url, juce::uint32 deadline);
        void finish (const juce::String& url, const juce::Image&);
        void remember (const juce::String& url, const juce::Image&);

        Fetch fetch;
        bool enabled = true;
        std::vector<std::pair<juce::String, juce::Image>> cache;   // most recently used last; ponytail: linear scan of 32
        size_t cachedBytes = 0;                                      // 4 bytes a pixel over `cache`
        std::map<juce::String, std::vector<Waiter>> inFlight;
        std::shared_ptr<int> alive = std::make_shared<int> (0);   // results posted by workers check it on the message thread
        juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("OpenUI images").withNumberOfThreads (threads) };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ImageLoader)
    };
}
