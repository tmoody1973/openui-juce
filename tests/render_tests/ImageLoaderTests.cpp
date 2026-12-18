#include "FormTestHarness.h"

#include <atomic>
#include <cstring>
#include <thread>

using namespace openui;
using namespace openui::formtest;

// Milestone 4, task 10: the Panel's image loader (design 6.4). No test here touches the network: every loader gets a fake
// fetcher, and the redirect rule is tested through nextHop and followRedirects with a fake connector.

namespace
{
    using Loader = render::ImageLoader;

    /** A fetcher whose calls are counted, that can be held at a gate until a test releases it. */
    struct IlFetcher
    {
        std::atomic<int> calls { 0 }, returned { 0 };
        juce::WaitableEvent gate { true };   // manual reset: once open, every waiting call goes on
        juce::MemoryBlock bytes = fmPng();

        IlFetcher()  { gate.signal(); }

        Loader::Fetch fn()
        {
            return [this] (const juce::URL&)
            {
                ++calls;
                gate.wait (10000);
                ++returned;
                return std::optional<juce::MemoryBlock> (bytes);
            };
        }
    };

    /** What one request delivered. */
    struct IlResult
    {
        bool done = false;
        juce::Image image;
    };

    std::function<void (const juce::Image&)> ilInto (std::shared_ptr<IlResult> r)
    {
        return [r] (const juce::Image& image) { r->done = true; r->image = image; };
    }

    /** A response body source: `data`, a declared length, a read that fails, or a read that blocks until cancelled
        (as a mac WebInputStream read blocks until its chunk arrives). */
    struct IlStream final : juce::InputStream
    {
        juce::MemoryBlock data;
        juce::int64 declared = -1;
        bool failSecondRead = false, blocks = false;
        size_t pos = 0, bytesRead = 0;
        int reads = 0;
        juce::WaitableEvent cancelled;

        void cancel()  { cancelled.signal(); }

        juce::int64 getTotalLength() override  { return declared; }
        bool isExhausted() override            { return ! blocks && pos >= data.getSize(); }
        juce::int64 getPosition() override     { return (juce::int64) pos; }
        bool setPosition (juce::int64 p) override  { pos = (size_t) p; return true; }

        int read (void* dest, int wanted) override
        {
            if (blocks)
                return cancelled.wait (5000.0) ? 0 : 1;   // nothing until cancelled; 5 s is "a worker pinned"

            if (failSecondRead && reads++ > 0)
                return -1;

            const auto n = std::min ((size_t) wanted, data.getSize() - pos);
            std::memcpy (dest, static_cast<const char*> (data.getData()) + pos, n);
            pos += n;
            bytesRead += n;
            return (int) n;
        }
    };

    juce::MemoryBlock ilBytes (size_t size)
    {
        juce::MemoryBlock b;
        b.setSize (size, true);
        return b;
    }

    juce::uint32 ilIn (int ms)  { return juce::Time::getMillisecondCounter() + (juce::uint32) ms; }

    juce::StringPairArray ilLocation (const juce::String& where)
    {
        juce::StringPairArray h;
        h.set ("Location", where);
        return h;
    }

    //==============================================================================
    // Final review I3: the size an image declares is read before it is decoded.

    /** A real image of `width` x `height`, written by `format`. */
    juce::MemoryBlock ilEncoded (juce::ImageFileFormat& format, int width, int height)
    {
        juce::Image image (juce::Image::RGB, width, height, true);
        image.clear (image.getBounds(), juce::Colour (0xff3366cc));
        juce::MemoryOutputStream out;
        format.writeImageToStream (image, out);
        return out.getMemoryBlock();
    }

    juce::MemoryBlock ilJpeg (int width, int height)  { juce::JPEGImageFormat f; return ilEncoded (f, width, height); }
    juce::MemoryBlock ilWebP (int width, int height, bool lossless)
    {
        juce::WebPImageFormat f;
        f.setLossless (lossless);
        return ilEncoded (f, width, height);
    }

    juce::MemoryBlock ilRaw (std::initializer_list<int> bytes)
    {
        juce::MemoryBlock b;

        for (auto v : bytes)
            b.append (&v, 1);   // little-endian: the low byte

        return b;
    }

    /** A PNG signature and an IHDR chunk declaring `width` x `height`; no pixel data follows. */
    juce::MemoryBlock ilPngHeader (juce::uint32 width, juce::uint32 height)
    {
        return ilRaw ({ 0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a, 0, 0, 0, 13, 'I', 'H', 'D', 'R',
                        (int) (width >> 24), (int) (width >> 16) & 0xff, (int) (width >> 8) & 0xff, (int) width & 0xff,
                        (int) (height >> 24), (int) (height >> 16) & 0xff, (int) (height >> 8) & 0xff, (int) height & 0xff,
                        8, 6, 0, 0, 0, 0, 0, 0, 0 });
    }

    /** A GIF89a header: a `screenW` x `screenH` logical screen, `beforeFrame` (a colour table flag in `flags`, the
        table and any extension blocks), then the first frame's descriptor at (`left`, `top`), `frameW` x `frameH`.
        No pixel data follows. */
    juce::MemoryBlock ilGif (int screenW, int screenH, int flags, const juce::MemoryBlock& beforeFrame,
                             int left, int top, int frameW, int frameH)
    {
        auto b = ilRaw ({ 'G', 'I', 'F', '8', '9', 'a', screenW & 0xff, screenW >> 8, screenH & 0xff, screenH >> 8, flags, 0, 0 });
        b.append (beforeFrame.getData(), beforeFrame.getSize());
        b.append (ilRaw ({ ',', left & 0xff, left >> 8, top & 0xff, top >> 8,
                           frameW & 0xff, frameW >> 8, frameH & 0xff, frameH >> 8, 0, ';' }).getData(), 11);
        return b;
    }

    /** A GIF89a header whose screen and first frame are both `width` x `height`. */
    juce::MemoryBlock ilGifHeader (int width, int height)  { return ilGif (width, height, 0, {}, 0, 0, width, height); }

    /** A 4-colour global table (12 bytes) and two extension blocks: a graphic control one, then a comment of two
        sub-blocks. Each holds bytes that read as a ',' descriptor if a reader took them for one. */
    juce::MemoryBlock ilGifTableAndExtensions()
    {
        return ilRaw ({ 0, 0, 0, 0xff, 0xff, 0xff, ',', ',', ',', 0x10, 0x20, 0x30,
                        '!', 0xf9, 4, 1, 0, 0, 0, 0,
                        '!', 0xfe, 3, ',', 0xff, 0xff, 2, 0xff, 0xff, 0 });
    }

    /** A real 1 x 1 GIF: a 2-colour global table, a graphic control extension, a comment, then the frame and its data. */
    juce::MemoryBlock ilGifSmall()
    {
        return ilRaw ({ 'G', 'I', 'F', '8', '9', 'a', 1, 0, 1, 0, 0x80, 0, 0, 0xff, 0xff, 0xff, 0, 0, 0,
                        '!', 0xf9, 4, 1, 0, 0, 0, 0, '!', 0xfe, 2, 'h', 'i', 0,
                        ',', 0, 0, 0, 0, 1, 0, 1, 0, 0, 2, 2, 0x44, 1, 0, ';' });
    }

    /** A RIFF/WEBP file with one VP8X chunk whose canvas is `width` x `height`. */
    juce::MemoryBlock ilWebPExtendedHeader (int width, int height)
    {
        const auto w = width - 1, h = height - 1;
        return ilRaw ({ 'R', 'I', 'F', 'F', 22, 0, 0, 0, 'W', 'E', 'B', 'P', 'V', 'P', '8', 'X', 10, 0, 0, 0,
                        0, 0, 0, 0, w & 0xff, (w >> 8) & 0xff, (w >> 16) & 0xff, h & 0xff, (h >> 8) & 0xff, (h >> 16) & 0xff });
    }

    /** A JPEG whose segments before its SOF are ones a reader must skip, each holding bytes that read as a size if taken
        for a SOF: DHT (C4), DAC (CC), JPG (C8), an APP segment, then fill bytes, then SOF2 (progressive). */
    juce::MemoryBlock ilJpegWithSkippedSegments (int width, int height)
    {
        return ilRaw ({ 0xff, 0xd8,
                        0xff, 0xc4, 0, 7, 8, 0x11, 0x11, 0x22, 0x22,
                        0xff, 0xcc, 0, 7, 8, 0x33, 0x33, 0x44, 0x44,
                        0xff, 0xc8, 0, 7, 8, 0x55, 0x55, 0x66, 0x66,
                        0xff, 0xe1, 0, 4, 0xff, 0xc0,
                        0xff, 0xff, 0xc2, 0, 11, 8, height >> 8, height & 0xff, width >> 8, width & 0xff, 1, 1, 0x11, 0 });
    }

    /** A decoder that counts its calls and decodes as the loader does. */
    struct IlDecoder
    {
        std::atomic<int> calls { 0 };

        Loader::Decoder fn()
        {
            return [this] (const void* data, size_t size)
            {
                ++calls;
                return juce::ImageFileFormat::loadFrom (data, size);
            };
        }
    };

    /** Requests `url` from a loader whose fetcher serves `bytes`; what it delivered. */
    juce::Image ilLoad (const juce::MemoryBlock& bytes)
    {
        Loader loader;
        loader.setFetcher ([bytes] (const juce::URL&) { return std::optional<juce::MemoryBlock> (bytes); });
        juce::Component owner;
        auto r = std::make_shared<IlResult>();
        loader.request ("https://a.b/big", owner, ilInto (r));
        fmWaitFor ([&] { return r->done; }, 20000);
        return r->image;
    }

    juce::String ilSize (std::optional<juce::Point<int>> p)  { return p.has_value() ? p->toString() : juce::String ("none"); }
}

struct ImageLoaderTests : juce::UnitTest
{
    ImageLoaderTests() : juce::UnitTest ("Image loader", "render") {}

    void runTest() override
    {
        beginTest ("onlyHttpsAllowed");
        {
            expect (Loader::isAllowedUrl ("https://a.b/c.png"));
            expect (! Loader::isAllowedUrl ("http://a.b/c.png"));
            expect (! Loader::isAllowedUrl ("file:///tmp/c.png"));
            expect (! Loader::isAllowedUrl ("data:image/png;base64,AAAA"));
            expect (! Loader::isAllowedUrl ("ftp://a.b/c.png"));
            expect (! Loader::isAllowedUrl (""));
            expect (! Loader::isAllowedUrl ("https://"));
        }

        beginTest ("disabledNeverFetches");
        {
            IlFetcher fetcher;
            Loader loader;
            loader.setFetcher (fetcher.fn());
            loader.setEnabled (false);
            juce::Component owner;
            auto r = std::make_shared<IlResult>();
            loader.request ("https://a.b/c.png", owner, ilInto (r));
            fmPump (50);
            expect (r->done && ! r->image.isValid(), "onDone got an invalid image");
            expectEquals (fetcher.calls.load(), 0, "nothing was fetched");
        }

        beginTest ("decodesPng");
        {
            IlFetcher fetcher;
            Loader loader;
            loader.setFetcher (fetcher.fn());
            juce::Component owner;
            auto r = std::make_shared<IlResult>();
            loader.request ("https://a.b/c.png", owner, ilInto (r));
            expect (fmWaitFor ([&] { return r->done; }), "delivered");
            expect (r->image.isValid() && r->image.getWidth() == 6 && r->image.getHeight() == 4, "the 6 x 4 PNG");
        }

        beginTest ("htmlBytesFail");
        {
            IlFetcher fetcher;
            fetcher.bytes = juce::MemoryBlock ("<html><body>Not an image</body></html>", 38);
            Loader loader;
            loader.setFetcher (fetcher.fn());
            juce::Component owner;
            auto r = std::make_shared<IlResult>();
            loader.request ("https://a.b/page.html", owner, ilInto (r));
            expect (fmWaitFor ([&] { return r->done; }), "delivered");
            expect (! r->image.isValid(), "HTML does not decode: failure");
        }

        beginTest ("oversizeFails");
        {
            IlFetcher fetcher;
            const auto png = fmPng();
            fetcher.bytes.setSize (11 * 1024 * 1024, true);
            fetcher.bytes.copyFrom (png.getData(), 0, png.getSize());   // a real PNG at the front, then padding
            Loader loader;
            loader.setFetcher (fetcher.fn());
            juce::Component owner;
            auto r = std::make_shared<IlResult>();
            loader.request ("https://a.b/huge.png", owner, ilInto (r));
            expect (fmWaitFor ([&] { return r->done; }), "delivered");
            expect (! r->image.isValid(), "11 MB is past the 10 MB cap: failure");
        }

        beginTest ("oneFetchPerUrl");
        {
            IlFetcher fetcher;
            fetcher.gate.reset();
            Loader loader;
            loader.setFetcher (fetcher.fn());
            juce::Component owner;
            auto first = std::make_shared<IlResult>(), second = std::make_shared<IlResult>();
            loader.request ("https://a.b/c.png", owner, ilInto (first));
            expect (fmWaitFor ([&] { return fetcher.calls.load() == 1; }), "the first fetch started");
            loader.request ("https://a.b/c.png", owner, ilInto (second));
            fetcher.gate.signal();
            expect (fmWaitFor ([&] { return first->done && second->done; }), "both delivered");
            expectEquals (fetcher.calls.load(), 1, "fetched once");
            expect (first->image.isValid() && second->image.isValid(), "both got the image");
        }

        beginTest ("cacheEvictsLeastRecentlyUsed");
        {
            IlFetcher fetcher;
            Loader loader;
            loader.setFetcher (fetcher.fn());
            juce::Component owner;
            const auto url = [] (int i) { return "https://a.b/" + juce::String (i) + ".png"; };

            for (int i = 1; i <= 33; ++i)
            {
                auto r = std::make_shared<IlResult>();
                loader.request (url (i), owner, ilInto (r));
                expect (fmWaitFor ([&] { return r->done; }), "image " + juce::String (i) + " delivered");
            }

            expectEquals (fetcher.calls.load(), 33);

            auto again = std::make_shared<IlResult>();
            loader.request (url (1), owner, ilInto (again));
            expect (fmWaitFor ([&] { return again->done; }), "the first delivered again");
            expectEquals (fetcher.calls.load(), 34, "the first was evicted: fetched again");

            auto last = std::make_shared<IlResult>();
            loader.request (url (33), owner, ilInto (last));
            expect (last->done && last->image.isValid(), "the 33rd answered from the cache, before request returned");
            expectEquals (fetcher.calls.load(), 34, "the 33rd was not fetched again");
        }

        beginTest ("imageArrivingAfterDestructionIsDropped");
        {
            IlFetcher fetcher;
            fetcher.gate.reset();
            Loader loader;
            loader.setFetcher (fetcher.fn());
            auto owner = std::make_unique<juce::Component>();
            auto r = std::make_shared<IlResult>();
            loader.request ("https://a.b/c.png", *owner, ilInto (r));
            expect (fmWaitFor ([&] { return fetcher.calls.load() == 1; }), "the fetch started");
            owner.reset();
            fetcher.gate.signal();
            expect (fmWaitFor ([&] { return fetcher.returned.load() == 1; }), "the fetch returned");
            fmPump (100);
            expect (! r->done, "onDone never ran for the destroyed owner");
        }

        beginTest ("panelDeletedDuringFetch");
        {
            IlFetcher fetcher;
            fetcher.gate.reset();
            auto registry = fmRegistry();
            FmTools tools;
            auto panel = std::make_unique<render::Panel> (registry, lang::FunctionMap {}, tools);
            panel->setSize (400, 400);
            panel->setImageFetcher (fetcher.fn());
            panel->push ("root = Stack([img])\nimg = Image(\"A photo\", \"https://a.b/c.png\")\n");
            panel->end();
            panel->flushForTesting();
            expect (fmWaitFor ([&] { return fetcher.calls.load() == 1; }), "the Image asked for its picture");
            auto* img = dynamic_cast<render::ImageShown*> (panel->reconciler().find ("img"));
            expect (img != nullptr && ! img->showsImage(), "the placeholder while loading");

            std::thread release ([&] { juce::Thread::sleep (50); fetcher.gate.signal(); });
            panel.reset();   // waits for the worker, released 50 ms later
            release.join();
            expectEquals (fetcher.returned.load(), 1, "the worker had finished when the Panel was gone");
            fmPump (100);    // a result posted by then would run now: it must find nothing
            expect (true, "no crash, no callback");
        }

        beginTest ("redirectToHttpFails");
        {
            const juce::String at ("https://a.b/x/y.png");
            expect (! Loader::nextHop (at, 302, ilLocation ("http://a.b/z.png")).has_value(), "a hop to http is refused");
            expect (! Loader::nextHop (at, 302, ilLocation ("data:image/png;base64,AA")).has_value(), "a hop to data: is refused");
            expect (! Loader::nextHop (at, 200, ilLocation ("https://a.b/z.png")).has_value(), "200 is not a redirect");
            expect (! Loader::nextHop (at, 302, {}).has_value(), "no Location");
            expectEquals (Loader::nextHop (at, 301, ilLocation ("https://c.d/z.png")).value_or ("none"), juce::String ("https://c.d/z.png"));
            expectEquals (Loader::nextHop (at, 302, ilLocation ("z.png")).value_or ("none"), juce::String ("https://a.b/x/z.png"), "relative");
            expectEquals (Loader::nextHop (at, 307, ilLocation ("/z.png")).value_or ("none"), juce::String ("https://a.b/z.png"), "root-relative");
            expectEquals (Loader::nextHop (at, 308, ilLocation ("//c.d/z.png")).value_or ("none"), juce::String ("https://c.d/z.png"), "scheme-relative");

            int calls = 0;
            const auto always = [&] (const juce::String& url, juce::uint32)
            {
                ++calls;
                Loader::Response r;
                r.status = 302;
                r.headers = ilLocation (url + "x");
                return r;
            };
            expect (! Loader::followRedirects ("https://a.b/0", always).has_value(), "endless redirects fail");
            expectEquals (calls, 6, "the first request and 5 hops; the sixth hop is refused");

            calls = 0;
            const auto fiveThenImage = [&] (const juce::String&, juce::uint32)
            {
                Loader::Response r;
                r.status = ++calls <= 5 ? 302 : 200;
                r.headers = ilLocation ("/next");

                if (r.status == 200)
                    r.body = fmPng();

                return r;
            };
            expect (Loader::followRedirects ("https://a.b/0", fiveThenImage).has_value(), "5 hops then the image: allowed");
            expectEquals (calls, 6);

            calls = 0;
            const auto toHttp = [&] (const juce::String&, juce::uint32)
            {
                ++calls;
                Loader::Response r;
                r.status = 302;
                r.headers = ilLocation ("http://a.b/plain.png");
                return r;
            };
            expect (! Loader::followRedirects ("https://a.b/0", toHttp).has_value(), "a redirect to http fails");
            expectEquals (calls, 1, "and is never followed");
        }

        // Fix round 1: the body read (readBody), its cap, a dropped connection, and one deadline across the whole fetch.
        beginTest ("readBodyCapsWhileReading");
        {
            IlStream s;
            s.data = ilBytes (11 * 1024 * 1024);   // no declared length: only reading can find the size
            expect (! Loader::readBody (s, ilIn (10000)).has_value(), "11 MB fails");
            expect (s.bytesRead <= Loader::maxBytes + 65536, "abandoned while reading, after " + juce::String ((juce::int64) s.bytesRead) + " bytes");
        }

        beginTest ("readBodyRefusesDeclaredLengthPastCap");
        {
            IlStream s;
            s.data = ilBytes (100);
            s.declared = 11 * 1024 * 1024;
            expect (! Loader::readBody (s, ilIn (10000)).has_value(), "refused");
            expectEquals ((int) s.bytesRead, 0, "before reading anything");
        }

        beginTest ("readBodyFailsOnError");
        {
            IlStream s;
            s.data = ilBytes (200000);
            s.failSecondRead = true;
            expect (! Loader::readBody (s, ilIn (10000)).has_value(), "a read error fails the body");
        }

        beginTest ("readBodyFailsWhenCutShort");
        {
            IlStream whole, cut;
            whole.data = fmPng();
            whole.declared = (juce::int64) whole.data.getSize();
            const auto body = Loader::readBody (whole, ilIn (10000));
            expect (body.has_value() && *body == whole.data, "a whole body is read");
            cut.data = juce::MemoryBlock (whole.data.getData(), whole.data.getSize() / 2);
            cut.declared = whole.declared;   // the server said more than arrived
            expect (! Loader::readBody (cut, ilIn (10000)).has_value(), "a body cut short fails");
        }

        // Final review ledger 205: under a Content-Encoding the declared length is the encoded size, so it is not compared.
        beginTest ("encodedBodySkipsTheLengthCheck");
        {
            juce::StringPairArray none, gzip, identity;
            gzip.set ("Content-Encoding", "gzip");
            identity.set ("content-encoding", " Identity ");
            expect (Loader::lengthIsBodySize (none), "no encoding: the length is the body's");
            expect (Loader::lengthIsBodySize (identity), "identity: the length is the body's");
            expect (! Loader::lengthIsBodySize (gzip), "gzip: the length is the encoded size");

            IlStream decoded;
            decoded.data = fmPng();
            decoded.declared = (juce::int64) decoded.data.getSize() / 2;   // the encoded size, smaller than what arrives
            const auto body = Loader::readBody (decoded, ilIn (10000), {}, false);
            expect (body.has_value() && *body == decoded.data, "the decoded body is kept");
        }

        beginTest ("deadlineStopsABlockedRead");
        {
            constexpr int limit = 300;
            std::atomic<int> elapsedMs { -1 };
            auto loader = std::make_unique<Loader>();
            loader->setFetcher ([&] (const juce::URL&)
            {
                const auto start = juce::Time::getMillisecondCounter();
                IlStream s;
                s.blocks = true;
                const auto deadline = ilIn (limit);
                const Loader::Watchdog watchdog (deadline, [&s] { s.cancel(); });
                auto body = Loader::readBody (s, deadline);
                elapsedMs = (int) (juce::Time::getMillisecondCounter() - start);
                return body;
            });
            juce::Component owner;
            auto r = std::make_shared<IlResult>();
            loader->request ("https://a.b/slow.png", owner, ilInto (r));
            expect (fmWaitFor ([&] { return r->done; }, 4000), "delivered before the stream's own 5 s");
            expect (! r->image.isValid(), "a fetch past its deadline fails");
            expect (elapsedMs >= limit - 20 && elapsedMs < limit + 700, "at the deadline: " + juce::String (elapsedMs.load()) + " ms");
            const auto before = juce::Time::getMillisecondCounter();
            loader.reset();
            expect (juce::Time::getMillisecondCounter() - before < 1000, "no worker left stuck");
        }

        beginTest ("deadlineSpansAllHops");
        {
            int calls = 0;
            const auto slowRedirects = [&] (const juce::String& url, juce::uint32)
            {
                ++calls;
                juce::Thread::sleep (150);
                Loader::Response r;
                r.status = 302;
                r.headers = ilLocation (url + "x");
                return r;
            };
            const auto start = juce::Time::getMillisecondCounter();
            expect (! Loader::followRedirects ("https://a.b/0", slowRedirects, 400).has_value(), "fails");
            expect (calls < 6, "stopped by the one deadline, not the hop limit: " + juce::String (calls) + " requests");
            expect (juce::Time::getMillisecondCounter() - start < 700, "within the deadline and one hop");
        }

        beginTest ("declaredSizeReadsEachHeader");
        {
            expectEquals (ilSize (Loader::declaredSize (fmPng (6, 4).getData(), fmPng (6, 4).getSize())), juce::String ("6, 4"), "PNG");
            const auto jpeg = ilJpeg (30, 20), lossy = ilWebP (30, 20, false), lossless = ilWebP (31, 21, true);
            expectEquals (ilSize (Loader::declaredSize (jpeg.getData(), jpeg.getSize())), juce::String ("30, 20"), "JPEG");
            expectEquals (ilSize (Loader::declaredSize (lossy.getData(), lossy.getSize())), juce::String ("30, 20"), "WebP VP8");
            expectEquals (ilSize (Loader::declaredSize (lossless.getData(), lossless.getSize())), juce::String ("31, 21"), "WebP VP8L");
            const auto gif = ilGifHeader (300, 200), extended = ilWebPExtendedHeader (300, 200);
            expectEquals (ilSize (Loader::declaredSize (gif.getData(), gif.getSize())), juce::String ("300, 200"), "GIF");
            expectEquals (ilSize (Loader::declaredSize (extended.getData(), extended.getSize())), juce::String ("300, 200"), "WebP VP8X");
            const auto skipped = ilJpegWithSkippedSegments (640, 480);
            expectEquals (ilSize (Loader::declaredSize (skipped.getData(), skipped.getSize())), juce::String ("640, 480"),
                          "DHT, DAC, JPG and APP are skipped; SOF2 is read");

            const auto png = fmPng (6, 4);
            const juce::String html ("<html>not an image</html>");
            expectEquals (ilSize (Loader::declaredSize (html.toRawUTF8(), html.getNumBytesAsUTF8())), juce::String ("none"), "not an image");
            expectEquals (ilSize (Loader::declaredSize (png.getData(), 20)), juce::String ("none"), "a PNG cut inside IHDR");
            expectEquals (ilSize (Loader::declaredSize (jpeg.getData(), 4)), juce::String ("none"), "a JPEG cut before its SOF");
        }

        beginTest ("pngHeaderPastCapIsNeverDecoded");
        {
            const auto header = ilPngHeader (100000, 100000);
            expect (! ilLoad (header).isValid(), "the loader delivers a failure");
            IlDecoder decoder;
            expect (! Loader::decodeForDisplay (header, decoder.fn()).isValid());
            expectEquals (decoder.calls.load(), 0, "the decoder was never called");

            const auto tooManyPixels = ilPngHeader (8000, 8000);   // each side within 8192, 64,000,000 px in all
            expect (! Loader::decodeForDisplay (tooManyPixels, decoder.fn()).isValid());
            expectEquals (decoder.calls.load(), 0, "past 40,000,000 px: never decoded either");
        }

        beginTest ("jpegSofPastCapIsNeverDecoded");
        {
            const auto wide = ilJpeg (9000, 100);   // a real JPEG: decoded, it would be a valid image
            expect (juce::ImageFileFormat::loadFrom (wide.getData(), wide.getSize()).isValid(), "JUCE can decode it");
            expect (! ilLoad (wide).isValid(), "the loader delivers a failure");
            IlDecoder decoder;
            expect (! Loader::decodeForDisplay (wide, decoder.fn()).isValid());
            expectEquals (decoder.calls.load(), 0, "the decoder was never called");
        }

        beginTest ("gifAndWebPHeadersPastCapAreNeverDecoded");
        {
            IlDecoder decoder;

            for (const auto& bytes : { ilGifHeader (9000, 10), ilWebPExtendedHeader (9000, 10), ilWebPExtendedHeader (7000, 7000) })
            {
                expect (! ilLoad (bytes).isValid(), "the loader delivers a failure");
                expect (! Loader::decodeForDisplay (bytes, decoder.fn()).isValid());
            }

            expectEquals (decoder.calls.load(), 0, "the decoder was never called");
            const auto unreadable = ilRaw ({ 'G', 'I', 'F', '8', '9', 'a', 1 });
            expect (! Loader::decodeForDisplay (unreadable, decoder.fn()).isValid());
            expectEquals (decoder.calls.load(), 0, "an unreadable header is refused, not decoded");
        }

        beginTest ("gifFrameLargerThanItsScreenIsNeverDecoded");
        {
            // JUCE's own GIF decoder sizes its image from the first frame, not the screen (juce_GIFLoader.cpp L84-101).
            const auto bomb = ilGif (1, 1, 0, {}, 0, 0, 65535, 65535);
            expectEquals (ilSize (Loader::declaredSize (bomb.getData(), bomb.getSize())), juce::String ("65535, 65535"),
                          "the size is the frame's, not the 1 x 1 screen's");
            int calls = 0;   // counts only: a decode of this header could ask for about 17 GB
            const Loader::Decoder counting = [&calls] (const void*, size_t) { ++calls; return juce::Image(); };
            expect (! Loader::decodeForDisplay (bomb, counting).isValid());
            expectEquals (calls, 0, "the decoder was never called");

            const auto offset = ilGif (1, 1, 0, {}, 8000, 0, 500, 10);   // each part within 8192, the extent is not
            expect (! Loader::decodeForDisplay (offset, counting).isValid());
            expectEquals (calls, 0, "a frame placed past the cap is refused too");
        }

        beginTest ("gifDescriptorFoundPastTheColourTableAndExtensions");
        {
            const auto header = ilGif (5, 4, 0x81, ilGifTableAndExtensions(), 10, 20, 30, 40);
            expectEquals (ilSize (Loader::declaredSize (header.getData(), header.getSize())), juce::String ("40, 60"),
                          "the frame's extent (offset + size), past the table and both extensions");

            const auto small = ilGifSmall();
            expectEquals (ilSize (Loader::declaredSize (small.getData(), small.getSize())), juce::String ("1, 1"));
            IlDecoder decoder;
            const auto image = Loader::decodeForDisplay (small, decoder.fn());
            expect (image.isValid(), "a normal small GIF decodes");
            expectEquals (decoder.calls.load(), 1);
            expect (ilLoad (small).isValid(), "and the loader delivers it");
        }

        beginTest ("gifGraphicControlExtensionIsWalkedAsJuceReadsIt");
        {
            // juce_GIFLoader.cpp L186-200: after label F9, JUCE reads one data block, then ALWAYS a whole sub-block
            // chain. So after `! F9 00` the next ',' (0x2c = 44) is a block length, and the real frame comes later.
            auto exploit = ilRaw ({ 'G', 'I', 'F', '8', '9', 'a', 1, 0, 1, 0, 0, 0, 0, '!', 0xf9, 0,
                                    ',', 0, 0, 0, 0, 1, 0, 1, 0 });
            for (int i = 0; i < 36; ++i)
                exploit.append (ilRaw ({ 1 }).getData(), 1);
            exploit.append (ilRaw ({ 0, ',', 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 0 }).getData(), 11);

            expectEquals (ilSize (Loader::declaredSize (exploit.getData(), exploit.getSize())), juce::String ("65535, 65535"),
                          "the frame JUCE would decode, not the 1 x 1 one inside the extension");
            int calls = 0;   // counts only: a decode of this header could ask for about 17 GB
            const Loader::Decoder counting = [&calls] (const void*, size_t) { ++calls; return juce::Image(); };
            expect (! Loader::decodeForDisplay (exploit, counting).isValid());
            expectEquals (calls, 0, "the decoder was never called");

            const auto standard = ilGif (3, 2, 0, ilRaw ({ '!', 0xf9, 4, 1, 0, 0, 0, 0 }), 0, 0, 7, 9);
            expectEquals (ilSize (Loader::declaredSize (standard.getData(), standard.getSize())), juce::String ("7, 9"),
                          "a standard 4-byte graphic control extension still parses at its real size");

            const auto cutInBlock = juce::MemoryBlock (standard.getData(), 17);   // inside the F9 data block
            expectEquals (ilSize (Loader::declaredSize (cutInBlock.getData(), cutInBlock.getSize())), juce::String ("none"));
        }

        beginTest ("truncatedGifIsRefused");
        {
            const auto whole = ilGif (5, 4, 0x81, ilGifTableAndExtensions(), 0, 0, 5, 4);
            IlDecoder decoder;

            // Ends: inside the table, after it, inside each extension, before the comment's last 0, before the
            // descriptor, inside it. The table is bytes 13-24, the extensions 25-32 and 33-42, the descriptor 43-52.
            for (const int end : { 20, 25, 30, 38, 42, 43, 50 })
            {
                const auto bytes = juce::MemoryBlock (whole.getData(), (size_t) end);
                expectEquals (ilSize (Loader::declaredSize (bytes.getData(), bytes.getSize())), juce::String ("none"),
                              "ends after " + juce::String (end) + " bytes");
                expect (! Loader::decodeForDisplay (bytes, decoder.fn()).isValid());
            }

            expectEquals (decoder.calls.load(), 0, "a GIF that ends before its first frame is never decoded");
        }

        beginTest ("largeImageIsScaledDownOnTheWorker");
        {
            const auto image = ilLoad (fmPng (3000, 100));
            expect (image.isValid(), "decoded");
            expectEquals (image.getWidth(), 2048, "the long side is 2048");
            expect (std::abs (image.getHeight() - 68) <= 1, "aspect kept: " + juce::String (image.getHeight()));

            const auto small = ilLoad (fmPng (300, 100));
            expectEquals (small.getBounds().toString(), juce::String ("0 0 300 100"), "a smaller image is left alone");
        }

        beginTest ("cacheEvictsPastItsByteBudget");
        {
            IlFetcher fetcher;
            fetcher.bytes = fmPng (2048, 2048);   // 16 MB decoded: eight fill the 128 MB budget
            Loader loader;
            loader.setFetcher (fetcher.fn());
            juce::Component owner;
            const auto url = [] (int i) { return "https://a.b/" + juce::String (i) + ".png"; };

            for (int i = 1; i <= 9; ++i)
            {
                auto r = std::make_shared<IlResult>();
                loader.request (url (i), owner, ilInto (r));
                expect (fmWaitFor ([&] { return r->done; }, 20000) && r->image.isValid(), "image " + juce::String (i) + " delivered");
            }

            expectEquals (fetcher.calls.load(), 9);

            auto last = std::make_shared<IlResult>();
            loader.request (url (9), owner, ilInto (last));
            expect (last->done && last->image.isValid(), "the ninth answered from the cache");
            expectEquals (fetcher.calls.load(), 9, "the ninth was not fetched again");

            auto first = std::make_shared<IlResult>();
            loader.request (url (1), owner, ilInto (first));
            expect (fmWaitFor ([&] { return first->done; }, 20000), "the first delivered again");
            expectEquals (fetcher.calls.load(), 10, "the first was evicted by the byte budget (9 of 32 entries): fetched again");
        }
    }
};

static ImageLoaderTests imageLoaderTests;
