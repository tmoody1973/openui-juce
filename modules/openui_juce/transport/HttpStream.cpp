namespace openui::transport
{
    constexpr int readSize = 1;   // see the ponytail note in run()

    HttpStream::HttpStream (HttpRequest r, Callbacks c)
        : juce::Thread ("openui http stream"), request (std::move (r)), callbacks (std::move (c))
    {
    }

    HttpStream::~HttpStream()
    {
        cancel();
        stopThread (-1);   // cancel() unblocks any read, so this is a short join
    }

    void HttpStream::start()
    {
        startThread();
    }

    void HttpStream::cancel()
    {
        cancelled = true;
        const std::scoped_lock lock (streamLock);

        if (stream != nullptr)
            stream->cancel();
    }

    void HttpStream::run()
    {
        auto headers = request.headers;

        if (headers.isNotEmpty() && ! headers.endsWith ("\n"))
            headers << "\r\n";

        juce::WebInputStream web (request.url.withPOSTData (request.body), true);
        // The OS's own timeout is set past ours: when it fires first the read just ends and looks like a normal finish,
        // so the watchdog below is the one authority on idleness.
        web.withExtraHeaders (headers).withConnectionTimeout (request.idleTimeoutMs * 2 + 5000).withNumRedirectsToFollow (0);

        {
            const std::scoped_lock lock (streamLock);
            stream = &web;
        }

        // Idle watchdog: every read signals `activity`; a quiet stretch of idleTimeoutMs cancels the stream (a read blocks
        // until bytes arrive, so only another thread can end it), the way render/ImageLoader.cpp's Watchdog does.
        juce::WaitableEvent activity;
        std::atomic<bool> finishedReading { false }, idleFired { false };
        std::thread watchdog ([&]
        {
            while (! finishedReading)
            {
                if (! activity.wait (request.idleTimeoutMs))
                {
                    if (! finishedReading)
                    {
                        idleFired = true;
                        web.cancel();
                    }

                    return;
                }
            }
        });

        const auto fail = [this] (const juce::String& why)
        {
            if (! cancelled && callbacks.onFailed)
                callbacks.onFailed (why);
        };

        if (cancelled)
        {
            // fall through to cleanup
        }
        else if (! web.connect (nullptr))
        {
            fail (idleFired ? "no response for " + juce::String (request.idleTimeoutMs) + " ms" : "could not connect");
        }
        else
        {
            if (! cancelled && callbacks.onStatus)
                callbacks.onStatus (web.getStatusCode());

            // ponytail: macOS's WebInputStream::read keeps waiting until its whole buffer is full or the body ends (a 4 KiB
            // buffer delivered every byte at the end, measured). One byte per read returns as soon as a byte has arrived;
            // a reply is tens of KB, so the per-byte cost is nothing. Upgrade path: none needed unless profiling says so.
            char buffer[readSize];

            while (! cancelled)
            {
                const auto n = web.read (buffer, readSize);
                activity.signal();

                if (n <= 0)
                    break;

                if (callbacks.onBytes)
                    callbacks.onBytes (buffer, (size_t) n);
            }

            if (idleFired)
                fail ("no data for " + juce::String (request.idleTimeoutMs) + " ms");
            else if (! cancelled && web.isError())
                fail ("the connection ended with an error");
            else if (! cancelled && callbacks.onFinished)
                callbacks.onFinished();
        }

        finishedReading = true;
        activity.signal();
        watchdog.join();

        const std::scoped_lock lock (streamLock);
        stream = nullptr;
    }
}
