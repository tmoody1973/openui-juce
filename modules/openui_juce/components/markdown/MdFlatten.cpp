// inlineOnly flattening (Milestone 5, Task 2.4, MOO-950; split out of MdParse.cpp, which was over the 800 line cap, no change in behaviour).
// Included by Markdown.cpp before MdParse.cpp. Headings, lists, quotes and paragraphs lose their element, so their text runs inline
// (research 14.1); a quote, a fence, a rule and a table stay blocks.

namespace openui::render::markdown
{
    namespace
    {
        void addRun (std::vector<MdInline>& run, const std::vector<MdInline>& pieces)
        {
            if (pieces.empty())
                return;

            const auto append = [&] (const MdInline& in)
            {
                if (in.kind == MdInline::Kind::text && ! run.empty() && run.back().kind == MdInline::Kind::text)
                    run.back().text += in.text;
                else
                    run.push_back (in);
            };

            if (! run.empty())
            {
                MdInline space;
                space.text = " ";
                append (space);
            }

            for (auto& in : pieces)
                append (in);
        }

        void flushRun (std::vector<MdInline>& run, std::vector<MdBlock>& out)
        {
            if (run.empty())
                return;

            MdBlock p;
            p.kind = MdBlock::paragraph;
            p.inlines = std::move (run);
            run.clear();
            out.push_back (std::move (p));
        }

        std::vector<MdBlock> flatten (const std::vector<MdBlock>& blocks);

        void flattenInto (const std::vector<MdBlock>& blocks, std::vector<MdInline>& run, std::vector<MdBlock>& out)
        {
            for (auto& b : blocks)
            {
                switch (b.kind)
                {
                    case MdBlock::paragraph:
                    case MdBlock::heading:
                        addRun (run, b.inlines);
                        break;

                    case MdBlock::list:
                        for (auto& item : b.children)
                        {
                            if (item.task)
                            {
                                auto marked = item.inlines;
                                MdInline box;
                                box.text = item.checked ? "[x] " : "[ ] ";
                                marked.insert (marked.begin(), std::move (box));
                                addRun (run, marked);
                            }
                            else
                                addRun (run, item.inlines);

                            flattenInto (item.children, run, out);
                        }
                        break;

                    case MdBlock::quote:
                    {
                        // A quote stays a quote in inlineOnly (research 14.1 strips only p, h1-h6, ul, ol, li).
                        flushRun (run, out);
                        MdBlock q;
                        q.kind = MdBlock::quote;
                        q.children = flatten (b.children);
                        out.push_back (std::move (q));
                        break;
                    }

                    case MdBlock::codeBlock:
                    case MdBlock::rule:
                    case MdBlock::table:
                        flushRun (run, out); // a fence still renders as a block (research 14.1)
                        out.push_back (b);
                        break;
                }
            }
        }

        std::vector<MdBlock> flatten (const std::vector<MdBlock>& blocks)
        {
            std::vector<MdBlock> out;
            std::vector<MdInline> run;
            flattenInto (blocks, run, out);
            flushRun (run, out);
            return out;
        }
    }
}
