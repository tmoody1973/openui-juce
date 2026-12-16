namespace openui::transport
{
    namespace
    {
        juce::String statusText (int s)
        {
            switch (s)
            {
                case 400: return "Bad Request";
                case 404: return "Not Found";
                case 413: return "Payload Too Large";
                case 429: return "Too Many Requests";
                case 500: return "Internal Server Error";
                case 503: return "Service Unavailable";
                case 529: return "Overloaded";
                default:  return "HTTP " + juce::String (s);
            }
        }

        juce::String httpError (int status, const juce::String& body)
        {
            if (status == 401 || status == 403)
                return "Claude refused the key (" + juce::String (status) + ").";

            const auto message = juce::JSON::parse (body).getProperty ("error", {}).getProperty ("message", {}).toString();
            return "Claude answered " + juce::String (status) + ": " + (message.isNotEmpty() ? message : statusText (status));
        }
    }

    struct StreamClient::Shared
    {
        Events events;
        Poster post;
        // Message thread only, except that hand-overs read them there too.
        bool alive = true, busy = false;
        juce::uint64 generation = 0;
    };

    // One request's state on the network thread. Callbacks of one HttpStream never overlap, so it needs no lock.
    struct StreamClient::Request
    {
        std::shared_ptr<Shared> shared;
        Format format;
        juce::String key;   // redacted from anything the server says before it becomes an error message
        juce::uint64 generation;
        SseParser parser;
        int status = 0;
        std::string errorBody;
        bool sawEnd = false, finished = false;

        // Hands work to the message thread; it runs only if this client still exists and this request is still current.
        void hand (std::function<void (Shared&)> job, bool terminal = false)
        {
            shared->post ([s = shared, g = generation, work = std::move (job), terminal]
            {
                if (! s->alive || s->generation != g)
                    return;

                if (terminal)
                    s->busy = false;

                work (*s);
            });
        }

        void fail (juce::String plain)
        {
            finished = true;

            if (key.isNotEmpty())
                plain = plain.replace (key, "[key]");

            hand ([plain] (Shared& s) { if (s.events.onError) s.events.onError (plain); }, true);
        }

        void onBytes (const char* p, size_t n)
        {
            if (finished)
                return;

            if (status != 200)
            {
                if (errorBody.size() < 8192)
                    errorBody.append (p, std::min (n, (size_t) 8192));

                return;
            }

            juce::String text;

            for (const auto& e : parser.push (p, n))
            {
                const auto d = format == Format::claude ? readClaudeEvent (e) : readOpenAiEvent (e);

                if (d.kind == StreamDelta::Kind::text)
                {
                    text << d.text;
                }
                else if (d.kind == StreamDelta::Kind::end)
                {
                    sawEnd = true;
                }
                else if (d.kind == StreamDelta::Kind::error)
                {
                    flush (text);
                    fail ("Claude stopped: " + d.text);
                    return;
                }
            }

            flush (text);
        }

        void flush (juce::String& text)
        {
            if (text.isEmpty())
                return;

            hand ([t = std::move (text)] (Shared& s) { if (s.events.onText) s.events.onText (t); });
            text = {};
        }

        void onFinished()
        {
            if (finished)
                return;

            if (status != 200)
                fail (httpError (status, juce::String::fromUTF8 (errorBody.data(), (int) errorBody.size())));
            else if (sawEnd)
            {
                finished = true;
                hand ([] (Shared& s) { if (s.events.onDone) s.events.onDone(); }, true);
            }
            else
                fail ("The answer stopped early. Showing what arrived.");
        }

        void onFailed (const juce::String& why)
        {
            if (! finished)
                fail (why.startsWith ("no ") ? juce::String ("Claude didn't answer for 20 s.")   // HttpStream's idle watchdog
                                             : juce::String ("Can't reach Claude. Check the connection."));
        }
    };

    StreamClient::StreamClient (TransportConfig c, Events e, Poster p)
        : config (std::move (c)), shared (std::make_shared<Shared>())
    {
        shared->events = std::move (e);
        shared->post = std::move (p);
    }

    StreamClient::~StreamClient()
    {
        shared->alive = false;
        stream.reset();   // joins the network thread; a hand-over already posted finds alive == false
    }

    void StreamClient::cancel()
    {
        ++shared->generation;
        shared->busy = false;
        stream.reset();
    }

    bool StreamClient::isBusy() const  { return shared->busy; }

    void StreamClient::send (const juce::String& systemPrompt, const juce::String& userText)
    {
        cancel();
        shared->busy = true;

        auto req = std::make_shared<Request>();
        req->shared = shared;
        req->format = config.format;
        req->key = config.key;
        req->generation = shared->generation;

        HttpStream::Callbacks cb;
        cb.onStatus = [req] (int s)  { req->status = s; };
        cb.onBytes = [req] (const char* p, size_t n)  { req->onBytes (p, n); };
        cb.onFinished = [req]  { req->onFinished(); };
        cb.onFailed = [req] (juce::String why)  { req->onFailed (why); };

        stream = std::make_unique<HttpStream> (buildRequest (config, systemPrompt, userText), std::move (cb));
        stream->start();
    }
}
