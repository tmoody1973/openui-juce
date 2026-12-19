namespace dspcore::rack
{
    Inputs resolveInputs (const std::vector<DeviceId>& order, const std::array<bool, numDeviceIds>& wired,
                          const std::function<int (int)>& choiceOf, const juce::StringArray& names)
    {
        Inputs in;
        in.takenBy.fill (-1);

        const auto loops = [&in] (int token, int fx)
        {
            for (int hops = 0; token >= tokenFx && token < tokenInput && hops <= numFx; ++hops)
            {
                if (token - tokenFx == fx)
                    return true;

                token = in.takes[(size_t) (token - tokenFx)];
            }

            return false;
        };

        // Amendment 16: an output already taken passes Auto on down that chain, to the first output no effect takes.
        const auto endOfChain = [&in] (int token)
        {
            for (int hops = 0; in.takenBy[(size_t) token] >= 0 && hops <= numFx; ++hops)
                token = tokenFx + in.takenBy[(size_t) token];

            return token;
        };

        const auto resolve = [&] (size_t k, bool autoPass)
        {
            const auto fx = fxIndex (order[k]);
            const auto choice = choiceOf (fx);

            if ((choice == tokenAuto) != autoPass)
                return;

            const auto me = names[tokenFx + fx];
            auto token = choice;

            if (autoPass)
                token = k > 0 ? endOfChain (tokenOf (order[k - 1])) : tokenAuto;

            const auto source = names[token];
            auto& silence = in.silence[(size_t) fx];

            if (token == tokenAuto)
                silence = me + " has no device above it; " + me + " gets silence.";
            else if (! wired[(size_t) deviceOfToken (token)])
                silence = me + " takes " + source + ", which is not in the rack; " + me + " gets silence.";
            else if (loops (token, fx))
                silence = me + " taking " + source + " would make a loop; " + me + " gets silence.";
            else if (in.takenBy[(size_t) token] >= 0)   // named inputs only: Auto went to the end of the chain
                silence = names[tokenFx + in.takenBy[(size_t) token]] + " and " + me + " both take " + source + "; " + me + " gets silence.";
            else
            {
                in.takenBy[(size_t) token] = fx;
                in.takes[(size_t) fx] = token;
                in.source[(size_t) fx] = source;
            }
        };

        for (const bool autoPass : { false, true })
            for (size_t k = 0; k < order.size(); ++k)
                if (isFx (order[k]))
                    resolve (k, autoPass);

        for (const auto id : order)
            if (isFx (id) && in.silence[(size_t) fxIndex (id)].isNotEmpty())
                in.diagnostics.add (in.silence[(size_t) fxIndex (id)]);

        return in;
    }
}
